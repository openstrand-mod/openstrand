# Game structure discovery: build 13300582

The research record for DEATH STRANDING DIRECTOR'S CUT (PC, Steam build 13300582): the addresses, object layouts and
game functions the mod uses, with the evidence for each. For contributors and as engineering reference. About 240
source comments cite this file by section title, so a title changes only together with the comments that cite it.
The repository contains no game files.

- [How to read this record](#how-to-read-this-record)
- [Contents](#contents)

## How to read this record

The pinned executable's size is 86,479,872 bytes and its SHA-256 is
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. The first pass (the sections under "Method and
the first pass" in [Contents](#contents), except [The local player's pose, decoded live](#the-local-players-pose-decoded-live))
inspected only the private copy of the Director's Cut executable, read-only: no game or install program was run, no
live memory was read, and no game file was modified. That pass is static evidence, not live compatibility; its object
semantics are **hypotheses** until the stated live observation passes. Later sections add live evidence from
disposable copies of the game, as each section's evidence line says.

RVA means relative virtual address from image base `0x140000000`. RVAs identify
this pinned build's evidence; they are not a patch-independent runtime API. A
future adapter must resolve reviewed signatures, validate every pointer and object
lifetime on a proven game thread, and fail closed on a changed hash, absent or
ambiguous signature, invalid target or implausible value.

Markers:

| Marker | Meaning |
|---|---|
| **Evidence:** (under a heading) | How and when the section's facts were obtained: static (read from the executable), live (read or called in a running game), or both |
| static, read-only, nothing called | Read from the executable or from memory without calling any game function |
| confirmed live, verified live, Live (date) | That fact was observed in a running game; it overrides the section's static evidence |
| **UNVERIFIED** | An inference not yet confirmed; do not build on it without the check the text names |
| Unknown | Not determined; nothing is assumed |

A fact without its own marker carries the evidence of its section. The dated record of runs and checks behind this
file is in [docs/verification/offsets.md](../docs/verification/offsets.md).

## Contents

- Method and the first pass
  - [PE and name-reference method](#pe-and-name-reference-method)
  - [Patch-oriented signature tool](#patch-oriented-signature-tool)
  - [Object-layout hypotheses and exact live validation](#object-layout-hypotheses-and-exact-live-validation)
  - [The local player's pose, decoded live](#the-local-players-pose-decoded-live)
  - [Unknowns and required next evidence](#unknowns-and-required-next-evidence)
- Bodies, animation and the partner
  - [Puppet leads: script-binding exports](#puppet-leads-script-binding-exports)
  - [The resident Sam double: DSPlayerAKukanEntity](#the-resident-sam-double-dsplayerakukanentity)
  - [Outfit](#outfit)
  - [Gear on the partner body](#gear-on-the-partner-body)
    - [A weapon on another player's body](#a-weapon-on-another-players-body)
  - [The partner's own body: the engine's spawn path, read from RTTI](#the-partners-own-body-the-engines-spawn-path-read-from-rtti)
  - [The game's death and drag poses on the body](#the-games-death-and-drag-poses-on-the-body)
  - [Mirroring the porter's animation controls](#mirroring-the-porters-animation-controls)
  - [Culling job and a drawable that left the tree](#culling-job-and-a-drawable-that-left-the-tree)
  - [Deferred rep calls: what "the creation callback with no function" is](#deferred-rep-calls-what-the-creation-callback-with-no-function-is)
  - [Creation callback with no function](#creation-callback-with-no-function)
  - [The partner's own body, live](#the-partners-own-body-live)
  - [Dressing the own body: the engine's model swap](#dressing-the-own-body-the-engines-model-swap)
  - [Who dresses the resident double: the porter's streaming control](#who-dresses-the-resident-double-the-porters-streaming-control)
  - [Likes for the partner](#likes-for-the-partner)
  - [A name label over the partner](#a-name-label-over-the-partner)
  - [Death, BTs and voidouts for the partner](#death-bts-and-voidouts-for-the-partner)
  - [Shout, scan and vitals for the partner](#shout-scan-and-vitals-for-the-partner)
  - [Many bodies of the player's kind in one game](#many-bodies-of-the-players-kind-in-one-game)
  - [Other players' death animation and Photo Mode](#other-players-death-animation-and-photo-mode)
- Cargo
  - [Cargo](#cargo)
  - [Carried cargo: where the game puts each case](#carried-cargo-where-the-game-puts-each-case)
  - [Carried cargo mesh realization and native slot insertion](#carried-cargo-mesh-realization-and-native-slot-insertion)
  - [Visual-only cargo stack on the partner body](#visual-only-cargo-stack-on-the-partner-body)
  - [Per-item case models for the partner's cargo](#per-item-case-models-for-the-partners-cargo)
  - [Handing equipment over](#handing-equipment-over)
- Structures, roads and paths
  - [Structures](#structures)
  - [Structure levels](#structure-levels)
  - [Roads: auto-pavers](#roads-auto-pavers)
  - [Free build: the rules on where a structure may stand](#free-build-the-rules-on-where-a-structure-may-stand)
  - [Keeping structures out of the world](#keeping-structures-out-of-the-world)
  - [Materials and repairs of a structure](#materials-and-repairs-of-a-structure)
  - [Footpaths: the roads porters walk](#footpaths-the-roads-porters-walk)
  - [Builder names and likes on live-built copies](#builder-names-and-likes-on-live-built-copies)
  - [Ziplines: how the game links them](#ziplines-how-the-game-links-them)
- Vehicles and riding
  - [Floating carriers](#floating-carriers)
  - [Wheels: how the game poses them, and the partner's display vehicle](#wheels-how-the-game-poses-them-and-the-partners-display-vehicle)
  - [Riding along](#riding-along)
  - [Carrying another player](#carrying-another-player)
  - [A seated rider and solid vehicles](#a-seated-rider-and-solid-vehicles)
  - [Vehicles](#vehicles)
  - [Vehicles: creation, resources and transform playback](#vehicles-creation-resources-and-transform-playback)
  - [Vehicle attachment and riding animation](#vehicle-attachment-and-riding-animation)
  - [Vehicle animation entry: native pulses, tags and Morpheme APIs](#vehicle-animation-entry-native-pulses-tags-and-morpheme-apis)
  - [Partner vehicle appearance, collision and wheels](#partner-vehicle-appearance-collision-and-wheels)
  - [Display vehicle wheels: spin and steering](#display-vehicle-wheels-spin-and-steering)
  - [Vehicles left by other players: the game's online-vehicle request](#vehicles-left-by-other-players-the-games-online-vehicle-request)
- Enemies, BTs and bosses
  - [MULEs and Demens without a camp](#mules-and-demens-without-a-camp)
  - [Enemies: the game actor manager](#enemies-the-game-actor-manager)
  - [BTs: what destroys a gazer, and the catcher command](#bts-what-destroys-a-gazer-and-the-catcher-command)
  - [Real captures and the end-of-fight message](#real-captures-and-the-end-of-fight-message)
  - [Voidout craters](#voidout-craters)
  - [Catcher life](#catcher-life)
  - [BTs: the gazer and catcher managers](#bts-the-gazer-and-catcher-managers)
  - [Boss replays](#boss-replays)
  - [Blood for a downed or caught player](#blood-for-a-downed-or-caught-player)
  - [Story bosses in group play](#story-bosses-in-group-play)
  - [A story BT boss on demand](#a-story-bt-boss-on-demand)
  - [Open-world spawners: the calls the lab commands make](#open-world-spawners-the-calls-the-lab-commands-make-static-2026-11-23-unverified-live)
    - [Catcher fights anywhere](#catcher-fights-anywhere-spawn-points-keeping-a-territory-listing-it-again-static-2026-11-23-unverified-live)
  - [A catcher fight left running when its area unloads](#a-catcher-fight-left-running-when-its-area-unloads)
  - [Assisting the BT struggle](#assisting-the-bt-struggle)
  - [Porter invulnerability for the lab (godmode)](#porter-invulnerability-for-the-lab-godmode)
  - [Unit census](#unit-census)
  - [Human bosses streamed by Location (humanload)](#human-bosses-streamed-by-location-humanload)
  - [Titans and whales at will (bossapi)](#titans-and-whales-at-will-bossapi)
  - [Ordinary BTs in the open world](#ordinary-bts-in-the-open-world)
  - [Catcher kinds for the arena load (arenakinds)](#catcher-kinds-for-the-arena-load-arenakinds)
- Orders, saves, story and weather
  - [Orders: the mission system](#orders-the-mission-system)
  - [Save sections: the game's own serialization over a memory buffer](#save-sections-the-games-own-serialization-over-a-memory-buffer)
  - [Story progress and join-at-host research](#story-progress-and-join-at-host-research)
  - [Time of day and weather](#time-of-day-and-weather)
  - [Weather replication follow-up](#weather-replication-follow-up)
  - [Saving and loading on request](#saving-and-loading-on-request)
  - [Story orders: what a mission request does for a main order](#story-orders-what-a-mission-request-does-for-a-main-order)
  - [Delivery rewards: likes, porter grade and facility connection levels](#delivery-rewards-likes-porter-grade-and-facility-connection-levels)
  - [Deliveries made together](#deliveries-made-together)
  - [Delivery board metadata](#delivery-board-metadata)
- Screens, HUD, map and input
  - [Map markers](#map-markers)
  - [Finding the marker HUD and a custom label](#finding-the-marker-hud-and-a-custom-label)
  - [Info log: the message feed, and a custom line in it](#info-log-the-message-feed-and-a-custom-line-in-it)
  - [Which screen is up: state flags and the open menu page](#which-screen-is-up-state-flags-and-the-open-menu-page)
  - [Test mode: material crates and the vehicle battery](#test-mode-material-crates-and-the-vehicle-battery)
  - [Debug action adapters](#debug-action-adapters-2026-11-23-unverified-composite-actions)
  - [Icons on the device map](#icons-on-the-device-map)
  - [Map markers shared: another player's pin on this map](#map-markers-shared-another-players-pin-on-this-map)
  - [HUD markers: the icon a slot shows, and names over far players](#hud-markers-the-icon-a-slot-shows-and-names-over-far-players)
  - [Common telop: a caption of any text](#common-telop-a-caption-of-any-text)
  - [Common dialogue: text and up to three buttons](#common-dialogue-text-and-up-to-three-buttons)
  - [Gestures](#gestures)
  - [Odradek scan](#odradek-scan)
  - [Watching another player](#watching-another-player)
  - [Player colour rendering limits](#player-colour-rendering-limits)
  - [Markers on a player who is down or caught](#markers-on-a-player-who-is-down-or-caught)
  - [Where the player looks](#where-the-player-looks)
  - [Spectating another player: camera target and transform write](#spectating-another-player-camera-target-and-transform-write)
- The online layer and the players' own server
  - [Other projects checked against this build, and a private-server trial](#other-projects-checked-against-this-build-and-a-private-server-trial)
  - [Sign-in and the online protocol](#sign-in-and-the-online-protocol)
  - [Strand contracts](#strand-contracts)
  - [Rankings: the Director's Cut leaderboards](#rankings-the-directors-cut-leaderboards)

## PE and name-reference method

Relevant PE fields are:

| Section | RVA | Virtual size | Raw file offset | Raw size |
|---|---:|---:|---:|---:|
| `.text` | `0x1000` | `0x3b389ac` | `0x400` | `0x3b38a00` |
| `.rdata` | `0x3b3a000` | `0xa252b0` | `0x3b38e00` | `0xa25400` |
| `.data` | `0x4560000` | `0x393d5e0` | `0x455e200` | `0xa05000` |
| `.pdata` | `0x7e9e000` | `0x1c88b8` | `0x4f63200` | `0x1c8a00` |

The exception directory contains 155,834 12-byte function entries. They were used
to attribute code references to function bounds, not to assume that every function
has a symbol. A separate string scan found 191 Microsoft RTTI descriptors, mostly
runtime/Havok types; the useful game names below are Decima reflection/export
strings in `.rdata`, not Microsoft C++ RTTI proof.

For the inventory, a direct cross-reference is an `objdump`-decoded `mov` or `lea`
instruction with a RIP-relative disp32 operand resolving exactly to the selected
standalone NUL-terminated string. Metadata-indirect uses are not included. Thus
zero means **no direct code reference found**, not that the type is unused. These
counts are not total call counts or proof of object layout.

### Relevant Decima names

Every entry below is in `.rdata`; notation is `name @ string RVA / direct refs`.

- Local player/human: `Player @ 0x3bb9c60 / 2`; `PlayerCharacter @ 0x3bbb700 / 1`;
  `PlayerGame @ 0x3d5bb58 / 1`; `DSPlayerEntity @ 0x3d760b0 / 1`;
  `DSPlayerSystem @ 0x3d6ca10 / 1`; `ControlledEntity @ 0x3ee8f58 / 1`;
  `HumanoidController @ 0x3eeb3a0 / 1`; `HumanoidMover @ 0x3f13438 / 1`;
  `NetPlayerManager @ 0x3bd05b8 / 1`.
- Character/skeleton/animation: `AnimationManager @ 0x3d08608 / 1`;
  `AnimationData @ 0x3baca30 / 1`; `SkeletonAnimationResource @ 0x3c116f8 / 1`;
  `RagdollComponent @ 0x3cff950 / 1`; `HumanoidInAirState @ 0x3eedf40 / 0`;
  `HumanoidMountState @ 0x3eef248 / 0`; `HumanoidSwimState @ 0x3eee920 / 0`.
- Transform/position/orientation/velocity: `Entity @ 0x3d033e8 / 49`;
  `WorldNode @ 0x3c23400 / 1`; `WorldPosition @ 0x3ba0d30 / 1`;
  `WorldTransform @ 0x3b8ef30 / 2`; `Position @ 0x3b8ee28 / 10`;
  `Velocity @ 0x3bb1f78 / 1`.
- World/region/streaming: `WorldData @ 0x3b98950 / 1`; `Scene @ 0x3d0787c / 2`;
  `SceneComponent @ 0x3d15bc8 / 1`; `SceneInstance @ 0x3d15280 / 1`;
  `StreamingTileResource @ 0x3c1ce90 / 1`;
  `StreamingTileStateResource @ 0x3c1dd68 / 1`.
- Cutscene/loading/menu: `Cutscene @ 0x3dfe4c0 / 0`;
  `InGameCutscene @ 0x3dfe558 / 0`; `HeavyCutscene @ 0x3dfe870 / 0`;
  `LoadingScreenMenu @ 0x3e62060 / 1`; `MovieMenu @ 0x3e614a8 / 1`;
  `MenuSaveDataDialog @ 0x3f192f8 / 1`; `PrivateRoom @ 0x3d67848 / 0`;
  `GameModule @ 0x3d5c730 / 1`.
- Cargo/vehicle/BB: `Vehicle @ 0x3bdd910 / 1`; `VehicleEntity @ 0x3e22e60 / 1`;
  `DSCargoStrandComponent @ 0x3dd3170 / 0`;
  `CargoStrandEntityResource @ 0x3dd74f0 / 0`; `BBPod @ 0x3d669d4 / 0`;
  `PlayerBBConfig @ 0x3d74958 / 0`; `DSDBBAliveHumanComponent @ 0x3de5cc8 / 0`;
  `DSBaggage2Manager @ 0x3dd2720 / 2`.

## Patch-oriented signature tool

Run from the repository root; this is the one-command verifier for the pinned build:

```sh
python3 -B mod/find_signatures.py "<game dir>/ds.exe"
```

The tool uses only the Python standard library. It reads and hashes the file,
refuses any other SHA-256, parses PE32+ sections with checked arithmetic, scans
only executable sections, and requires exactly one match per candidate. Patterns
are at most 32 bytes. Every relocatable branch/RIP displacement used by a pattern
is wildcarded. Each declared RIP reference must have ModRM mod=00, r/m=101 and a
fully masked disp32; its resolved target must lie in a non-executable PE section.
Zero matches, multiple matches, bad masks, invalid references and bad targets all
produce a nonzero exit and an explicit error. JSON reports the match count, match
RVA and resolved targets. No historical absolute address is a fallback.

Current results, all with `match_count: 1`:

| Candidate | Match RVA | Resolved RIP targets |
|---|---:|---|
| `DSPlayerEntity_sExportedGetLocalDSPlayerEntity` | `0x2757a30` | manager `0x7bc7568` (`.data`), type metadata `0x4b1acb8` (`.data`) |
| `Player_sExportedGetLocalPlayer_impl` | `0x23ca2fc` | manager `0x7bc7568` (`.data`), selection state `0x4b1acbc` (`.data`) |
| `WorldNode_orientation_matrix_body` | `0x1e04e80` | matrix constant `0x3b87f94` (`.rdata`) |
| `MenuSaveDataDialog_sExportedIsSaveDataLoadingOrRequested` | `0x3634fe0` | manager `0x7be6318` (`.data`) |
| `DSPlayerEntity_sExportedHasBaggage_body` | `0x26e8652` | related global `0x7be79b0` (`.data`) |
| `DSSoundNodeGraphBindings_sGetCutsceneSoundPlaying` | `0x2dd37e0` | sound global `0x7ae8700` (`.data`) |

The independent local-player paths resolving the same manager is useful static
corroboration, but not proof that either path is safe to call from a mod.

Ambiguity was measured, not post-filtered by a desired name. The first entity
position lock/copy window had 31 matches; a tighter window containing both
position loads still had 12. The shared WorldNode default-transform block had 3,
and the vehicle type-check sequence had 37. Those patterns were rejected. The
common reflection-registration prologue is also shared and is not used. Therefore
there is deliberately no accepted entity-position or vehicle-driving signature
in this milestone; their pinned RVAs below are analysis leads only.

## Object-layout hypotheses and exact live validation

“High” confidence describes the stated machine-level loads/copies in this build.
It does not imply high confidence in the semantic interpretation. No direct game
call or dereference is authorized by this table. Live work must first establish
the isolated runtime, safe game-thread hook, type/lifetime checks and read-only
observation.

- H1
  - Observation: Both local-player implementations use manager global `0x7bc7568`;
    `DSPlayerEntity` performs a type lookup. **Hypothesis:** this is the local-player manager path.
  - Confidence: High for the shared path; medium for lifetime/local semantics.
  - Live test: On the proven game thread, resolve both signatures independently
    and compare the manager in menu, gameplay, death and reload. Confirm only if both agree, gameplay yields a valid
    typed local object, and stale objects are rejected after transitions. Refute if they diverge, gameplay returns
    null/stale data, or the selected object follows a remote/NPC.
- H2
  - Observation: `Player_ExportedGetEntity` at `0x2361b80` returns pointer `Player+0x70`,
    or null for null Player; the DS wrapper also returns object `+0x70`. **Hypothesis:** this is the entity used for
    presence.
  - Confidence: High for offset; medium for entity meaning.
  - Live test: Follow the validated local Player and compare `+0x70` with the
    DS getter result. While using only local input, evaluate the position lead on that entity. Confirm if both pointers
    agree and only the controlled character moves; refute on disagreement, unrelated motion or stale reuse after reload.
- H3
  - Observation: `Player_ExportedIsLocalHuman` requires byte `Player+0x78 != 0` and
    `+0x79 == 0`; the manager filter reads the same bytes. **Hypothesis:** these are local/human selection flags.
  - Confidence: High for predicate; medium for flag meanings.
  - Live test: Record both bytes for the controlled human, another human/NPC
    and a remote player when available, including vehicle mounting. Confirm if the predicate selects exactly the local
    human in every case; refute if local becomes false or any non-local passes. Do not infer bit meanings beyond the
    observed predicate.
- H4
  - Observation: `Entity_ExportedGetPosition` at `0x2362af0` locks through entity
    `+0x288`, then copies 16 bytes from `+0xc8` and 8 from `+0xd8` (24 total). **Hypothesis:** position storage; scalar
    layout, units and axes are unknown.
  - Confidence: High for widths/offsets; low for numeric interpretation.
  - Live test: With a validated entity, sample all 24 bytes while stationary
    and after a measured 10 m walk, a jump and a teleport. Confirm a position interpretation only if values stay finite,
    are stable while stationary, change with the controlled entity, and one consistent scalar decoding gives the
    measured displacement/scale. Test float64 and packed alternatives rather than assuming three doubles. Refute on
    NaN/Inf during valid play, unrelated motion or inconsistent scale.
- H5
  - Observation: `Entity_ExportedGetWorldTransform` wrapper `0x2362c30` reaches helper
    `0x234c210`, which returns 60 bytes from `+0xc8..+0xdf`, `+0xe0..+0xff`, and dword `+0x100`. **Hypothesis:**
    position plus orientation and a final region/flags word.
  - Confidence: High for returned layout; low for final-word meaning.
  - Live test: Compare all 60 bytes with H4 and H6 during walking, rotation,
    teleport and a region boundary. Confirm transform semantics if position agrees, the middle values form a consistent
    orientation, and the final word changes only with a reproducible state/region transition. Otherwise reject the
    region/flags interpretation.
- H6
  - Observation: WorldNode position getter `0x1e0d260` copies 24 bytes at `+0x20`;
    transform getter `0x1e0d2c0` copies `+0x20..+0x5b`. Orientation helper `0x1e04e30` reads nine float32 values at
    `+0x38,+0x3c,+0x40,+0x44,+0x48,+0x4c,+0x50,+0x54,+0x58` and expands them into a 64-byte 4x4 matrix. **Hypothesis:**
    3x3 orientation plus position.
  - Confidence: High for widths/offsets; medium for matrix orientation.
  - Live test: On a validated WorldNode, yaw exactly 90 degrees, then
    pitch/roll and translate without rotating. Confirm if the nine values remain finite and orthonormal within measured
    tolerance, rotation changes only the 3x3 portion, and translation agrees with H4/H5. Determine row/column order and
    axes from the 90-degree cases; refute orthonormal rotation if those invariants fail.
- H7
  - Observation: Entity velocity implementation `0x234c180` returns 16 bytes through
    object `+0xb0`, virtual slot `+0xc8`; fallback uses `+0xb8` and virtual slot `+0x130`. Angular wrapper `0x23628b0`
    uses `+0xb0`, slot `+0xd8`, also returning 16 bytes. **Hypothesis:** linear/angular velocity vectors, possibly with
    padding.
  - Confidence: High for call paths; medium for vector semantics.
  - Live test: After H4 establishes units and axes, sample position and both
    16-byte results at a fixed game-thread cadence while stationary, walking and driving. Confirm linear velocity only
    if it is near zero at rest and matches finite differences of position within measured timing error; confirm angular
    velocity by a controlled 90-degree turn. Identify any padding by invariance. Refute on inconsistent scale, axes or
    unrelated changes.
- H8
  - Observation: `HumanoidController_ExportedGetMove` at `0x350fd60` reads float32
    `+0x14c` and `+0x150`. **Hypothesis:** two local move/input components, not world velocity.
  - Confidence: High for float loads; low-medium for normalization/meaning.
  - Live test: Record both values with neutral input, full deflection in four
    directions, walking and sprinting. Confirm a normalized move vector if neutral is zero, full deflection stays within
    [-1,1], directions are repeatable and magnitude responds to input rather than world speed. Any sustained
    out-of-range or speed-proportional result refutes normalization; H7, not this field, must establish world velocity.
- H9
  - Observation: `AnimationManager_ExportedGetFloatAnimationVariable` at `0x2396fe0` uses
    manager pointer `+0x58`, record stride 24, and float32 record `+0x20`. No bounds check is visible for caller index
    EDX. **Hypothesis:** animation-variable records.
  - Confidence: High for addressing; low for safe indices/lifetime.
  - Live test: First recover the valid manager and index through the export's
    own caller/metadata. Then read a known variable through the normal path during idle, walk and ragdoll. Confirm only
    if the value stays finite and follows that named variable; refute if it is unrelated or index lifetime changes.
    Never probe arbitrary indices: a crash or out-of-bounds read is not validation.
- H10
  - Observation: `VehicleEntity_sExportedIsDriving` implementation `0x2fa7450` uses dword
    `+0x4cc`, dword `+0x63c`, pointer `+0x528`, type checks and a mode argument. **Hypothesis:** driving is a composite
    state, not one boolean.
  - Confidence: High for composite predicate; medium for field meanings.
  - Live test: Capture all three fields and both mode results on foot,
    entering, seated stationary, moving and exiting. Confirm the export if its output matches actual driving in every
    state and mode; use the export rather than guessing a flag. Any mismatch refutes the field interpretation. A single
    field changing is insufficient confirmation.
- H11
  - Observation: Baggage body `0x26e8652` reads global `0x7be79b0`, gates on
    global-object dword `+0x14 <= 2`, then follows player(?) `+0x54d0`, pointer `+0x50`; later records compare dword
    `+0xc8` with a requested ID. **Hypothesis:** cargo/baggage lookup state.
  - Confidence: High for accessed offsets; low-medium for owner and ID semantics.
  - Live test: With validated objects, observe adding, removing and rearranging
    one known cargo item. Confirm only if the relevant record appears/disappears with that item and `+0xc8` consistently
    equals its independently observed ID; refute on unrelated records or unstable IDs. Establish all pointer lifetimes
    before dereferencing.
- H12
  - Observation: BB affection path reaches `0x27a2f10`: return dword `+0x7844`, except
    byte `+0x7851 != 0` forces zero. **Hypothesis:** BB affection value plus suppression/reset state.
  - Confidence: High for returned predicate; medium for affection semantics.
  - Live test: During validated BB gameplay, record both fields through
    soothing, crying and any affection gain/loss. Confirm if the dword tracks the independently displayed affection and
    the byte explains forced-zero intervals; refute if displayed affection moves without this value or suppression
    disagrees. Range and maximum remain unknown until measured.
- H13
  - Observation: Save-dialog getter `0x3634fe0` reads manager `+0x328` count and `+0x330`
    pointer array; an entry with dword `+0xc` in 6..15 yields true. **Hypothesis:** save-data loading/request state
    only.
  - Confidence: High for predicate and narrow scope.
  - Live test: Trigger menu save, save completion, load and an unrelated
    level/streaming transition. Confirm the narrow predicate if it becomes true only for matching save-dialog operations
    and entry states match 6..15. If ordinary world loading never changes it, reject it as a general loading gate rather
    than treating that as failure of the narrow predicate.
- H14
  - Observation: Cutscene-sound getter `0x2dd37e0` reads global `0x7ae8700` and calls
    another function when non-null. **Hypothesis:** cutscene audio state, not visual cutscene state.
  - Confidence: High for audio-specific call path; low for visual gating.
  - Live test: Compare it during gameplay, an audible cutscene, a muted
    cutscene and cutscene exit. Confirm only that it tracks the observed audio condition. If muted/visual states
    diverge, refute visual-cutscene use. Presence suppression needs a separate visual/loading observation.

Rejected or insufficient leads:

- `GameModule_sExportedIsGameLoading` resolves to `0x1920dc0`, which is just
  `xor al, al; ret` in this build. It provides no working loading-state evidence.
- `LoadingScreenMenu`, `MovieMenu`, `PrivateRoom`, streaming resources and BB/cargo
  type names are inventory leads only; no safe state field was established.
- Entity position and vehicle driving need new, distinctive signatures before
  runtime use. Their layout observations above are not accepted scanner results.

## The local player's pose, decoded live

**Evidence:** Live, 2026-11-01; read-only discovery, one walk and one quarter turn.

The derived H1 fast path (`player = *(manager + 0x48 + 8*index)`, selection record at the `Player_sExportedGetLocalPlayer_impl`
selection target minus 4: index, mode 1, kind 2, null pointer) yielded a coherent player for 657 samples after the owner
pressed Continue; the manager global is null at the main menu. With the entity at `player + 0x70`:

- H4 position, `entity + 0xc8`
  - Decoding: 3 x float64 (x, y, z), z up
  - Evidence: stationary to the millimetre for 30 s; a straight walk of about 38 units at about 4 units/s; stationary
    again. The float32 alternative is nonsense. Units: consistent with metres (Decima convention, walking pace); not yet
    measured against a known distance.
- H5 rotation, `entity + 0xe0 .. + 0x103`
  - Decoding: 3 x 3 float32, row-major; the 60-byte transform's final word is m22 (1.0 on flat ground)
  - Evidence: unchanged while walking straight (about 172 degrees), a smooth rotation of about 81 degrees during the
    owner's quarter turn with the position unchanged; rows stay unit length and orthogonal to 0.001.
- Forward vector
  - Decoding: row 2: (m10, m11, m12)
  - Evidence: walking heading from the position track is -97.3 degrees; row 2 points at -97.5 degrees. Row 1 is the
    right vector.
- H3 local-human flags, `player + 0x78/+0x79`
  - Decoding: `01 00` for the whole run
  - Evidence: matches the game's own predicate for the local human.

Still UNVERIFIED: lifetime across reload and death, behaviour in vehicles, the slow selection path, and a world/region id
(the transform has no extra word for it). H6 (WorldNode) is not needed for presence while H4/H5 hold.

## Unknowns and required next evidence

- Player/entity/manager type identity, ownership, generation, destruction and
  reload behavior; a safe game-thread callback and supported calling convention.
- Position scalar types, metres/other units, axes, origin, region/cell meaning,
  cross-region conversion and explicit teleport detection.
- Concrete velocity virtual targets, vector padding, angular representation and
  timing relative to the sampled transform.
- Skeleton/pose representation, safe animation IDs/index bounds, action mapping,
  ragdoll handling and remote actor/puppet creation. No animation write is safe yet.
- A general loading/streaming/menu/private-room/visual-cutscene gate. Save loading
  and cutscene sound are not substitutes.
- Vehicle/cargo/BB field meanings and lifetimes, and any presence flag mapping.
- Signature survival on another patch. Uniqueness and RIP validation are proven
  only for the pinned bytes; no other build may be scanned as if compatible.
- All live behavior. `GameProvider` must remain unavailable until these gates pass.

## Puppet leads: script-binding exports

**Evidence:** Static, 2026-11-02; nothing called.

Method: each exported name has one RIP-relative `lea r8,[name]` in a registration function; 0x17 bytes earlier
`lea rax,[impl]` loads the implementation, and `lea rdx,[desc]` 0xa bytes later loads the short name. Calibrated on two
addresses known from earlier analysis (`Entity_ExportedGetPosition` 0x2362af0, `Player_ExportedGetEntity` 0x2361b80):
both match. Tool: a 40-line scanner over the pinned exe (kept in session scratch, not committed yet). RVAs are for build
13300582 only and are leads, not accepted signatures (`find_signatures.py` has not been extended).

| Export | Impl RVA | Body (first instructions) | Reading |
|---|---:|---|---|
| `SpawnSetup_ExportedCreateEntityFromSpawnSetup` | 0x18f5a20 | `xor eax,eax; ret` | **stub in retail**: always null. Dead end. |
| `BuddyManager_sExportedRequestSpawnBuddy` | 0x18e9b10 | `ret` | stub. |
| `EntityResource_ExportedCreateEntity` | 0x23806a0 | 4 register args + byte + 2 pointers + pointer to a 16-byte tagged value, forwards to 0x2374400 | **real**. Puppet candidate: create an entity from a character resource. Argument meanings UNKNOWN. |
| `EntityResource_ExportedCreateEntityWithParent` | 0x2380630 | real body | candidate. |
| `EntityResource_ExportedCreateDamageEntity` | 0x23805b0 | real body | not for puppets. |
| `Entity_ExportedSetWorldTransform` | 0x2361ea0 | null check on rcx; calls 0x22dff80 (rcx=entity, rdx passed through) then 0x235bf60(entity, 0) | drive the puppet from the received pose. Transform layout presumably the 60-byte H5 block; UNVERIFIED. |
| `Entity_ExportedPlaceOnWorldTransform` | 0x2361c00 | real | alternative placement. |
| `Entity_ExportedSetVisible` | 0x2361e90 | null check, tail jump 0x235f640 | hide while stale. |
| `Entity_ExportedRemove` | 0x2361c20 | `jmp 0x234caa0` | despawn on disconnect. |
| `Entity_ExportedSetSleeping` / `SetInvulnerable` | 0x2361e20 / 0x2361d90 | real | keep the puppet out of physics/damage. |
| `DsNpcGeneralCommand_sExportedTeleportNpc` | 0x2bf7930 | real | NPC teleport. |
| `Spawnpoint_ExportedSpawn` / `MultiSpawnpoint_ExportedSpawn` | 0x23da6c0 / 0x23da650 | real, need a placed spawnpoint object | possible but needs a spawnpoint instance. |

Open before any call: which EntityResource to use (the local player's entity probably references its own resource;
cloning Sam may bring player-controller components; an NPC porter resource would be safer), the eight CreateEntity
arguments (read the game's own callers of 0x2374400), entity lifetime/ownership, and a game-thread hook to call from.

### The creator behind `EntityResource_ExportedCreateEntity` (0x2374400)

**Evidence:** Static.

Hypothesis from the body: `CreateEntity(EntityResource* res /*rcx; null -> null*/, const double pos[3] /*rdx*/,
const float rot[3][4] /*r8: 3 rows, 16-byte stride, xyz used*/, name_or_id /*r9: converted, stored at entity+0x50*/,
bool place /*if set: 0x235a010(entity,&transform,1,0)*/, instigator /*optional: 0x235df30(entity,a)*/,
attack_event /*optional: 0x235d5f0(entity,b)*/, tagged_value /*16 bytes by pointer; 0x23c8130(value,entity)*/)`.
It builds a 60-byte transform (3 x f64 position + 3x3 f32 rotation, the live H5 layout), calls `0x2378cf0` on it,
creates through `res->vtable[0x80/8](res, &transform)`, then adds the entity to the world through the global at
0x7bc4e70 (`vtable[3](mgr, entity, 0, 0, 0)`). The game's own code does not call 0x2374400 except through the export.

`Entity_ExportedGetResource` (0x2362ba0): null check, then `0x1dde990(entity+0x58)`: the entity's resource reference
lives at +0x58. Candidate puppet chain, all through the game's own functions: local entity (live, `player+0x70`) ->
GetResource -> CreateEntity(resource, pose) -> SetWorldTransform per received pose -> SetVisible/Remove.
Risks: Sam's resource may carry player-only components (camera, input, BB, cargo); an NPC porter resource avoids that
but must be found. `PlayerGame_ExportedSwitchPlayerCharacter` (0x2642cf0) suggests character resources are swappable.

### Message pump and creator arguments

**Evidence:** Static, 2026-11-02.

`python3 -B mod/find_message_calls.py "<game dir>/ds.exe"` is a reproducible,
read-only inventory for the same pinned SHA-256. It parses the ordinary USER32
imports and AMD64 exception directory, scans executable sections for RIP-relative
indirect call/jump candidates, follows direct rel32 callers of jump stubs, and
reports LEA references to containing function starts. It reports **byte candidates**,
not decoded instructions; register-indirect uses and delay imports are outside its
inventory. Function bounds are exception-directory ranges, not complete semantic
functions. Synthetic tests cover bounds, signed displacements, data decoys,
import thunks, malformed images, missing imports and the hash refusal.

Focused `objdump` disassembly from the exception-directory start independently
confirmed the following instruction boundaries and targets on the pinned file:

| API | IAT RVA | Call RVA | Containing range (end exclusive) |
|---|---:|---:|---|
| PeekMessageA | 0x3b3a7b8 | 0x1a19381 | 0x1a19350–0x1a193df |
| GetMessageA | 0x3b3a7c0 | 0x1a19398 | 0x1a19350–0x1a193df |

The pump peeks without removing (fifth argument 0), then gets, translates and
dispatches at most 100 messages per invocation. A zero GetMessage result returns
false; a negative result is not specially handled by this game function. No
thread identity or world-mutation phase follows from this code alone.

There are no E8/E9 byte candidates targeting the pump start. Instead, LEA at
0x1a16cae in constructor range 0x1a16c20–0x1a17050 resolves to the pump and the
following store puts it at application object +0xc0. The object's vtable is
0x3ba6488. The routine at 0x1a17a90 reads +0xc0 and invokes it through RAX at
0x1a17aea. Its pointer occurs at 0x3ba6660 (vtable offset +0x1d8); a global
counter at 0x577d68c guards reentrancy around this invocation. These are static
links, **not proof of a safe game-thread callback**. That counter also means a
hook must not assume message dispatch is a unique frame boundary. Thread ID,
outer caller stack, cadence in gameplay/loading, and overlap with world jobs
remain unknown. Do not drive an entity creator from either message API yet.

The creator's arguments 6 and 7 now have stronger static names:

- 6
  - Evidence: Creator passes it to 0x235df30. Registered `Entity_ExportedSetInstigator` resolves to 0x2361d30 and
    tail-jumps to the same routine after checking existing fields.
  - Interpretation: Instigator, not an arbitrary attachment pointer. Exact pointee layout/lifetime unknown.
- 7
  - Evidence: Creator passes it to 0x235d5f0. Registered `Entity_ExportedSetAttackEvent` resolves to 0x2361c70 and
    tail-jumps there.
  - Interpretation: Attack event, not a parent pointer. Exact pointee layout/lifetime unknown.
- 8
  - Evidence: Export copies 16 bytes; helper 0x23c8130 reads signed tag byte +0, switches on tags 1/2/3, and loads a
    pointer at +8 in tags 1/2. Other tags return without those actions.
  - Interpretation: A tagged value; **the earlier UUID hypothesis is rejected**. Zero tag performs no branch action in
    this helper, but a safe complete spawn contract is not proven.

The helper unconditionally reads the tag through argument 8: null is not an
acceptable default pointer. Its type name and tags' complete semantics remain
unknown. A raw zero-initialized 16-byte value would exercise only the observed
no-action branch; that does not establish a valid resource/lifetime contract.
No creator or transform setter was called in this pass. Whether Sam's resource
creates camera, input, BB or cargo components is still unknown.

Verification for this pass: pinned-file scanner and focused disassembly ran;
10 synthetic scanner tests and the full repository `make test` passed (including
28 core and 33 pose mutants plus the proxy protection oracles). No game launched,
no live thread identity observed, and no actor created.

### Message-thread observation: menu, loading, movement and pause

**Evidence:** 2026-11-02.

The opt-in proxy observer (`redirect/thread_trace.h`, `COOP_THREAD_TRACE=1`)
was first exercised by a Windows fixture probe: two threads, nested dispatch,
message/flag and LastError preservation, GetMessage positive/zero/negative
results, disabled mode, invalid configuration refusal, enforced-network
requirement and process-creation-time refusal. Four recorder mutants and six
reader tests passed their oracles. The repository's full `make test` and Windows
cross-build passed before the game observation.

A supervised single disposable instance of the pinned build then produced 906
published records (entry/return pairs), zero dropped pairs, and counters of
45,326 PeekMessageA and 9,947 GetMessageA calls. The only observed thread ID was
9316. Independent pose sampling produced 844 samples, 422 with a local player;
position spans were about 42.95/15.40/11.23 metres in adapter axes, peak sampled
speed 5.32 m/s, and the final paused sample had speed zero. The owner identified
the menu and completed the requested load/walk/pause sequence. A valid pose alone
does not establish a pause or visual-cutscene gate.

The common captured return-address chain was:

`0x1a19387` (Peek) or `0x1a1939e` (Get) -> `0x1a17aec` ->
`0x263d2ae` -> `0x263a869` -> `0x263753d` -> `0x18e9e88` ->
`0x18ea224` -> `0x18ea0a6` -> `0x3b0405e`.

Focused disassembly confirms the caller at 0x263d2a8 dispatches application
vtable slot +0x1d8 through the application global at 0x577d3f0. Routine
0x2637510 loops over calls to 0x263a5d0 and 0x263b860. The former calls
0x263cfe0 at 0x263a864 (return 0x263a869); after that return it iterates
subsystems via vtable +0x8 at 0x263a8a8, calls 0x263ec30, then iterates via
vtable +0x10 at 0x263a8f6. Those subsystems' types and their job synchronization
contracts remain unknown. Do not infer a completed world-job barrier here.

Earlier startup/loading samples also had paths through 0x263094f or
0x1a9862e/0x2630985, then 0x262c353/0x18e9e6c. Thus the message APIs are not
exclusive to the steady main-loop phase. Every sampled live depth was 1, while
the synthetic Windows probe demonstrated depth >1: absence in this sample is
not proof that the game cannot reenter dispatch.

**What this establishes:** a concrete, live-observed game-thread candidate and
its common main-loop caller. It does not establish entity-creation safety,
resource ownership, a visual cutscene gate, or a world-mutation phase. No entity
creator or transform setter was called. A future experiment should restrict
itself to the reviewed caller path and game-thread identity, reject nested or
unavailable-world states, and validate the complete creation/lifetime contract.

Additional static caution: the resource helper at 0x1dde990 (used by
`Entity_ExportedGetResource`) follows a descriptor and can execute reference-count
operations (`lock xadd` at 0x1dde9cf) on one branch. Treat it as an engine call
with side effects, not as a substitute for a guarded read from a worker thread.

The run was stopped by recorded process identity. Both copies passed post-run
source/copy verification; original saves were unchanged immediately and after a
30-second settle check. Both copies received matching source-built proxy and mod
DLLs and fresh isolation/module/network probes before the run. The observer is
opt-in and changes no mod wire identity. Windows scope and enforced-network gate
mutants were also rejected by the fixture probe. These checks do not turn the
candidate into a verified entity-mutation API.

### First guarded creator experiment: missing player controller

**Evidence:** 2026-11-02.

An opt-in dispatcher successfully entered the mod on the observed startup/main
thread, after an empty PeekMessage return, with the independently checked return
chain `1a19387 -> 1a17aec -> 263d2ae -> 263a869 -> 263753d`.
This verifies callback delivery, not a world-job barrier or mutation contract.

One supervised native creator invocation using the loaded local Sam's resource
crashed before returning an actor. No transform setter or removal call ran.
The owner-provided crash stack contains `23806eb -> 237451c -> 23500e4 ->
237c5c3 -> 271fa8e -> 373a94d -> 351b5c5 -> 27e6510 -> 26b8b00`.
The faulting instruction writes through RCX, which was zero.

Static inspection of the pinned executable explains that null: component init
at 27e63c0 looks up metadata 4bb2770 through helper 22b2a60 at 27e6476.
That metadata names DSPlayerController. The returned component is retained in
R14 and at component+418; at 27e650b it is passed as RCX to 26b8b00 without
a null check. That callee starts by writing RCX+5370. This matches the observed
stack and null register. The generic resource path did not supply this required
controller. Whether other player-only parts (camera/input/BB/cargo) can be
safely cloned remains unknown.

Creator helper 2374400 calls activation 234f3e0 before return site 237451c;
its placement-flag check follows that activation. Changing placement or the
optional tagged value does not address this failure. Do not bypass the null
write or skip the initializer: subsequent calls need the same controller.
The native local-Sam backend now refuses resource approval before calling the
creator, emits `resource_rejected`, and has no config override. A missing
approval callback also refuses. A mutant proves that removing this gate lets
an unapproved fake resource reach creation. Next research needs a standalone
NPC resource or the supported player-controller construction context.

Additional ABI verification: Remove at 2361c20 tail-jumps to 234caa0, whose
second argument (DL) selects immediate versus queued removal. Pass false for
the reference-owning queued task; typed host and Windows stubs test this.
The creator's fourth argument is a non-null C string, not a string object.
Its rotation occupies three 16-byte rows; the transform setter reads 60 bytes.

The failed test copy was stopped by process identity. Original saves were
unchanged immediately and after a 30-second settle check; both copies passed
post-run source verification (archive contents were not rehashed). These checks
do not make the failed creator call safe.

### Player context supplies the missing controller before activation

Static follow-up on the same pinned executable (no new engine calls):

- 2638880: Player-specific entity assignment. When player+78 is true and +79 false, constructs DSPlayerController then
  attaches it to the target entity.
- 26388e2 / 26388e9: Loads DSPlayerController metadata 4bb2770, calls generic component construction 22b4fc0 with R8=0
  and a generated 16-byte identifier in R9. RDX comes from global 4e14178; its exact type is unknown.
- 26388ee–26388f4: Passes the returned controller as RDX, target entity as RCX, to attachment thunk 2348210 -> 2348220.
- 26388ff: Calls base player assignment 23c7e50, which replaces player+70 at 23c7f21. Calling this with the local player
  would change its controlled entity.
- 37447e0: Player/context creation helper: calls 2380920 to allocate/initialize a 0x1f0-byte creation context, writes
  player pointer at context+f8, related entity pointer at +98, and creation mode at +94. Calls 237dc10, then 2375ba0 to
  obtain the result.
- 2373720: Context-driven creation: resource virtual+80 call at 23737aa, owner callback virtual+80 at 2373877 using
  context+f8, then component activation 234f3e0 at 23738b8, then world-manager virtual+18 at 2373905.

This independently explains the ordering absent from generic export 2374400:
the owner callback can attach the required controller **before** activation.
`PlayerGame_ExportedSwitchPlayerCharacter` 2642cf0 jumps to 262a030, which queues
a task carrying callback 26398c0. That callback invokes 37447e0 on its player,
then performs another player assignment. These are player replacement paths,
not a proven independent-puppet API. Do not call them with the live local player.
An isolated player context would need construction/registration, input/camera
exclusion and cleanup contracts; those remain unknown.

The metadata catalog (`find_actor_types.py`) finds these concrete resource leads:

| Type | Metadata RVA | Getter RVA | Vtable candidate RVA | Factory slot +80 RVA |
|---|---:|---:|---:|---:|
| HumanoidResource | 4ec16b0 | 3737880 | 3f3bb98 | 2366570 |
| DSPlayerEntityResource | 4bc92e0 | 2711b90 | 3d7d010 | 2366570 |

DSPlayerEntityResource derives from HumanoidResource, which derives from
ControlledEntityResource. Both factory slots jump to 2373940, which asks virtual
+68 for the entity type, allocates through 1a8eee0 and copies the transform.
Virtual +68 on DSPlayerEntityResource resolves through getter 270fd70 and
pointer slot 4bb59c8 to DSPlayerEntity metadata 4bc6e00. On HumanoidResource,
getter 3737030 reads slot 4ebf408, whose static value is Humanoid metadata
4ec1530. Thus the shared factory can allocate different entity classes.
These are static initialized pointers; the read-only catalog labels the result
`static_entity_type` rather than claiming a runtime class/lifetime observation.
Sharing a factory does not mean sharing a spawn contract. HumanoidResource is
a possible NPC lead, not an approved standalone resource; no live instance has
yet been identified by the new collector. Its bounded read-only heap inventory
is available as `read_actor_resources.py`; no production DLL or build identity
changed in this follow-up.

### Live resource inventory: NPCs are not HumanoidResources

**Evidence:** Read-only (2026-11-02).

One supervised run of one copy, early Episode 1, with only query/VM_READ handles:
no injection, no engine call, no creation. The whole private address space
(about 10.4 GB) was scanned to exhaustion more than once, including while the
player carried the episode's corpse.

- `read_actor_resources.py` found only the player's resource
  (`ds/entities/player/ds_player_character`, DSPlayerEntityResource). No plain
  HumanoidResource was loaded at any point.
- A wider scan over every vtable whose slot 0 is a reviewed type getter with
  ControlledEntity or ControlledEntityResource ancestry found no Humanoid entity
  other than DSPlayerEntity. The loaded NPC resources are
  **DSControlledEntityResource** (`ds/entities/npc/mule/pe_mule`,
  `.../pe_demens`, catchers, gazers, animals) and DSDeliveryBotEntityResource,
  plus many cinematics resources.
- Resource layout matches the player's: +30 path string, +48
  SphereBasedActivationPolicy (NPC), +98 Decima array (count/capacity, pointer)
  of 40 component resources, +140 DSNpcImpactEffectResource, +148
  DSGroundMoveEntityUpdaterResource. The MULE component list has no
  DSPlayerPadOperator, Camera, DSPlayerInventory or DSPlayerLife component, which
  the player's list has. It does have AI, combat, patrol, weapon and Odradek
  components (DSAIIndividual, AIHelper, DSPatrol, DSNpcCombatSettings,
  DSMuleWeapon, DSMuleOdradek); demens adds DSDemensComponentResource.
- A bounded (4 GiB, incomplete) reverse-pointer scan attributed no live
  DSControlledEntity to the MULE resources: loaded, apparently not instanced.

So the HumanoidResource lead does not reach NPCs in this build. A MULE-family
resource is a loaded standalone NPC candidate without the player-controller
dependency, but it carries hostile AI. Whether its activation needs other
context, and how to keep its AI inert, are unknown. The creation quarantine is
unchanged and nothing here approves a spawn.

### MULE resource creation path

**Evidence:** Static, 2026-11-02; nothing called.

All five ControlledEntityResource classes share factory slot +80 (2366570 ->
2373940). They differ in the entity-type slot +68, which reads a static class
pointer:

| Resource | +68 getter | Entity class created | +70 / +78 |
|---|---:|---|---|
| DSControlledEntityResource (MULE, demens, cinematics) | 2da4880 -> 4c5d438 | DSControlledEntity | DSControlledEntityRep / NetControlledEntity |
| HumanoidResource | 3737030 -> 4ebf408 | Humanoid | HumanoidRep / NetHumanoid |
| DSPlayerEntityResource | 270fd70 -> 4bb59c8 | DSPlayerEntity | |

The failed Sam creation faulted in function 27e63c0, which is DSPlayerState
vtable 3d82348 slot +2c8. DSPlayerState (metadata 4bcf7d0) is a
**HumanoidSubState**, built from the player resource's +2e0 array of
DSPlayerStateResource. Its `FindComponentByType` lookup (22b2a60) for
DSPlayerController (a HumanoidController component, metadata 4bb2770) returned
null. The MULE resource object ends before +2e0 and creates a DSControlledEntity,
which is not a Humanoid. So this crash path has no static reason to run for a
MULE resource. This is untested, and other activation requirements are unknown.

Exports for keeping a created NPC quiet, resolved with the method above
(calibrated on GetPosition 2362af0, Player GetEntity 2361b80):

| Export | Impl RVA | Reading |
|---|---:|---|
| `Entity_ExportedFindComponentByType(entity, rtti)` | 2361990 | null checks; `22b2a60(entity+90, rtti)` |
| `Entity_ExportedFindComponentsByType` | 23619b0 | |
| `EntityComponent_ExportedRemove(component)` | 23618c0 | `235b930(component+48 /*owner*/, component)` |
| `Entity_ExportedSetSleeping(entity, bool, byte)` | 2361e20 | sleeping flag is bit 8 of entity+88; vtable +a0 sleep / +a8 wake |
| `Entity_ExportedSetFaction` / `SetDefaultFaction` | 2361d00 / 2361c90 | |
| `Entity_ExportedSetInvulnerable` / `SetVisible` | 2361d90 / 2361e90 | |
| `AIIndividualComponent_ExportedGetAIIndividual` | 241dd20 | returns component+50 |
| `AIIndividual_ExportedIncrementIgnoreOrderCount` | 2562e10 | |
| `DSNpcCombatSettings_ExportedSetCombatSettings` | 2b9e550 | |

Component class metadata for the MULE's AI-related parts: DSAIIndividualComponent
4c289a0, AIHelperComponent 4af5990, DSPatrolComponent 4c1d300, DSMuleComponent
4c116f0, DSMuleWeaponComponent 4c12540, DSNpcCombatSettingsComponent 4c1c6b0,
DSMuleOdradekComponent 4c15b60, DSNoticeAndKnowledgeReceiveComponent 4c23180,
DSGroundMovementComponent 4c60400, DSDemensComponent 4c1abb0.

Candidate plan for a later supervised experiment (not authorized; the creation
quarantine still refuses every native resource): create from a loaded pe_mule
resource far from the player, then immediately make it invulnerable, neutral and
quiet (find and remove the AI, patrol, weapon and Odradek components, or sleep
it), and drive it with SetWorldTransform. Unknowns: whether removing components
after activation is safe, whether sleeping stops animation as well as AI, what
the NPC looks like as a stand-in for the partner, and the entity lifetime under
world streaming.

## The resident Sam double: DSPlayerAKukanEntity

**Evidence:** Read-only (2026-11-02).

The pinned build ships two Sam doubles that are plain `Entity` subclasses (not
`DSControlledEntity` or `HumanoidEntity`), built by the shared entity factory
2366570:

| Class | Resource vtable | Entity vtable | Notes |
|---|---:|---:|---|
| `DSPlayerAKukanEntity` | 3d7dcf0 | 3d7de48 (type getter 2711a80) | resource `ds/entities/player/akukan/ds_player_akukan_entity`; depends on the Sam model, Sam's morpheme network, facial rig, voice and the Odradek |
| `DSPlayerMotionEntity` | 3d7d490 | 3d7d5e8 (ctor 26f4f00) | used by one mission scene only; not loaded in the runs below |

"AKukan" is read here as 亜空間 (subspace), so the double is probably Sam's
private-room body. That is a guess and UNVERIFIED. Game code at 2922cc0 treats `DSPlayerEntity` and
`DSPlayerAKukanEntity` alike when fetching `DSBaggage2CarrierComponent`.

Live, read-only, with the porter in open world in Episode 1 (two runs):

- One live `DSPlayerAKukanEntity` exists. It has 15 components: AKukanConfig, AKukanInventory,
  Baggage2Carrier, Voice, CustomSound, MorphemeAnimationManager, DSTalk,
  FacialRigManager, FacialRig, DSCoverAndAnimModel, DSCoverModel, ArtPartsData,
  NodeGraph, SkinnedModel and FixedPositionMover. It has no AI, controller, pad
  input or player state (which is what crashed the Sam clone above).
- It is parked at (0,0,0) with identity rotation, asleep and hidden. Its flags at
  entity+88 read 0x232850551; the porter's read 0x232854453.
- Flags at entity+88: bit 1 = visible (SetVisible 2361e90 → 235f640 sets or clears it),
  bit 8 = sleeping (SetSleeping 2361e20 calls vtable +a0 to sleep and +a8 to wake;
  the third argument is passed through to +a0 and its meaning is unknown).
- Entity tree, as walked by the engine's own transform propagation
  (235bf60): +70 parent, +78 first child, +80 next sibling. A dynamic child array
  also sits at +240 (count, capacity) / +248 (pointer).
- Pointer path, checked by type and by the child's parent slot at every step:
  porter `DSPlayerEntity` → child `CameraEntity` (vtable 3d198e8, getter
  242daf0) → child `DSPlayerAKukanEntity`. The double's parent chain is exactly
  `CameraEntity` → `DSPlayerEntity`. A complete reverse-pointer scan of the
  process found it referenced only by its own components and children, AI notice
  publishers, render effects, a shared gimmick and the position telemetry. No
  global singleton holds it.
- SetWorldTransform (2361ea0 → 22dff80) copies the 60-byte block to entity+c8
  under a lock at entity+288, sets flag bit 0, then 235bf60 sets bit 4 on the entity
  and its subtree. The double sat at the world origin while its parent camera
  moved with the porter, so placement is not simply relative to the parent.
  A woken double does NOT keep a position set this way. Its `FixedPositionMover`
  (vtable 3d0d270, at double+b0, owner at mover+48) stores its own 60-byte
  transform at mover+58 (position) / +70 (rotation). Its constructor 23b1eb0 sets that
  to origin/identity, and its update (vtable slot 38, 23b6dc0) copies it back into the
  entity through 22dff80 every frame unless the entity sleeps. No setter was found, so
  the backend writes mover+58 as well, and restores it on release.

Live results, 2026-11-02, unattended disposable copies with networking enforced:
- one copy, `echo`: the double appeared beside the porter and followed him;
  release restored the resting flags exactly (0x232850551) at the origin.
- two copies from the same save, `peer`: each copy showed the other porter
  through its own double. The double's position in one copy matched the other
  copy's porter exactly. Saves were unchanged and both copies verified after every run.
- the double has no locomotion animation yet. It runs a different animation network from
  the porter (`sam/references/akukan`; its variable ids differ). That network does contain
  `Speed`, `DSMove`, `Move_Float` and `Move_Float_Interp`, and the backend sets them through
  `AnimationManager_Exported{Init,Set}{Bool,Float}AnimationVariable`
  (2397050/23970b0/23971e0/2397220; `Init(manager, name)` returns an index). The ids are valid
  and the manager updates (`Distance_To_Camera` changes), but the double holds a near-bind pose
  while moving. The prefetch index explains why: `sam/references/akukan` is 1.0 MB against
  121 MB for the porter's `sam/sam`, so the private-room network carries almost no clips.
  A walking double needs the `sam/sam` network.
- Walking works (2026-11-03, live). The manager (vtable 3d09910) holds its
  `MorphemeAnimationManagerResource` at +30 and its network instance at +a0. That instance's
  `MorphemeNetworkDefResource` is at instance+38 (the double's def has 0x1d3 entries, the
  porter's 0x2da3). The manager method 23a2fc0(manager) builds a new instance from
  resource+d8 into +a0. It neither frees nor unregisters the old one, so it is not torn down.
  The backend points the double's resource+d8 at the porter's definition only for the call, then
  restores it. It keeps the old instance pointer and puts it back on release (the borrowed
  instance stays allocated). With the porter's network, the same
  `Speed`/`DSMove`/`Move_Float`/`Move_Float_Interp` settings give a normal walk.
  The borrowed instance is kept after release and swapped back in on the next borrow of the
  same manager, verified live over three cycles. A world reload builds new managers, so a new one
  is made.
- Animation variable slots: manager+50 is the u32 count and +58 points to 48-byte slots
  (+0 a pointer to the C-string name, +8 the network control id or -1, +20 the value as an f32
  or a byte). Measured on the porter: walking sets `Speed`, `DSMove`, `Move_Float(_Interp)`,
  `RealMoveSpeedInterp`, `Move_Speed_Config` and `RealSpeedFrame`. Sprinting sets `Sprint` and
  `RunToDash_Rate(_Interp)`. Crouching sets `Is_Crouch`, `Crouch_Rate` = 1 and
  `Stance_Change_Level`. The mod reads `Sprint` and `Is_Crouch` read-only into the presence
  flags (`ds::Sprint`, `ds::Crouch`), and the receiver sets `Sprint`, `Is_Crouch` and
  `Crouch_Rate` on the double. Jumping sets `Is_Jump`, `Action_Move` and `Is_Actions`, and clears
  `Is_BasicAction`. These, with `Is_Fall` and `Is_Landed`, travel as bits in the wire `action` field,
  and the receiver sets the same bools on the double (`Is_BasicAction` = not `Is_Actions`), which
  makes it jump.
- The double's three `DSPlayerAKukanEffFloorEntity` children (vtable 3d7db80) draw the
  private room's yellow floor ring under it once it is shown. Parked, they are hidden and asleep.
  Waking the double wakes them, and an awake floor effect shows itself again every frame, so
  SetVisible alone does not hold. While the double is borrowed, the backend records each one's
  visible and sleeping state and hides and sleeps them on every tick. On release or yield it
  restores the recorded state.
- Hand-back order, the same on release and on yield: the mover's resting target first (the game never sets it, so a
  stale target would pull its own double to the partner's last position every frame), then the animation network,
  then the floor effects.
- Game events: `DSGameState_sExportedIsStoppingGameEvent` (2dd3760) takes no arguments and returns a bool. It
  checks game-state flags (global 7bf6e88, +8/+10 against a mask) or 26303b0. Live, it is true from the title menu
  through loading and the start-up notices, and false in gameplay. During a local event the mod hands the double
  back and marks its presence like the private room, so the partner hides the player instead of showing a porter
  frozen in a cutscene pose.
- Private room signal: the game wakes and uses a porter's own double for the private room. When that double has been
  yielded to the game, or is awake or shown while the mod is not driving it, the mod sets `ds::PrivateRoom` in its
  presence, and the partner's core then hides that porter (the partner's double is released). On two copies there
  were no false signals before, during or after borrowing. A live private-room entry is untested: the test save
  carries a corpse bag, and the game refuses the private room with one ("Cannot enter to the privateroom :
  CorpseBag").
- the exported SetWorldTransform also runs 235bf60, which marks the entity and its subtree
  as transform-changed. Calling it every tick froze the double mid-stride, so driving now
  only updates the mover target and lets the game move the entity.

`mod/double.cpp` borrows this entity as the partner's body. It only takes the
double when the game has it asleep and hidden. It stops calling as soon as the
double's flags or position differ from what it set (the game is using it), and it
puts it back to its saved resting transform, hidden and asleep, when there is
nothing to show. It never creates or removes anything; its only direct write is
the mover transform above. Unknowns: how to drive its locomotion animation, and whether the private room
still works normally after the double has been borrowed and released.

## Cargo

**Evidence:** Research for shared-world cargo, 2026-11-03, static.

Script exports of `DSBaggage2Manager`, resolved with the `lea r8,[name]` / `lea rax,[impl]` method:

| Export | Thunk | Implementation | Reading |
|---|---:|---:|---|
| `CreateBaggage` | 2cd1450 | 2cd6b20 | ecx = cargo type id, rdx = 60-byte world transform; fills a request (mask 0x1fffff, kind 4) and queues it with 2c2a9c0 on the manager (global at 7bf4968) + 46d9f0. Creation is asynchronous and returns nothing. |
| `CreateAndAddBaggageToPlayer` | 2cd1440 |  |  |
| `DeleteBaggage` | 2cd1460 |  |  |
| `ExtractBaggageInfo` | 2cd14d0 | (inline) |  |
| `GetAllBaggages` | 2cd15a0 | 2cd74f0 | filter arguments (ecx id/mask 0x1fe000, r8b, r9b); builds a large list on the stack |
| `GetBaggagesInRange` | 2cd15d0 | 2cd7ae0 |  |

Live and read-only, early Episode 1: there are 264 `DSBaggage2Entity` objects, and 263 of them are a hidden,
sleeping pool (flags 0x30040540). The one active entity is the cargo the porter carries. A cargo entity has the
standard entity layout: components at +98 (interaction, anti-gravity, stencil, sound...), `PhysicsMover`
at +b0, `SkinnedModel` at +b8, `AIFaction` at +178 and `ArtPartsData` at +180. The cargo data itself (type,
owner, state) is in the single `DSBaggage2Manager`'s `DSBaggage2` records:
- The manager holds 511 records inline at +20, with a stride of 0x240.
- Record fields: +18 slot, +20 a state bitfield (not a type id: the same corpse record read 0x205 and later 0x105,
  perhaps the holder in bits 8-9), +28 a `DSGameBaggageListItem*`, and +c8 the item hash.
- List items (stride 0x70): +20 is the name text resource (a string at its +20, for example "Resins ({0})"),
  +28 the description, +30 the hash and +50 small floats (weight?).
- Early Episode 1 has 35 live records: metals, resins, boots and the corpse the porter carries.
- A cargo entity points to its record at entity+330.
- Record +38 is the world position as 3 x f64; it is zero for equipped items, and distant world cargo is listed too.
- Record +30 holds two floats, probably durability current and max (900/900, 1500/0).
- Record +1c reads 0xfffffe00 for loose or equipped items and 0 for the carried cargo, so it may be the holder. UNVERIFIED.

`CreateBaggage` and `CreateAndAddBaggageToPlayer` work live (2026-11-03). Their id is the cargo **item hash**
(`DSGameBaggageListItem`+30, also record +c8; for example resins = 0x0782598d). Called on the game thread,
`CreateBaggage(hash, transform)` put a real "Resins (40)" crate on the road at the requested point: a new world
record (state 0x107) whose +38 position is the spawn point. `CreateAndAddBaggageToPlayer(hash, false)` adds a record
too. Earlier attempts with other numbers were silently ignored, and the "+4c" exit in 2c470e0 belongs to a different
branch, not to this path.

Shared cargo, first version (`mod/cargo.{h,cpp}`, core CARGO events):
- **Read:** the mod reads the record table through the manager global (image 7bf4968, vtable 3dd9338) four times a
  second, read-only.
- **Announce:** a record counts as placed by this porter when it is new within 15 m of him, or when he held it
  (within 2.5 m) and it now stays put while he is at least 3 m away. It must also have settled for 1 s. Each
  placement is announced once, as {item hash, position}.
- **Recreate:** the partner calls `CreateBaggage(hash, transform)` on its game thread. It first registers the
  expected item and point, so the record that appears for it is marked as a mirror and never announced back.
- **Live, two copies:** a crate created on one copy appeared in the other at the same coordinates, with no echo.
- **Not yet (then):** picking cargo up and ownership, a real put-down by the porter, and cargo far from the partner.
  The first two are done and were driven live on 2026-11-07 (below).

### Cargo: where an item is, and deleting one

**Evidence:** Live, 2026-11-07.

- Record byte `+21` (bits 8..15 of the `+20` word) is where the item is: **1 in the world, 2 carried by the porter**.
  The carried corpse read `0x205`; when Sam sat down to rest and put it down, the same record read `0x105` and its
  position dropped to the ground. Equipped items read `0x200`.
- Record `+84` is a persistent cargo id for game-placed cargo (`0x2003`, `0x202e`, `0x2061`...; repeated at `+f8`).
  Cargo made by `CreateBaggage` has `0x1fffff` there (no id).
- `DeleteBaggage` (2cd1460 -> 2cd6d40) queues a kind-2 request with its argument at request `+8`. The queue loop
  (2c95540, branch at 2c95b2b, taken when request `+4` is -1) masks the argument with `0x1fff`, uses it as the
  **index of the record in the manager's array** (`manager+20+index*0x240`) and goes on only when record byte `+21`
  is 1, 2 or 8. Live: `delete 7` removed the crate in record index 7 (36 -> 35 records); its `+20` value (263),
  its `+18` slot (65) and a `+84` id (8238) did nothing.

### Cargo: the porter's own pick-ups and put-downs

**Evidence:** Live, 2026-11-07, with keyboard input.

- **Carry frame.** While an item is on the porter's back, its record `+38` position is not a world position: it holds
  values near (100, 100, 20) that jitter with his walk. Put down from the cargo menu (Offload, then Confirm), the record
  reads `0x107` at once but keeps the carry-frame position for over a second; then the real place is written (here
  1692.4, 1056.5, 135.7, at his feet). The first build announced the carry-frame place to the partner. An item in his
  hand (grabbed with a mouse button) holds world coordinates. The partner's double was parked at (100, 100, 20) too
  while the game was on the title screen.
- **Kind.** Record `+20` bits 0..7: 7 on every ordinary item seen (crates, materials, copies made by `CreateBaggage`), 5
  on the president's corpse (story cargo; holder `+1c` 0 where ordinary items read `0xfffffe00`), 0 on equipped gear.
  After a reload with Sam resting, the corpse lay on the ground and was announced as a put-down; only kind 7 is shared
  now.
- **The cargo menu stages.** With the cargo menu open, items on the ground within reach read exactly like carried
  cargo (`0x207`, carry frame) although the menu lists them as "Not carried"; closing it puts them back (location 1
  at their old place, after the same carry-frame delay). The mod therefore reports a pick-up only once the porter has
  walked 0.5 m (he cannot move while the menu is open), or the item lands elsewhere or is used up; an item back at
  its place was never taken. Live: opening and closing the menu next to a crate sent nothing; carrying it (E) was
  reported once he walked.
- **Controls (PC defaults, from the game's Key Assignments, K):** E carries an item on the back; holding the right or
  left mouse button grabs it into that hand, and a left click puts it down; I opens the cargo menu (Enter on an item
  opens its commands; Confirm is a button at the bottom left that takes a mouse click; right click goes back); Tab
  opens the cuff links (map); F performs actions and opens terminals; C crouches; Q scans. Taps under about 300 ms
  are sometimes lost at 20 fps.

### Carried cargo: what a porter carries and how the game draws it

**Evidence:** Static, 2026-11-08, nothing called.

Enumerations from RTTI (enum descriptor: `-1`, kind 3, size byte, u16 value count, values at `+18`, 0x28 bytes each:
u32 value, name pointer at `+8`):
- `EDSBaggage2SlotType`: 0 Default, 1 BackPack, 2 LeftArm, 3 RightArm, 4 LeftWaist, 5 RightWaist, 6 LeftHand, 7 RightHand,
  8 LeftCarrier, 9 RightCarrier, 10 MainWeapon, 11 SubWeapon, 12 SubWeaponPouch, 13 Item, 14 Shoes, 15 SpareShoes,
  16 SuitParts, 17 Glove, 18 Mask, 19.. storage, terminal shelves and vehicle slots.
- `EDSBaggage2CarrierType`: 0 None, 1 Player, 2 Cart, 3 Truck, 4 Bike, 6 Post, 7 Terminal, 8 Mule, 12 Ground,
  13 AutoDeliveryCarrier, 14 TerminalShelf, 17 PrivateRoomStorage, 20 PlayerBackup, ...
- Also `EDSBaggage2Type`, `EDSBaggage2Size`, `EDSBaggage2Category` (7 = DynamicOffline, 5 = FriendlyMule, 0 = Private)
  and `EDSBaggage2Model`. Whether record `+20` (the "kind" 7/5/0 above) is the category is UNVERIFIED.

The porter's carried cargo, as the game reads it in `DSPlayerSystem_sExportedDoesHaveBaggage` (thunk 26e67a0 ->
26e8610, then 2c532f0 -> 2c53340 -> 2c53640):

| Object | Field | Meaning |
|---|---|---|
| `DSPlayerEntity` | +54d0 | its `DSBaggage2CarrierComponent` (cached by 271fa60 with the component lookup 22b2a60; zeroed by the constructor 26f3f40) |
| `DSBaggage2CarrierComponent` (vtable 3dd9750, type 4c39790, 0xb0 bytes) | +50 | the carrier |
| carrier | +10 / +18 | slot count (i32) / slot pointer array; 2c52010 finds a slot by type |
| carrier | +38, +88, +a0 | carrier id (the manager lists every carrier at +46d280 count / +46d288 array and finds one by +38, 2c52040), flags, lock |
| slot | +1 | slot type (`EDSBaggage2SlotType`) |
| slot | +4 | item count (i32; the holster code below tests the BackPack slot's) |
| slot | +18 / +20 | stack count / stack pointer array (a stack is a column of cargo) |
| stack | +10 / +18 | record count / pointer array to `DSBaggage2` records (bottom first is assumed, not confirmed) |
| record | +80, +90 | holder carrier type (`EDSBaggage2CarrierType`) and holder carrier |

With its second argument set, `DoesHaveBaggage` also walks every carrier in the manager (2c5e920), so the game's own
"has the porter got this item" checks count records on any carrier.

How carried cargo is drawn: the cargo entity update 2cc33b0 (a `DSBaggage2Entity`, its record at entity+330) runs when
record +21 is 2 (carried). It finds the holder entity through the record's carrier (+90, then +28, then +20, a handle
to the holder's component): for a `DSPlayerEntity` the parent is the entity at +4cb8 of its `DSPlayerInventoryComponent`;
for a `DSPlayerAKukanEntity` (the resident double, and the body the mod makes) the entity at +f0 of its
`DSPlayerAKukanInventoryComponent`; for a `DSVehicleMotorbike` the entity at +d60. It then picks a helper name (body bags:
`HLP_DeadBody`, `_2nd`, `_3rd`, `_4th`; vehicle carriers: the slot's helper from 2c54810) and, when the cargo's mover
(entity+b0, an `AttachToHelperMover` with its helper name at +b0) names another helper, re-parents the cargo (235e990)
and sets the helper (23a8bb0). Weapons choose `CarrierAttachHelperName` or `EmptyCarrierAttachHelperName`
(`DSWeaponParameter` +100/+108) by whether the owner's BackPack slot holds anything; the same code accepts the double as
owner (2922cc0, 291156a). So the game can draw cargo on a double's back by itself.

Why the partner's cargo is not made as real records held by the partner body: such a record is the game's real cargo.
It lives in the manager's save-backed array, the checks above would count it as this porter's, and no export puts a
record on any carrier but the local porter's (`AddBaggageToPlayer` 2cd1370, `MoveBaggageToPlayer` 2cd1680 and
`CreateAndAddBaggageToPlayer` 2cd1440 all target the local player). Weight and UI effects are unknown.

Purely visual route (untried): `Entity_ExportedSetParentAndAttachToHelper` (thunk 2361dc0 -> 234ceb0: entity, parent,
helper name as a C string, bool; the bool sets entity+88 bit 9) sets the parent (235e990), builds an `AttachToHelperMover`
(23aa8d0; type 4b140a0, constructor 2398c30, 0x110 bytes) with the helper name at +b0, installs it and sends a
transform message. `AttachToHelperMover_sExportedCreate` exists too. What is missing is an entity that looks like the
cargo without being a record: a `DSBaggage2Entity` expects its record at +330, and making one outside the manager is
untried (it could fault like the Sam clone). The helper names the backpack uses for ordinary cargo were not found as
literals (likely from 2c54810 or the backpack resource).

`mod/carry_visual.{h,cpp}` (config `carry_visual`, off by default) reads the chain above read-only, checks the
component's vtable, the counts, that each record is one of the manager's and names this carrier as its holder, and
sends a capped summary (item, slot, stack, level, count) as CARGO events of type 6. The partner's mod keeps the latest
summary and only logs it (`CARRY partner shows ...`); it never makes or moves a record. UNVERIFIED live: the whole
chain, the stack order, and the slot types seen for a back carry and a hand carry.

### Handing cargo over: the calls it relies on

**Evidence:** From the records above; nothing new read or called (2026-11-20).

`mod/handover.h` (`group_handover`) takes a case out of the giver's load and makes it in the taker's. What it relies on,
and how sure each piece is:

- which case the giver holds
  - Call: `carry::readCarried` (the carrier chain above: slot `+1` type 6/7 a hand, 1 the back; stack and level order)
  - Evidence: the chain read live 2026-11-09 for the partner's cases; hand slots seen only through the lab `hand`
    command
  - Confidence: medium (the stack order bottom-first is assumed)
- that it may go
  - Call: record `+20` kind 7, `+b0` mission 0, `+21` location 2
  - Evidence: live 2026-11-07 (kind, location), 2026-11-14 (mission)
  - Confidence: high
- out of the giver's load
  - Call: `DeleteBaggage` (2cd6d40) with the record's index
  - Evidence: live 2026-11-07 on a crate in the world (location 1); the queue loop (2c95540) takes location 1, 2 or 8,
    so a carried record (2) is accepted statically
  - Confidence: medium: never run on a carried record; whether the carrier's slot and stack are emptied with it is
    unknown
- into the taker's load
  - Call: `CreateAndAddBaggageToPlayer` (2cd6a60) with the item hash, `false`
  - Evidence: live 2026-11-03: a record was added
  - Confidence: low to medium: where the case lands (back, hand), the weight check and what a full load does are
    unknown; the mod waits 8 s for a new record of the item
- else at his feet
  - Call: `CreateBaggage` (2cd6b20) with the hash and a transform
  - Evidence: live since 2026-11-03 (shared cargo, test mode)
  - Confidence: high

Each is called on the game thread and checked by its signature first (`double.cpp`: `nativeCargoDelete`,
`nativeCargoGive`, `nativeCargoCreate`). An order's case is never handed over (`mod/README.md`: its order is in the
giver's save), so the order fields of a record are not written by this feature.

### Loading another player's vehicle

**Evidence:** Static only, nothing called (2026-11-21).

`mod/vehicleload.h` (`group_load`) puts a case onto the truck, bike or floating carrier of the player who owns it, in
the owner's game. Read from the pinned `ds.exe` (read-only disassembly):

- **No export takes a carrier.** `AddBaggageToPlayer` (thunk `2cd1370` -> `2cd6330`) and
  `AddBaggageToPlayerByGameActorId` (`2cd1360` -> `2cd6400`) fill a 0x90-byte request on the stack and append it with
  `0x2c2a9c0(manager + 0x46d9f0, &request)` (the queue: count `+0`, capacity `+4`, array `+8`), like `CreateBaggage`
  and `DeleteBaggage`. Only the export thunks (and `2cd8e62`, `2cdbc3c`) append to that queue; the game's own loading
  (cargo menu, terminals) adds to a carrier directly with `0x2c7dbd0` (over thirty callers), so no game path is known
  that loads a carrier through the queue.
- **The request, kind 1:** `+0` u8 kind 1; `+4` u32 an item hash (`0xffffffff`: use `+8`); `+8` u32 the record's index
  (`0x1fffff`: none; the queue masks it with `0x1fff`); `+0xc` u32 the **carrier id** (`0x1fffff`: find the holder by
  the GUID at `+0x11` instead); `+0x10` u8 the slot type (`EDSBaggage2SlotType`; the exports turn 11 SubWeapon into 12
  SubWeaponPouch); `+0x11` 16 bytes GUID; `+0x28` 3 f64 (zero) and `+0x40` 9 f32 (identity, copied from `0x4591d70`,
  checked: 1 0 0 0 1 0 0 0 1); `+0x80` u8 flags (bit 0: repack). `2cd6330` writes `+4` = hash, `+8` = `0x1fffff`, `+0xc`
  = 0; `2cd6400` writes `+4` = `0xffffffff`, `+8` = its argument, `+0xc` = 0. So **the local porter's carrier is the
  one with id 0** (inferred, not read live), and the "game actor id" is the record index.
- **The queue's kind-1 path** (`0x2c95540`, branch `2c95c7c`..`2c961bd`): the record by index (`2c95b2b`) must be in use
  (`+0x21` != 0) and in the world, on the porter or on a carrier (`+0x21` 1, 2 or 8). A hash instead finds the first
  record of that item not already on that carrier (`2c95ab6`..`2c95b1b`), so the mod always gives the index. The carrier
  is looked up in the manager's list (`+0x46d280` count, `+0x46d288` array) by `+0x38` (nothing happens when none has
  that id), its slot by type (`+0x10` count, `+0x18` array, slot `+1`; none: a null slot). Then, under the lock at
  `0x7bf49e8` (enter `0x1a03f20`, leave `0x1943a30`: both plain jumps through the import table),
  `0x2cd22c0(record, slot)` tests whether the case fits that slot (a one-record list for `0x2cd2390`: a null slot, a
  slot with `+0` 0x10..0x12 or 0x14, or the slot's `+0x75` bits refuse). **Fits:** the record is taken off its present
  holder when it has one (`+0x80` != 0: `0x2c50150(holder slot +0x28, record, holder slot +1, 1, 0)`) and added with
  `0x2c7dbd0(carrier, slot type, record, 1, 1)`. **Does not fit, flag bit 0 clear:** the slot's records are listed, the
  slot's own settings are rewritten (`0x2c50950(carrier, type, 0, zero 16 bytes, 0, 0, 0)`: slot `+0x34`, `+0x40`, the
  `+0x75` bits), records are moved to a terminal found by the request's GUID (`0x7bf4960` `+0x56a260` list, entity
  `+0x300`), and then the case is added anyway. **Flag bit 0 set:** the slot is repacked (`0x2c5e100`, `0x2c50950`) and
  the records left out go one by one to `0x2cdd460`. Either way a full vehicle's slot would be changed, so the mod runs
  the game's own fit test first (`0x2cd22c0` under the same lock, on the game thread) and asks for the load only when
  it fits, with flags 0.
- **Capacity** is that test (`0x2cd2390`: not read further); the UI has `VehicleCanPutBaggageIcon`,
  `CartCanPutBaggageIcon` and a "creatable cart baggage limit" caption.
- **Carriers.** `EDSBaggage2CarrierType`: 2 Cart, 3 Truck, 4 Bike (above). `EDSBaggage2SlotType` has no truck or cart
  value (0..18 the porter's, 19..22 storage, 24 MuleBackPack, 69 PassengerSeat, terminal shelves), so the mod reads the
  slot types each carrier has and uses the first that is not a passenger seat (logged for a live check). The carrier's
  entity: `+0x20` less 0x20 (live for carts, "Floating carriers"; assumed for trucks and bikes), its place `+0xc8`.
  Which slot types a truck's and a bike's carrier have: a truck's 0 and 69 (below); a bike's: unknown. Live 2026-11-22 (two copies, the owner
  sitting in the garage truck he drove out): no truck carrier was found by place within 15 m, so that link does not
  hold for the truck (or its carrier is not listed). The mod now reads the ridden vehicle's own carrier first: the
  vehicle entity's `DSBaggage2CarrierComponent` (components `+0x90` count, `+0x98` array, vtable `0x3dd9750`) `+0x50`,
  the carrier the porter's cargo logic near a vehicle reads (`0x2796646` -> `0x2f66d80` -> `0x2c52010`; a display
  copy's is null and faulted live 2026-11-09, `ride.cpp`), counted only when the manager lists it. Live 2026-11-22 that read
  found the truck's carrier, listed (type 3, id 131083 there), with two slots: type 0 (`Default`, the bed) and 69
  (`PassengerSeat`). Type 0 was taken for "no slot" and the case left beside the truck; the mod now uses the bed's type
  0 (no slot is `0xff`) in the fit test and the kind-1 request. The load itself: not yet run live.
- **Loaded or not** (`2c95ae4`, `2c960aa`..`2c960c5`): record `+0x80` (u8) set while held, `+0x90` the holder slot, slot
  `+0x28` its carrier, carrier `+0x38` its id. The mod counts a case loaded only when that chain names the vehicle's
  carrier.

The owner's game makes the case with `CreateBaggage` where the giver stood, beside the vehicle, says it has it, then
asks for the load with the new record's index: a load that does not fit or does nothing leaves the case on the ground
beside the vehicle, never lost and never twice. Calls checked by their bytes before use (`vehicleload.cpp`
`nativeLoad`): `0x2c2a9c0`, `0x2cd22c0`, `0x1a03f20`, `0x1943a30`. Confidence: the request layout high (two exports and
the queue agree); the kind-1 path with another carrier medium (read, never run); the fit test's stack (0x1e9d8 plus
0xf590 bytes) on the game thread, the truck's carrier link and slot types, and whether the case's entity is attached to
the vehicle once its record is held: unknown until a live run.

## Outfit

**Evidence:** Read-only (2026-11-03).

The double has no backpack or hood (the backpack is now copied onto the own body: "Gear on the partner body"). The
porter's backpack, pouches and other gear are about 30 attached child entities (plain `Entity` and groups of `DSAttachOrPhysicsEntity`), not body art parts, so outfit parity means
attaching gear entities to the double. Body art parts are switched by `ArtPartsData_sExportedEnableModelPartFromHash`
(22b4f80 -> 22b5090: entity, part name, on). The name is hashed with CRC32C (190fe50) and looked up in the 52-entry
table of the entity's `ArtPartsData` (entity+180, +100 count, +108 array). The porter and the double share that
resource. The archive lists 133 Sam art parts (`part_sam_part_hoodotter`, caps, boots, suits, ...).

Outfit route, static and untried: `ArtPartsVariation_sExportedApplyArtPartsVariation` (22bc100) takes an entity and a
variation resource. It adds a component built from that resource (234ae90, refused when entity+88 bit 31 is set),
then applies it (22bae20). Applying the porter's variation to the double would need the added component removed on
release (`EntityComponent_ExportedRemove`, 23618c0) so the private room is unchanged. It would cover the suit and
hood, but not the backpack. Live, though, the porter has no variation component: 68 components, including `ArtPartsData`,
`ArtPartsShaderVariableComponent` and `BoostMeshStreamingForArtPartsDataComponent`. His look is the art-part states
plus attached gear, so this route does not reproduce it.

## Gear on the partner body

**Evidence:** Live (2026-11-08).

The porter's gear, read live (`ds.exe` build 13300582, Episode 1 test save; Decima type names from each vtable's slot-0
type getter and the descriptor name at +40): about 60 child entities. Direct children of the porter are plain `Entity`
pieces (armour plates, power gloves, cuffs, ammo pouch, harmonica, head pieces, boot, BB cord), each moved by an
`AttachToHelperMover` (entity +b0, vtable 3d0b140) whose helper name is a C string at mover +b0 (`HLP_Hcuf`,
`HLP_Waist_l_armor`, `HLP_Head`, ...); a `DSBackpackEntity` (vtable 3dcb9e0, 0x5600 bytes) at `HLP_Backpack` with a
`CustomizedAttachToHelperMover` (3ded730); the `DSOdradekArmEntity` (3da2ee8); and `DSAttachOrPhysicsEntity` groups
(3df0420) with no helper. Gear the porter does not show is there too, hidden (entity flag bit 1 clear, usually asleep
too): in the test save only the cuff, the backpack and the Odradek are visible. The backpack's own children are its
pouches, rain cover, cylinder and item pieces and the carried cargo (`DSBaggage2Entity`, the corpse at
`HLP_DeadBody_3rd`). `DSBackpackEntityResource` names its parts: `DreamCatcherEntity` +100, `ChiralCylinderEntity`
+108, `BBPodBagEntity` +110, `RainCoverEntity` +118, `GPCaseEntity` +120, `PouchSetEntity` +128, `BackpackBeltEntity`
+130, `ArtPartsVariations` +138. A backpack made from that resource builds them itself (0x2bdf942 stores the rain
cover it creates at backpack +3a0), so a copy comes with its pouches in their default state.

The resident double has only a harmonica, an Odradek and three private-room floor effects. While the porter's cargo
menu is open the game does not make a second backpack: it re-parents the porter's own gear, backpack and cargo to
the double (moved to the preview place, 100, 100, 20) and back afterwards. A partner seen at the same time as the
porter cannot use that.

Copying a piece: `EntityResource_ExportedCreateEntity` (23806a0) with the piece's resource (`Entity_ExportedGetResource`,
2362ba0), then `Entity_ExportedSetParentAndAttachToHelper` (234ceb0: entity, parent, helper C string, bool; the bool
sets entity +88 bit 9; it re-parents with 235e990, then installs a new `AttachToHelperMover` and sends a transform
message). `EntityResource_ExportedCreateEntityWithParent` (2380630) takes the same arguments plus the parent (ninth);
its creator (23745a0) sets the parent and bit 9 before the entity joins the world. Live, a plain `Entity` (the cuff)
copied either way works.

A copied backpack hung the game a frame after it was made, with or without a parent, attached or not. The main thread
waited for a job counter; the crash recorder (`COOP_CRASH_RECORD=2`) showed the job had faulted reading address 0x18 at
2c52010, called from the backpack's update at 2be3a84. The backpack's `DSBaggage2CarrierComponent` (vtable 3dd9750)
keeps its carrier at component +50; the cargo manager fills it only for the porter's backpack, so a copy's is null.
2c52010(carrier, slot type) returns the carrier's slot of that type (count +10, array +18, type at slot +1) or null,
and the update writes slot +70 without a null check. A sleeping copy (`Entity_ExportedSetSleeping`) never runs that
update and did not hang, but it stays where it was made instead of following the body. Given an empty carrier the mod
owns (one slot for each of 32 slot types, no stacks or items), the next fault was a write to 0x24 inside
`EnterCriticalSection` from 2c5ce00: the carrier's +a0 and each slot's +78 are Windows `CRITICAL_SECTION`s. With both
initialised, a copied backpack follows the body while it walks and runs, and a two-minute soak, parking, hiding and
removal ran without a fault (`mod/gear.h`).

### A weapon on another player's body

**Evidence:** Static (2026-11-24, the pinned executable read instruction by instruction; nothing called). Fake-world
tests only (`gear_test.cpp`, `test_others_broadcast.py`, property `standins`); not run in a game.

For the lab's dressed stand-ins (`coop-swarm --weapon`, config `others_weapon`, `mod/gear.h` `planFor`).

Binary-proven:

- A weapon slot's entity is a `DSWeaponEntity` (descriptor `0x4bdf5e0`, 0xab0 bytes, vtable `0x3d9c860`; only its
  destructor, type getters and thunks differ from `Entity`'s). The weapon system makes it in `0x291af40(slot, mode)`
  from the parameter's `EntityResource` (`+0x80`) with the resource's `vt[+0x88]`, keeps it as a weak pointer at
  `slot+0x308`, and gives it its slot at entity `+0x338` (`0x2938910`).
- `0x29396b0(slot, owner)` re-parents the slot's entity to `owner` with `0x235e990` (the re-parent the gear copies use)
  when its parent (`entity+0x70`) is another; `0x2911300(slot, helper, owner, offset)` then checks that the entity's
  mover (`+0xb0`) is an `AttachToHelperMover` (type `0x4b140a0`), sets its helper (`0x23a8bb0`), stores the offset at
  mover `+0x60..+0x90` and sends the entity a transform message. So a shown weapon is a direct child of its owner on a
  named helper, as the gear is.
- The holster (`0x2911540(slot, owner)`): the helper is `DSWeaponParameter` `CarrierAttachHelperName` (`+0x100`) when
  the owner's BackPack slot holds an item, otherwise `EmptyCarrierAttachHelperName` (`+0x108`), with an identity
  offset; the owner may be a `DSPlayerEntity` (`0x4bc6e00`) or a `DSPlayerAKukanEntity` (`0x4bca020`), the class of the
  resident double and of the bodies the mod makes. Another path (`0x28fc0fb`) uses `InCaseAttachHelperName`
  (`+0xf8`) or, when that is empty, `HLP_Weapon`.
- `HLP_R_Hand` and `HLP_L_Hand` are looked up by name hash on the porter's model in the player code
  (`0x2776943`, `0x277691f`, with `0x298cc10`, for the hands' positions).

Inferred, each for a live look:

- That the body the mod makes (from the double's resource) has the porter's `HLP_R_Hand` helper (the same skeleton).
- How the game puts an aimed weapon in the hand: no call of `0x2911300` with a hand helper was found; the string
  `AttachGunBoneToHandBone` suggests the animation moves a gun bone instead. The bodies have no aiming animation, so a
  copy hung at `HLP_R_Hand` follows the hand in the idle and walking poses with the helper's own axes; whether it looks
  held or odd is unknown. `holster` (the helper the porter's own weapon hangs on) is the game's own placement.
- That a `DSWeaponEntity` made with `EntityResource_ExportedCreateEntity` and no slot (entity `+0x338` null) is safe:
  about 20 functions of the weapon code read `+0x338` of some object without a test, and which of them run for an
  entity that no slot holds was not traced. The copy's components come from its resource (`+0x90`) and are not known.

What the mod does (lab only): with `others_weapon`, a set that names `@weapon` (FNV-1a hash, an ordinal) gets a copy
of one of this porter's `DSWeaponEntity` children (shown or not; the ordinal modulo how many he has), made from that
entity's resource and attached to the body at the configured helper (`hand` = `HLP_R_Hand`) or, with `holster`, at
the helper of this porter's own weapon. It is one of the body's gear copies: hidden with the body, removed one tick
before the body, forgotten at a new world. Refused in a release build. A real porter's set never names a weapon.

## The partner's own body: the engine's spawn path, read from RTTI

**Evidence:** Static, 2026-11-03, nothing called.

The double is the game's own private-room Sam, so the game takes it back for the private room and cutscenes. Co-op mods
elsewhere (Skyrim Together's proxy actors, the Horizon Zero Dawn Remastered entity spawner) give each remote player a
character of its own, created through the engine. Decima keeps a type descriptor for every class in `.data`, and that
descriptor names the constructor and the fields. Compound descriptor: `+0` id (`-1`), `+4` kind (4 = compound),
`+6` base count, `+7` field count, `+14` size, `+18` alignment, `+20` constructor, `+28` destructor, `+40` name,
`+60` bases (16 bytes each: type, offset), `+68` fields (0x38 bytes each: `+0` type (null = category heading),
`+8` u16 offset, `+a` u16 flags, `+10` name, `+18` getter, `+20` setter). Found by the name string's address appearing
at descriptor+0x40 after an `ffffffff 04` head.

| Type | Descriptor | Size | Constructor / destructor | Fields used |
|---|---:|---:|---|---|
| `Spawnpoint` : `SpawnpointBase` : `ParentWorldNode` : `WorldNode` | `0x4b1dbc0` | 0x1b0 | `0x23cd210` / `0x23cd230` | `ObjectUUID` +8 (GGUUID), `Orientation` (WorldTransform, accessor: getter `0x1dfe580`, setter `0x1dfe5c0`), `SpawnSetup` +88, `EntityResource` +90, `FactsArePersistent` +b0, `AutoSpawn` +b1 |
| `Entity` | `0x4afcdb0` | 0x330 | `0x2330720` / `0x2330780` | `Resource` +58 (the entity's EntityResource), `Model` +b8 |
| `DSPlayerAKukanEntity` : `Entity` | `0x4bca020` | 0x7a0 | `0x26eeb20` / `0x26eeb40` | none of its own |
| `EntityResource` | `0x4b02810` |  |  |  |
| `SpawnSetup` | `0x4ed4830` |  |  |  |

The spawner's recipe, read-only reference (Nukem9/hzdr-gameplay-tweaks, `EntitySpawnerWindow.cpp`): build a
`Spawnpoint` through its RTTI constructor, set `ObjectUUID` (fresh), `Orientation`, `SpawnSetup`, `FactsLifetime` 0
and `AutoSpawn` false, call the spawnpoint's Spawn on a job, then GetEntity. In ds.exe these are
`Spawnpoint_ExportedSpawn` (`0x23da6c0`), `Spawnpoint_ExportedGetEntity` and `Spawnpoint_ExportedDespawn`.

Plan for the partner: the double's own resource (`double+58`) is a Sam body that is already loaded and made to be
puppeted (no player controller). A spawnpoint with `EntityResource` set to it (or `EntityResource_ExportedCreateEntity`
`0x23806a0` directly) should give a second Sam that belongs to the mod alone. It would be driven exactly like the double
(mover target, the porter's animation network) and despawned on disconnect. It has not been called yet. Open: whether
the spawnpoint must be registered in a world-node tree, the memory owner for a refcounted `RTTIRefObject` built
outside the engine allocator, and whether the spawned Sam has a FixedPositionMover like the double.

### The engine's common entity creator

**Evidence:** Static, 2026-11-03, nothing called.

`Spawnpoint_ExportedSpawn` (`0x23da6c0`) only proceeds when spawnpoint `+188` and `+189` are 0 and `+138` is non-zero
(probably "active in a loaded world", set by the world-node tree), then calls vtable slot 28 (`0x23d8580` ->
`0x23d8b10(spawnpoint, false)`). A spawnpoint built by the mod outside a world tree would therefore be refused
silently. The spawn path ends in `0x2380920`, which 33 game sites call (Spawnpoint, EntityResource exports, gimmicks):

`0x2380920(Ref* out /*rcx, zeroed first*/, const WorldTransform* at /*rdx, 0x3c bytes: 3 f64 position + 9 f32
rotation*/, Resource* resource /*r8*/, void* unknown /*r9*/, const GGUUID* id /*stack +0x20*/)`

It allocates a 0x1f0-byte object, initialised by `0x236cfc0` (vtable `0x3d07fa8`, refcount at `+18`, the transform
copied to `+50`, the id to `+38`), and stores it in `*out` with a reference taken. It also asks the global at
`0x7ae90e0` (vtable slot 3, mode byte 5) for the resource. **Reading:** the result is an asynchronous creation
request, not the entity. The entity appears once the resource is ready, which for an already loaded resource (the
double's own, `double+58`) should be within a frame or two. Caller at `0x2373d6b`: transform = object+20, resource =
object+60, unknown = object+80, id derived from object+8. First live step (one copy, owner away): call it once on the
game thread with the double's resource, a transform 3 m beside the porter and a fresh id; log the request's fields
for a few frames; look for a new DSPlayerAKukanEntity in the world. Remove it with `Entity_ExportedRemove`.

### The common entity creator with the double's resource

**Evidence:** Live, 2026-11-07.

One call of `0x2380920` on the game thread with the double's own resource (`double+58`), a transform 3 m beside the
porter and a fresh id never returned to the mod: no log line after the call. The game kept running, but the mod's
runtime lock was still held, so the mod stopped ticking (commands not read, the partner disconnected). A thread
snapshot found no thread inside the creator, and the mod's loop thread was waiting on that lock. Reading: the call
faulted and the game's own structured exception handling resumed the main loop above the mod's frames. As with the
local Sam's resource (2026-11-02), calling the creator directly does not give a second Sam. The remaining engine
route is a registered `Spawnpoint`; until then the partner stays on the resident double.

## Structures

**Evidence:** Static and live (2026-11-07).

`DSConstructionPointManager_sExportedCreateConstruction` (thunk 2cd1870 -> 2cd6c00) takes `(u8 type, const
WorldTransform*, bool)`. It returns at once when the manager global (image+7bf4960) is null, otherwise it fills a
0x6c8-byte request (type at +0, the transform at +8, the bool at +640, +665 = 1) and queues it on the manager
(+56a278, under the lock at +56a5b8). The type is `EDSConstructionPointType` (enum descriptor in RTTI, 0x31 values),
in Stage / Player / Net triples: 2-4 safe house, 5-7 post, 8-10 watchtower, 14-16 charger, 17-19 rain shelter,
21-23 zipline, 24-26 ladder, 27-29 climbing rope, 30-32 bridge 30 m, 33-35 bridge 45 m; 0 delivery base,
1 preppers' shelter, 20 MULE post, 36 road rebuilder. "Net" is the variant the game uses for structures that came
from other players.

The manager keeps one 0x710-byte record per structure, in a table that ends at manager+0x5699c8 and grows
downwards (a new record took the slot below the lowest one):

| Offset | Field |
|---|---|
| +0, +10 | a pointer to the record class in the image, and the same pointer + 0x10 (+8 is zero) |
| +18 | id (u32): below 10000 the game's own, 10001.. built by this porter, 100001.. Net |
| +1c, +1d | type, category |
| +1e | state: 2 built, 1 the game's existing structure, 0 refused or pending |
| +28 | world position (3 x f64); the game snaps the height of what it builds |
| +40 | rotation (9 x f32, rows: right, forward, up) |

Live, early Episode 1 (Capital Knot City, before the chiral network): `CreateConstruction(26)` (Net ladder) and
`(25)` (Player ladder) built a ladder lying across the road at once (state 2; ids 100001 and 10002). Post, rain
shelter, watchtower, bridge and zipline requests stayed in state 0 with nothing visible during that run, and were
standing, in state 2, after the next load (the game saved them pending). 155 records were in the table, mostly the game's delivery bases and shelters.

Removal: `DSConstructionPointManager_sExportedRemoveConstructionsInArea` (thunk 2cd1bf0 -> 2cd9760) takes `(const
float4* box min, const float4* box max, const WorldTransform* box placement, bool, bool, bool)`. It collects the
structures in the box (2ce0260 on manager+56a258) and marks for removal (`+aa |= 0x40`, `+ab |= 1`) those whose owner
byte `+b2` is selected: the first bool selects owner 1, the second owner 0, the third owner 2. Live: the third bool
removed a Net ladder and the first removed a ladder built by this porter, so **owner 1 = built by this porter,
2 = Net, 0 = the game's own**. A ladder saved from an earlier session came back after loading (its record
reached state 2 only after the mod's first look), so a receiver checks for an existing built copy before building.

### What completes a structure

**Evidence:** Live with a write watch on the state byte, and static (2026-11-12).

The record is the construction point object from its `+0x18` on (object = record - 0x18; the flag bytes at object
`+0xa8..+0xb1` are record `+0x90..`). States (record `+0x1e`): 0 a request the game has not built, 1 built and out of
the player's range, 4 being made, 2 built and in range. A structure the player walks away from goes 2 -> 1 and comes
back to 2; for a moment on the way back its record is not in the table at all. The game's own build (the
construction device's menu) takes a record 0 -> 1 -> 4 -> 2 within a frame or two: created by the queue processor
(`0x2c85ce0`, which the save loader `0x2c9b780` also calls right after its own pushes), then `0x2c87f20` walks the
pending list (manager `+0x56a0d0`, count `+0x56a0c8`) and, for each object that passes `0x2c35fb0`, calls
`0x2c6acf0` (state 1); `0x2c7fd90` sets 4 and `0x2c9d76a` sets 2.

`0x2c35fb0` refuses an object whose flag `+0xab & 0x40` is set. That bit is copied from request `+0x645` when the
record is made (`0x2c32d70`; categories 10 and 11, ladder and rope, skip it), and the game clears it (`0x2cb4ee0`)
when the build effect object at `+0x360` has come within reach of the structure (`0x2cb9cd6`). The menu makes that
effect; `CreateConstruction` sets `+0x645` and makes none, which is why its posts, towers, shelters, ziplines and
bridges stayed in state 0 until a load. **A request with `+0x645` clear is built at once**: live, Player post and Net
post, watchtower, generator, rain shelter, zipline and 30 m bridge all reached state 2 within seconds and were drawn;
a Net safe house got no record. The other request bytes are defaults of the request constructor (`0x277fde0`); the
game's own build request differs from the export's only in `+0x623`, `+0x50` (1), a float at `+0x80` and a second
copy of the placement at `+0x680`, none of which matters for this (each tried).

Record `+0x388` is the build time, microseconds since year 1 UTC (request `+0x608`); the save keeps it, so the
structures of a 2022 save carry 2022 times. After a load the game's own records (147 in the Episode 3 test save)
are in the table about 2.5 s before the save's (73, already in state 1 or 2).

The tool wheel reads the pointer (`GetCursorPos` through the window's method at `0x1a17f70`), not raw mouse motion;
releasing the wheel key equips the highlighted item.

## Enemies: the game actor manager

**Evidence:** Static, the reads and the defeat call confirmed live (2026-11-12).

Enemies are game actors, like vehicles. Manager `M = *(image+0x7bbb8c0)`: `M+0x440` (i32) units, `M+0x448` the array
of unit pointers. A unit: `+0x30` first index, `+0x40` count, `+0x48` array of actor pointers; its vtable tells the
kind: MULE 0x3db71b8, MULE camp 0x3dbe8d0, Gazer 0x3da58a8, Catcher 0x3daf530, Catcher jellyfish 0x3da81d8. An actor:
`+0x18` its locator (the locator's `+0x8` is a 16-byte UUID), `+0x20` live byte, `+0x24` LOD (2 = has an entity),
`+0x28` world transform (3 doubles, 9 floats), `+0x68` weak entity pointer. Actor id = (unit index << 13) | index.
`0x22fa980(M, id)` gives the actor, `0x22faa50(M, &id, &uuid)` the id of a locator UUID.

MULE actor: life state `+0xea0` (copy `+0x11c`): 1 and 2 standing, 4 down and present, 3 dead body, 5 removed; flags
`+0xea4` (copy `+0x120`): when down, bit 19 knocked, 20 fainted (timer `+0x338` from the config), 21 asleep (timer
`+0x33c`). The game's defeat function `0x2aa8000(actor, kind)`: kind 0 knocked, 1 fainted, 2 asleep, 3 dead; with an
entity it goes through the damage component (`+0xe90`, `0x2af6930(component, kind+1, 0)`), without one it sets the
state and the flag bit. Setter of the life state: `0x2acedb0(actor, state)`. MULE camp actor: phase `+0x214` (0
normal, 1 return, 2 pre-caution, 3 caution, 4 evasion, 5 alert), members `+0x4c0` (count) / `+0x4c8`. MULE manager
`*(image+0x7bf09d8)`: camp actor ids at `+0xd8` (count) / `+0xe0`. Script functions by camp locator UUID:
`ForceSetCPPhase` 0x2b649a0 (uuid*, phase), `DisableCPAndAllsMembers` 0x2b64880 (uuid*, bool), `IsExtinctionCP`
0x2b64f50. `ForceSetCPPhase(uuid, 5)` live, with the porter far from every camp: eight of nine camps went from phase
0 to 3 (caution), not 5; the ninth stayed 0. The other two are not called yet.

Live, Episode 3 save, two copies: 9 camps and 150 MULEs in units 0 to 4, the same ids and locator UUIDs in both, all
with a locator; 16 to 18 MULEs within range had an entity; all standing in state 1; the camp next to the porters went
to phase 5 in both copies by itself. `0x2aa8000(actor, 1)` on a MULE with an entity: state 4, flag bit 20, and it lay
on the ground; called in the partner's game for the same UUID it did the same there. No Gazer or Catcher actor was
live at that place (units of 256 and 1, none live): BTs are not mapped beyond the unit kinds.

### Moving a MULE, and whom its AI notices

**Evidence:** Static only, nothing called (2026-11-15).

Read from the pinned image for `share_enemy_positions` (`enemy_poses.h`). Nothing here has run in a game yet.

- **The cart's "teleport message" is not a general one.** The message with vtable `0x3dd96b8` that `carts.cpp` sends
  with `0x235c990` is `MsgDSBaggage2SetWorldTransform` (its type getter `0x2c5d5e0` returns descriptor `0x4c61290`):
  a cargo-system message, handled by carriers. It is not for a MULE.
- **Every game actor has a teleport virtual.** `GameActor` vtable `0x3cfb9c0`: `+0x10` set transform
  (actor, `const WorldTransform*`), `+0x18` get transform, `+0x40` teleport (actor, `const WorldTransform*`, bool).
  The base teleport `0x22f8d90` calls `+0x10`, and at LOD 2 with an entity (`+0x68`) calls the entity teleport
  `0x235a010(entity, actor transform, 0, 0)` (the call at `0x22f8dd5`), the function behind the porter's own
  teleport ("Moving the porter": transform under the entity lock, `MsgEntityTeleported` to physics and to the
  entity's message handlers). The bool is not read by the base.
- **The game's own script call.** `DsNpcGeneralCommand_sExportedTeleportNpc` (`0x2bf7930`) looks up its NPC record,
  takes the actor from the manager (`0x22fa980(*(image+0x7bbb8c0), id)`) and jumps to `actor->vtable[+0x40](actor,
  transform, 1)`. So slot `+0x40` is what the game uses to put an actor somewhere.
- **The MULE's override.** `DSMuleGameActor` vtable `0x3db7078` (type getter `0x2aad0c0`; the unit's vtable
  `0x3db71b8` follows it): `+0x10` = `0x2acfeb0` writes the transform to `+0x28`/`+0x40` and a copy to
  `+0xeb0`/`+0xec8`; `+0x40` = **`0x2ad20a0`**: set transform, then `+0x128` (`0x2dc75b0`) finds a place on the
  navigation mesh near the new position (`0x2dd5400`, with the actor's search extents at `+0x240`; when the mesh has
  none, the position as given), 0.1 m is added to its height, the base teleport `0x22f8d90` is called with that
  (the call at `0x2ad216c`), and the result is remembered at `+0xd0` (position) and `+0xe8` (rotation). It needs no
  entity: at a low LOD only the actor's transform moves. A second function of the same shape follows at `0x2ad21e0`
  (one more argument; not used here), and the camp's actor has its own at `0x2b6cb00`.
- **The MULE code teleports its entity itself** in nine places (`0x235a010` called from `0x2ab522e`, `0x2ab7628`,
  `0x2ab7708`, `0x2ab7c84`, `0x2ab84b0`, `0x2abd040`, `0x2ac3675`, `0x2ace114`, `0x2ace30a`), e.g. `0x2ab5160` puts
  the entity at a stored transform (`+0x3b8`) with placement on. An entity teleport of a MULE is ordinary for the game.
- **No gentle push was found.** The movers' script functions are for other movers (`GliderMover` add displacement
  `0x360c5f0`, route, path and simple-path movers, impulses for physics movers `0x23b7700`..`0x23b7730`). Which mover
  a MULE's entity has (`DSGroundMovementComponent`, vtable `0x3defee8`, is one of its components) and whether a
  displacement can be added to it is unknown. So a small correction is a teleport over a short distance, and how the
  entity's animation takes a teleport of half a metre is unknown (the resident double restarted its animation when
  it was set every tick: `double.cpp`).
- **Reading.** The actor's transform at `+0x28` (3 doubles, 9 floats in rows) is what `enemies.cpp` already copies;
  heading = `atan2(m[3], m[0])`. Whether it follows the entity every frame at LOD 2 is taken from the live
  observation that the two games' MULEs stood up to 17 m apart; how the AI reacts to being moved (path replanned or
  walked back) is unknown.

Whom a MULE notices (research for "the partner's body as a target"; nothing implemented):

- An entity's faction is the pointer at `+0x178` (`Entity_ExportedGetFaction` `0x2362980`); `Entity_ExportedSetFaction`
  (`0x2361d00` -> `0x235dc00(entity, faction)`) changes it under the entity lock and tells the entity; the default
  one comes back with `0x2361c90`. `AIFaction_ExportedIsHostileTowards` is `0x2562f10`. An entity's `+0x170` is the
  object the AI names it by (`0x2a919c0(entity)` returns it under the lock).
- `ControlledEntity_ExportedGetAIIndividual` (`0x34fd540` -> `0x34f0040`) gives a MULE entity's AI;
  `AIIndividual_ExportedRaiseAlertLevel` (`0x2562e30`): level at `+0x2d70`, wanted level `+0x2d74`.
- `AIIndividualComponent_ExportedAlertForEntity` (`0x34ef1e0` -> `0x34d59d0(component, entity)`; "with perfect
  threat info" `0x34ef1d0` -> `0x34d5a80`): unless the component's owner is dead, it makes an
  `AIAlertForEntityMessage` (descriptor `0x4b8abe0`, built by `0x250b2e0(message, 0, entity+0x170 object, perfect,
  float)`) and hands it to the AI (`0x25487d0(component+0x50, message)`). This is the game's own "this AI now knows
  of that entity". Stimuli: `AIManager_sExportedCreateVisualStimulus` `0x2562ec0`, `...CreateAuralStimulus`
  `0x2562eb0`.
- Unknown, and to be read live before anything is called: the faction and the `+0x170` object of the partner's body
  (a `DSPlayerAKukanEntity`, not a player) and of the porter; whether a MULE's perception lists entities by faction
  or only the player (the `AIManagerGame` exports all say "Player"); what a MULE that is alerted for a body with no
  player behind it does (its attacks, the cargo theft and the camp's phase logic all read the player). The first
  experiment would be read-only: the two factions and `IsHostileTowards` both ways.

### What gives a MULE its goal, and how the goal could follow the host

**Evidence:** Static; the chain and the forced destination confirmed live the same day, at the end (2026-11-15).

Asked after the first live run of `share_enemy_positions`: the guest's game sends its MULE somewhere else, so it walks
off after each teleport and is put back about every 2 s. Everything below is read from the pinned image; no address
here has been read or written in a running game, and nothing was implemented.

**Read from the code**

- **A MULE is planned, not steered.** Its entity's AI (`ControlledEntity_ExportedGetAIIndividual`: `0x34f0040(entity)`
  = the `AIIndividualComponent` (descriptor `0x4e096b0`) found with `0x22b2a60(entity+0x90, descriptor)`, then
  component `+0x50`; the entity of an actor is `*(actor+0x68) - 0x20`) runs an HTN plan. The plan's steps are
  primitive tasks named by symbols the image registers at `0x2eb7bd0`..: `!ds_walk` (symbol kept at image
  `+0x7bfb6a8`), `!ds_walk_precise` (`+0x7bfb6b0`), `!ds_patrol_walk`, `!ds_smooth_move`, `!ds_wait`,
  `!ds_force_destination` (`+0x7bfba60`), `!teleport` (about 330 such names in all). The compiled domains are in the image
  (name tables from about `0x3fff000` to `0x40a0000`); the one with the MULE names lists the behaviours
  `behavior_notice`, `behavior_alert`, `follow_orders`, `behavior_evasion`, `behavior_giveup`, `behavior_return`,
  `behavior_reinforce`, `behavior_caution`, `behavior_sneak`, and the patrol (`ds_patrol_*`) and idling
  (`DsMuleGenerateOutdoorIdlingPoint2`) parts.
- **The walk step.** `DSAIHTNPrimitiveTaskWalkSegment` (vtable `0x3e1b028`): `+0x28` = `0x2f107a0` lists its symbols
  (the walks), `+0x30` = `0x2f0a6c0` starts it, `+0x48` = `0x2f0f290` runs every tick. The task keeps its destination
  at task `+0x70` (3 doubles), a mode at `+0xb4`, the AI at `+0x10`.
- **Where the current move target is.** The AI keeps its body goals in a table at AI `+0x3670` (`0x25bd930(AI+0x3670,
  descriptor)`: an open-addressed table at `+0xb0` of that, i.e. AI `+0x3720`: entries pointer at `+0`, capacity at
  `+0xc`; an entry is 0x20 bytes: hash (`crc32` of the key, top bit set; 0 = empty), key at `+8`, value at `+0x10`).
  The walk's goal is the value for `AIBodyGoalDSWalk` (descriptor `0x4c91610`; its neighbours: `AISkillDSTeleport`
  `0x4c91550`, `AIBodyGoalDSVehicleMove` `0x4c916e0`, `AIBodyGoalDSWait` `0x4c91870`, `AISkillDSWalkBase` `0x4c91a00`,
  `AIBodyGoalDSAction` `0x4c91b80`, `AIBodyGoalDSCover` `0x4c91d00`, `AIBodyGoalDSPatrolAction` `0x4c91dc0`). In the
  goal: destination at `+0x9e0` and again at `+0x850` (3 doubles each), speed at `+0xa8` and `+0x868`, a second
  position at `+0x88` valid with bit 0 of `+0xbc`. The walk skill (its goal pointer at skill `+0x60`) reads `+0x9e0`
  (`0x2ef2faf`, `0x2ef43d0`, `0x2ef473c`).
- **Who writes it.** Only the walk task: at start (`0x2f0bb34`..`0x2f0bb52`, and the same in a second start at
  `0x2f0a3c2`) and every tick (`0x2f0f806`..`0x2f0f894`): when task `+0x70` differs from goal `+0x9e0` it copies the
  task's destination into `+0x9e0` and `+0x850`, and when it moved more than 0.1 m (squared against the float 0.01 at
  `0x3d16594`) it calls `0x2f141e0(task)`, which claims the new destination with the AI manager
  (`0x2505a00(*(*(image+0x7be0d38)+0x28), entity, &destination)`). So a destination written into the goal from
  outside lasts one tick: the task writes its own back.
- **The game's own redirect: the forced destination.** The AI's `+0x3690` points to an object D with a block of
  per-tick requests at D `+0x2a0`: request = D `+0x2a0 + 0x280 + i*0x240`, `i` = the i32 at D `+0x2a0+0x4a80`, or 2
  when the byte at D `+0x2a0+0x4a84` is set (`0x2f0faf0`). The plan's instant steps
  (`DSAIHTNPrimitiveTaskController`, vtable `0x3e1b348`, `+0x30` = `0x2f064b0`) write into it; `!ds_force_destination
  (position)` (`0x2f071ab`) stores the position at request `+0x78` (3 doubles) and sets bit `0x40` of request
  `+0x238`. The walk task's tick reads exactly that (`0x2f0f7d6`: `test byte [request+0x238], 0x40`; when set, task
  `+0x70` = request `+0x78`), and the lines above then retarget the goal. This is the only thing found that changes
  where a walking MULE goes without replacing its plan.
- **What "AI suspend" is.** When a MULE's life state leaves standing, its setter (`0x2acedb0`) sends the entity
  `MsgDSAISuspend` (vtable `0x3d06008`, descriptor `0x4b0b2e0`), and `MsgDSAIActive` (`0x3d06038`, `0x4b0b3a0`) when it
  stands again; both are 16 bytes (vtable, a zero byte) sent with `0x235c990(entity, &message, 0)`. The
  `DSAIIndividualComponent` handlers (`0x2bde740` suspend, `0x2bde720` active) take the object at component `+0x80`:
  suspend removes the entity's claim from the AI manager (`0x2548980` -> `0x26011b0`) and sets the byte at `+0x39d0`;
  active clears it. The three readers of that byte (`0x255470c`, `0x2560096`, `0x2587797`) only skip claiming a
  place. `AINavMeshComponent` handles the pair too (`0x242e540`, `0x242e4a0`). It is bookkeeping for a body on the
  ground, not a switch that stops the plan.
- **The real sleep.** `MsgSleepAIIndividual` (descriptor `0x4b0af20`; handler `0x2be3270`): byte at message `+0x10`
  set -> `0x2551cb0(AI)` (it changes the state byte at AI `+0x48`), clear -> `0x2560d90(AI)`. `Entity_ExportedSetSleeping`
  (`0x2361e20`) sleeps the whole entity.
- **Orders.** The script interface for AI orders is real code, not stubs: `AIDirectableAgent_ExportedHTNFactBegin`
  `0x2562c90` (-> `0x253bb10`), `...HTNFactAddWorldPosition` `0x2562c70` (-> `0x2526e20`), `...HTNFactSubmitAsOrder`
  `0x2562d10`, `...CancelOrders` `0x2562b60` (-> `0x251f930`). The generic order vocabulary (`order`, `has_order`,
  `sequence_fact_move_to`, `!clear_order`, `!send_order_completed_message`) is in another domain's table (around
  `0x409d000`); the MULE table has `follow_orders` and the `..._by_cliff_order` names.
- **Not for a MULE:** `MsgDSMoveTo` (descriptor `0x4c62f90`) is handled by `DSHunterComponent` only (handler table at
  `0x4c0b770`). `MsgDSControlNpc` (`0x4c64b50`) has no handler table entry. `DSMuleManager::sSetDbgMuleMoveSpeedScale`
  is an empty function in this build. `DSMuleManager::sSetSequenceOnlyMule` (`0x2b2fa40`) sets bit 12 of actor
  `+0x124` and `+0xea8` and calls the actor's virtuals `+0x48` and `+0x50` with 1; no function that undoes it was
  found.

**Guesses and unknowns**

- That the AI the tasks hold (task `+0x10`), the component's `+0x50` and its `+0x80` are one object: all three are
  used with the same offsets (`+0x48` state, `+0x3690`, `+0x39d0`), but no single function shows it.
- What D is (its class), when the request block's index changes, and when the `0x40` bit is cleared (every tick, or
  when the plan's next step starts). If it is not cleared by the game, a write from outside has to clear it itself.
- Whether the AI runs on worker threads while the mod's game-thread tick runs (the MULE manager has a "parallel"
  accessor): a write of three doubles and a bit could land in the middle of the task's tick.
- Whether a redirected walk replans its path at once or finishes the old path first, and what the plan does when it
  arrives (very likely its next step sends it off again, so the redirect has to be repeated while the error lasts).
- What a guest's MULE is doing when it "walks off": a patrol out of step with the host's, a random idling point, or a
  chase of the guest's porter. A MULE that stands in a wait step has no walk task: a forced destination does nothing.
- Which order facts `follow_orders` accepts, and how a MULE's `AIDirectableAgent` is reached (`MsgGetDirectableAgent`).

**The ways to make the guest's MULE follow, ranked by what the code supports**

1. *Forced destination, the host's pose, written every tick into the MULE's request block* (a "go there", the
   game's own mechanism for redirecting a walk). Best supported: writer and reader are both read, it keeps the walk
   animation, and it needs no call into the game, only a checked write. Risks: the unknowns above (bit lifetime,
   threads), a destination off the navigation mesh, and it only works while the MULE walks. The teleport stays for
   large errors and for a MULE with no body.
2. *Small corrections more often* (`enemy_position_pull`, already in the mod, not run live). No new research needed,
   but each step is the actor teleport (placed on the mesh, lifted 0.1 m), at most 1 m/s against a MULE walking the
   other way at more than that: it can hide a drift, not a different goal.
3. *The guest's AI asleep and the pose driven from the host* (`MsgSleepAIIndividual` or the entity's sleep). The
   switches exist; nothing then animates the MULE (it would slide), its attacks on the guest stop, and waking it in
   a fight is a new problem. It needs the host's animation as well as its pose, as the partner's body does.
4. *An order through the script interface.* The functions are there; the facts the MULE's domain accepts are not
   known, so there is nothing to submit yet.
5. *Writing the body goal's destination.* Refuted by the code: the walk task writes it back every tick.

**The two test commands (2026-11-15, built game-free, not run in a game yet).** `mule_goal.h` reads the chain above
with guarded reads only and `puppet.cargo` has `mulegoal <n>` (steps 1 and 2 below) and `mulegoto <cm>` (step 3; the
log formats are in `mod/README.md`, "MULEs in the same place"). What they add to the reading:

- The game's lookup `0x25bd930` is not called. It is a pure read (`0x19076a0` hashes the key and probes), but the
  table is walked instead: capacity at `+0xc` (refused over 4096), every entry of 0x20 bytes, the first with a hash
  and the key `image+0x4c91610`.
- Vtables used as checks: `DSAIIndividualComponent` `0x3dca218` (stored by the code at `0x2bc92bb`; type
  getter `0x2bca500`), its base `AIIndividualComponent` `0x3dc9c10` (`0x34c5898`; `0x2bca1b0`), `DSAIIndividual`
  `0x3e11880` (`0x2e50230`; getter `0x2e68870`). That a MULE's component and AI are exactly these classes and not
  subclasses is a guess: the read-only command shows the vtables it finds (`componentvt`, `aivt`, `dvt`), the write
  refuses any other.
- The request block holds 32 requests (`0x4a80 - 0x280` = 32 x `0x240`), so an index of 0 to 31 is taken.
- The write stores the destination at request `+0x78` and then the low byte of `+0x238` with bit `0x40` set (a read
  and a write, not an interlocked one: a change the game makes to that byte between the two is lost).
- "The MULE's own destination" is the walk goal's `+0x9e0`, not request `+0x78` (which is only meaningful after
  a forced destination).

**Live checklist** (two copies, both porters about 60 m from a camp, `share_enemies` and `share_enemy_positions` on)

1. The read-only test command `mulegoal <n>` beside `muleat`: for the n nearest MULEs with a body, log the AI
   pointer by both routes (component `+0x50` and `+0x80`), the AI's state byte `+0x48`, whether the body-goal table
   has `AIBodyGoalDSWalk`, its `+0x9e0` and `+0x850`, D, the request index and the request's `+0x78` and `+0x238`.
   Expected: both routes give one pointer; `+0x9e0` equals `+0x850`; the destination is a point on the ground within
   a few hundred metres and changes when the MULE turns.
2. Run it in both games for the same MULE (same key) twice a second for a minute while the guest's copy is being put
   back. Look at: do the two games' destinations differ (patrol out of step, or the guest's leads to the guest's
   porter), and does bit `0x40` of `+0x238` ever show by itself (then the game clears it, and how fast).
3. The test command `mulegoto <cm>` writes a forced destination that many centimetres east of the nearest
   walking MULE's own destination, once, and logs the goal's `+0x9e0` for the next three seconds. Expected when the
   reading above is right: `+0x9e0` becomes the written point within a tick or two and the MULE turns towards it.
   Then the same repeated every tick for 5 s (`mulegoto <cm+1000000>`): does it arrive, and where does it go when
   the writes stop.
4. Only then a config key: the guest writes the host's pose as the forced destination for a MULE with a body whose
   error is between the deadband and the snap distance, and keeps the teleport above it. Measure the number of
   teleports per minute with and without (the 2026-11-15 run: about one every 2 s for a MULE sent two ways).

**Live (2026-11-15, two copies about 60 m from the camp at 1437,216, Episode 3 save; `mulegoal 4` once a second in
both games, 368 rows; then `mulegoto` in the host's game)**

- Steps 1 and 2. Every row in both games: component vtable `image+0x3dca218`, AI vtable `image+0x3e11880`, both AI
  pointers equal, D's vtable `image+0x3def3e0`. So a MULE's component and AI are exactly those classes.
- `+0x9e0` is where the MULE walks: it moves towards it at 1 to 2 m/s and gets a new one every few seconds. `+0x850`
  equals it while the walk goal is the active one, and is `FLT_MAX` three times (3.40282e+38) when it is not: at the
  end of a walk, and while the MULE runs with another goal (the guest's MULEs running at its porter kept a stale
  `+0x9e0` 130 m away with `+0x850` at `FLT_MAX`). "Both equal and finite" is therefore the test for "it walks".
- The AI's byte `+0x48` is 0 while the AI runs. It was 2 for every MULE of the camp once the host's porter had been
  knocked out and woke 366 m away: they stood still for the rest of the run. The request index is 2 while it runs (the
  fixed byte), 0 or 2 while held.
- The low byte of request `+0x238` showed 0 and 3 by itself (3 while a MULE stood after a walk); bit `0x40` never.
- The two games' destinations differ as expected: each game's MULEs go for its own porter or its own patrol point.
- Step 3, a MULE held still (state 2), 322 m from the porter: the write stayed (bit set, destination unread) for the
  8 s watched and the MULE did not move. A held AI does not read it; the write is now refused for one.
- Step 3, a walking MULE 71 m away (state 0): after one write `+0x9e0` was the written point (10 m east of its own)
  at the next look half a second later, request `+0x78` was zero again and the bit clear (flags `0x1101840` ->
  `0x1101800`): the game takes the request, clears it, and the walk keeps the destination. Written every tick for
  5 s (76 writes), the MULE walked towards the point at about 1 m/s the whole time, 6.7 m in 6.5 s; after the last
  write the request was cleared the same way and it walked on to the point. No fault record in four runs.
- Step 4 is `enemy_position_goal` (`mod/README.md`, "MULEs in the same place"). Since the game clears the request
  when it takes it, the mod writes only while the bit is clear: a write that crossed that clearing could leave half
  a destination with the bit set.
- Riders (2026-11-16, `mulegoal 12` in both games for 30 s): the entity's parent pointer (`entity+0x70`, as for a
  seated porter) was set for exactly the five MULEs of the camp's truck patrol, one parent per game with the vtable
  `image+0x3e26790`, and zero for every other MULE (372 rows free, 202 rows child). In the guest's game the five
  got off during the run and their parent went to zero. A rider keeps a walk goal and state 0 while it sits; the
  actor's teleport does not move it (five riders 140 m from the host's were put there every second without effect).
- A standing MULE (2026-11-16): with the "it must be on its way" rule taken out for one two-copy run, the refusals
  stayed (137 "not walking" against 198 writes) and no destination was ever left waiting: the MULEs the guest could
  not steer are the ones whose walk goal is idle (`+0x850` at `FLT_MAX`), standing in a wait step or running with
  another goal, not ones that have just arrived. Giving such a MULE a destination would change nothing until its
  plan walks again, and then the next look writes one anyway. What is missing for them is a way to make a waiting
  MULE start a walk (the order interface above), not a destination. The rule was put back.
- Still open: what a
  redirected MULE does on arriving (its plan's next step, so far as the two-copy run shows: it is sent again as
  soon as it is 0.75 m off); the threads (the write is made from the game-thread callback; nothing went wrong in
  about 600 writes).

### The walk's gait: the move speed request

**Evidence:** Static; the write not yet run live (2026-11-22).

Asked after the group play runs: a copy walked to the holder's places but could not keep up with an alarmed MULE.

- **The request.** The controller steps that write the per-tick request block (`DSAIHTNPrimitiveTaskController` `+0x30` =
  `0x2f064b0`, the same function as `!ds_force_destination`) include `!ds_request_move_speed` (symbol kept at image
  `+0x7bfba38`, its name at `0x3e16088`; registered at `0x2eb87aa`), `!ds_request_move_scale` (`+0x7bfba40`),
  `!ds_request_camera_based_move_scale`, `!ds_request_cover_peep`, `!ds_request_reset_posture_flags`,
  `!ds_request_add_posture_flag`. `!ds_request_move_speed (x)` (`0x2f06fd3`..`0x2f07026`) stores the float x at request
  `+0xf8` and sets bit `0x80` of request `+0x238` (the forced destination's flag byte; its bit is `0x40`).
- **The walk task writes it every tick by its gait.** The walk step's argument names a gait (symbols `walk`, `run`,
  `sprint`, `parallel_walk`, `parallel_run` at `+0x7bfb720`..`+0x7bfb740`); the start (`0x2f0b8f6`..`0x2f0b953`) keeps it as
  task `+0xb4` = 1..5. The tick (`0x2f0f460`..`0x2f0f56c`), when `0x2f0e230(task)` allows it (a gait set and a posture
  check), writes request `+0xf8` = 0.0 (walk, parallel_walk), 1.0 (run, parallel_run) or 2.0 (sprint) and sets bit `0x80`;
  a task with its own speed (task `+0x64` not `FLT_MIN`) writes that instead (`0x2f0f403`). So the request's value is a
  gait: 0 walk, 1 run, 2 sprint.
- **The reader.** The request block's reader (`0x2e5b1d0`.., the loop over requests of D) copies request `+0xf8` to D
  `+0x6c` when bit `0x80` is set (`0x2e5b5b3`; bit `0x100`, `!ds_request_move_scale`, copies `+0xfc` to D `+0x68`). D
  `+0x6c` is therefore the gait the MULE was last asked for; who reads it was not traced.
- **Unknown:** the order of the walk task's tick and the reader. If the walk task writes its own gait into the same
  request after an outside write and before the reader, an outside "run" is lost while the task walks (`0x2f0e230`
  true); the mod's summary counts how often D `+0x6c` read 1 after it asked (`runs R (taken T)`), which answers it.

- **Live: the outside run is never kept** (`runs 12 (taken 0)`, `runs 16 (taken 0)`). The static reason:
  `0x2f0e230(task)` is true for the gaits walk, run and sprint (task `+0xb4` 1..3) unless the object behind D's virtual
  `+0xa0` says otherwise (its virtual `+0x110`), so the walk task writes its own gait into the request every tick it
  walks, after the mod's write and before the reader. D `+0x6c` is the reader's copy of that request, made every tick
  the bit is set, so writing it directly is overwritten the same way.
- **Not a safe fix yet.** The gait lives in the walk task (`+0xb4`, chosen once from the plan step's argument), which the
  mod cannot reach: the established chain (actor, entity, AI, body goal, D, request) has no link to the running task.
  Another route exists but is not understood: `0x2dae790(obj, x)` stores a speed scale at `obj +0x298` of the object
  behind D's virtual `+0xa8` (less `0x58`); the walk task calls it when its own scale (task `+0x68`, 1.0 by default) is
  not 1, and five actor updates call it each tick with a field of their own when it is over 1 (for example
  `0x2b08c90`: actor `+0x244` to `*(actor+0x680)`, and `actor +0x244` reset to 1 otherwise; `0x2b251bb`, `0x2b498b0`,
  `0x2be41d0`, `0x2a5b83a`). Which actor class those are, whether a MULE's is one of them, and what a scale over 1 looks
  like (a faster walk animation or a gait change) are unknown. Needed first: a read-only probe of `obj +0x298` and of
  those actor fields for walking and running MULEs.

What the mod does (`mule_goal.h` `steer` with a gait, `groupmules.h` `gait`): with a forced destination in group play
it also writes the move speed request 1 (run) when the holder's MULE goes faster than 2.2 m/s or the copy is 2 m behind
one that moves, in the same flag byte as the destination; otherwise it writes no gait (the game's own stays).

## Orders: the mission system

**Evidence:** Static, the reads and the three requests confirmed live (2026-11-12).

`DSMissionSystem* S = *(image+0x7c0aff8)`. Static orders: `*(S+0x108)` -> {count (i32), records pointer at +8}, one
0xa0-byte record per order: `+0x00` its resource, `+0x08` a runtime instance while it is under way, `+0x2a` result
(1 not started, 2 under way or failed, 4 completed), `+0x2c` state (u16: 1 available, 4 in progress, 8 failed, 16
success, 64 not available), `+0x38` the mission id. Resource: `+0x40` the order number shown to the player, `+0x46`
category detail (0 main, 1 sub, 2 standard delivery, 3 standard collection, 8 race, 9 firing range). `+0x110` holds
dynamic orders (lost cargo; ids with bit 62) and `+0x118` online ones. A cargo record's `+0xb0` is the id of its
order.

Cargo units: `T = *(S+0x18)`, rows at `T+8`, capacity (u32) at `T+0x14`, 0x38-byte rows: a hash (0 = free) at
`+0`, the key at `+8` = mission id | unit << 48, the state (u16) at `+0x18`: 1 not delivered, 2 delivered. Live: four
rows, units 0 to 3, state 1 after order 0x372d7 started. A cargo record's unit is its byte `+0xdc` (also the high
word of `+0x1c`); its `+0xb0` holds the mission id without the unit.

Requests are queued under the system's lock and run by its own update: start `0x33b80a0(S, id, 0, 0)` (returns 1
when accepted; the order must be available), success `0x33b82d0(S, id, 0, 0)`, fail `0x33b75e0(S, record)` (reads
only the record's `+0x38`).

Live, Episode 3 save: 1140 records, 723 with an id (485 standard deliveries, 66 collections, 96 main and sub), 53
completed, none under way. Start of order 0x36330 (no. 414): state 4, an instance, result 2, and the game made two
cargo records with `+0xb0` = the id. Success: state 16, result 4, no instance. Fail of another: state 8, result 2.
The same three requests in the partner's game gave the same states there.

### Order cargo: how a cargo record becomes an order's

**Evidence:** Static; the creator run live 2026-11-15 and 16 (2026-11-14).

- A cargo record's `+0x18` is a 64-bit handle, unique among the records in use: the allocator `0x2c4dde0(manager,
  wanted)` scans all `0x1e98` records (in use = byte `+0x21` not 0) and the pending creations for it. With 0 it
  returns the next value of a counter (`manager+0x46d1d0`); with a wanted handle it returns that handle, or 0 when a
  record or a pending creation already has it. An order's cargo is created with the handle `mission id | unit << 48`,
  the same value as the unit table's key: the units of one order differ only in the high word of `+0x1c` (which is why
  that word read as the unit), and one game cannot hold two records of one unit.
- Every creation goes through `0x2c470e0(manager, record[0x118])`: it takes the handle (allocating one when the
  record's `+0x40` is 0; no creation when the handle is taken) and queues the creation record at
  `manager+0x46d1e0`. The creation record's constructor is `0x277fc90` (defaults), its name member at `+0xc8` is
  released with `0x34abff0`. `CreateBaggage` builds the same record with only place, rotation and item hash set.
- The manager fills the cargo record from it (`0x2c84300..`; cargo record offset <- creation record offset):
  `+0x18` <- `+0x40` handle; `+0x21` <- `+0x6c` (1, in the world); `+0x28` <- the item looked up by the hash at
  `+0x48` (`0x3439df0`; the item's own hash is item `+0x34`); `+0x30` <- the integer at `+0x110` as a float, or the
  item's `+0x60` when 0; `+0x34` <- the float at `+0x114`, or the item's `+0x5c` when negative; `+0x38` place and
  rotation <- `+0x00`, `+0x18`; `+0xb0` <- `+0x50` the mission id; `+0xb8` <- `+0x58`, or `+0x50` when 0; `+0xc0`
  <- `+0x60`; `+0xc8` <- `+0x64`, or the item hash `+0x48` when `+0x64` is -1 (so for an order's cargo `+0xc8` is the
  order's name hash of the case, not the item hash); `+0xcc` <- `+0x68`; `+0xc4` <- `+0x4e` (the area; 0xffff = the
  current one); `+0xdc` and `+0xdd` <- `+0x72` the unit; `+0x104` <- `+0x4c` (1 a main or sub order's cargo, 2 a
  standard order's); `+0x204` bit 20 <- `+0x75`, bit 21 <- `+0x76`, bit 22 <- `+0x77`, bit 23 <- `+0x78`, bit 25 <-
  `+0x79`, bit 8 <- `+0x7f`; `+0x208` bit 0 <- `+0x70`, bit 1 <- `+0x7a`, bit 2 <- `+0x7b`, bit 3 <- `+0x7c`, bit 12
  <- `+0x80`, bit 13 <- `+0x81`. With `+0x6e` set the record's address goes into the manager's list of order cargo
  (`0x2c316f0`: `manager+0x46d330` count, `+0x46d338` pointers); with `+0x6f` set `+0x204` gets `0x1301` (the cases
  laid out at a terminal before the order is accepted read `0x281301` live).
- The mission system finds an order's cargo by walking that list and comparing `+0xb0` with the mission id (for
  example `0x33cb8f0`: "is any of this order's cargo being delivered", `+0x204 & 0x300`). A record made by
  `CreateBaggage` with `+0xb0` written afterwards is not in the list.
- The mission system's own filler is `0x33a3a50(mission id, cargo entry, creation record)`: handle at `+0x40`, item
  hash `+0x48` from the cargo resource's item (`+0x34`), `+0x4c` = 2 (1 for a main or sub order), `+0x50` the mission
  id, `+0x64` the resource's name hash (`+0x48`), `+0x6e` = 1, `+0x72` the resource's unit (`+0x4c`), `+0x75` /
  `+0x76` main-or-sub / standard, `+0x7a` and `+0x80` two bytes of the resource (`+0x5a`, `+0x59`), `+0xc0` = 0x13;
  then `0x2c470e0`, then the unit's row in the table (`0x33524b0`). It is called for each cargo entry of the running
  order by `0x336b450(instance)`, which returns at once when the order record's `+0x30` has bit 2 set and sets that
  bit when done: "this order's cargo has been made". Setting the bit before a start would skip the cargo and the
  unit rows with it (not tried; the mod removes the cargo afterwards instead, which keeps the rows).
- The start request's two flags (`0x33b80a0(S, id, a, b)`): `a` sets order flag bit 9 and clears bit 10 before the
  instance is made, `b` (or a global condition) adds a notification. Neither skips the cargo.
- The mod's shared load (`orderload.h`, `share_order_load`) makes the partner's copy of a put-down case with
  `0x2c470e0` and a creation record filled like the mission system's, from what the partner read off its record.
- Live (2026-11-16, two copies, order 0x372d7): a case made that way has flags `+0x204` = `0x280000` like the
  mission system's own untouched cases (bit 0 comes on when the porter is near; `0x300` while it is carried), is
  drawn with the game's label and offers "Carry on Back"; picked up, its record reads exactly like the original's
  (`0x280301`); the delivery terminal takes it and its unit goes to delivered. A handed-in case's record reads
  `+0x204` = `0x280381` and `+0x208` bit 0 set, and it leaves the porter as a put-down does: the unit's row (state
  2) is what tells the two apart.

## Save sections: the game's own serialization over a memory buffer

**Evidence:** Static; one section run live (2026-11-12).

The save is about 45 sections written and read in a fixed order by two straight-line functions (master save
`0x2e1e190`, master load `0x2e11820`), each section by its subsystem's own pair of functions over an abstract byte
stream. Each section opens its own tagged scope and writes its version first, so a section can be called alone.

- Memory stream over a plain buffer: `0x18fc750(obj[0x30, zeroed], u8 mode, buf, i32 size)` (mode 1 to write, 0 to
  read); `+0x18` begin, `+0x20` cursor, `+0x28` end.
- Writer: `0x1d3d420(writer[reserve 0x1000], stream, 0x40, 0x2000)`, finish `0x1d3e8d0(writer)`; bytes
  `0x1d42820`, variable-length integer `0x1d42760`.
- Reader (`LoadState`): `0x1d3d270(reader[0xa8, zeroed], u16 0, stream, u32 size)`; bytes `0x1d41230`, integer
  `0x1d40c00`, scope `0x26215a0`.
- Section pairs (object global: load, save): weather forecast `0x7bf83b8`: `0x2e12520`, `0x2e1e990`; constructions
  `0x7bf4960`: `0x2c9b780`, `0x2ccec10` (per record: write `0x2ca7970(manager, writer, request)`, read
  `0x2c99c50(manager, reader, request, version)`); cargo `0x7bf4968`: `0x2c9b1d0`, `0x2cce980` (its loader empties
  the lists first); mission system `0x7c0aff8`: `0x33b4f80`, `0x33c66a0`; MULE manager `0x7bf09d8`: `0x2b11db0`,
  `0x2b2ba70`; gazer manager `0x7bebec0`: `0x299fc90`, `0x29a6800`; user map markers (getter `0x2f40090`):
  `0x2f35a70`, `0x2f3eda0`; roads `0x7c173b0`: `0x3472eb0`, `0x3477da0`; vehicles (in `0x7bfecc0`): `0x2f79f10`,
  `0x2fa6450`. Most loaders assume a world that is being built (they append or clear); only sections that are
  overwritten in place are candidates for a running game.

Live, the weather forecast (mod research command `stream`): written on the game thread of a running game it is
21334 bytes; the section of a copy on the Episode 3 save was read into a running copy on the Episode 1 save, both
games ran on, and the receiver's section written out again differed from the source in 291 bytes (one block at
5323..6635 and one bit) where it had differed in 4938 before. What the game shows after that (sky, rain) was not
looked at.

## BTs: what destroys a gazer, and the catcher command

**Evidence:** Live, 2026-11-12.

- The gazer's state block is at actor `+0xe8` (the game copies it to `+0x218` at the end of each update: the fields
  noted below as `+0x2e4` / `+0x2b0` are that copy). Live life is the float at `+0x180`, live flags `+0x1b4` (bit 3
  dead, bit 20 a gazer made for the moment, removed by the game when the rain stops), detection byte `+0x1a8`.
- There is no kill function: every kill is `life = 0`, and the actor update (`0x2995210`, run for every actor at any
  LOD) does the rest: flag, the saved record of dead gazers (`0x29a31a0`), the body's reaction. The mod writes the
  life (bts.cpp). Live: a gazer at LOD 0 written to zero in one game was reported, and destroyed in the partner's.
- Two copies of one save in the same BT area hold the same 74 gazers with the same locator UUIDs and positions;
  the actor ids differ. The area becomes active in both through the host's rain.
- Catcher command `0x2a928c0(u8)` live: 0 with no fight running and outside every cleared sphere starts the fight
  around the player within seconds (record at manager `+0x88`, tar and ruins); 1 ends it and leaves a cleared sphere
  (`+0xa8`, at the territory, radius about 280, shrinking with time; saved). Inside a cleared sphere 0 does nothing
  and the weather map there reads clear, so rain placed there brings no BTs.

## Floating carriers

**Evidence:** Live (2026-11-14).

- Fabricate Equipment (terminal, Vehicles & Bots tab) makes a Floating Carrier item; Offload in the locker puts it in
  the field, where it deploys. The deployed cart is a `DSHoveringCartEntity` (vtable `0x3d5fed0`; its `DSCartMover`,
  model, `DSBaggage2CarrierComponent`), with a carrier in the cargo manager `*(image+0x7bf4968)` (`+0x46d280` count,
  `+0x46d288` array): carrier `+0` u32 type 2 (Cart; 1 player, 3 truck, 4 bike, 6 post, 7 terminal, 8 MULE),
  `+0x20` the entity's `+0x20` (entity = it - 0x20), `+0x38` id (bits 13..20: GameActor unit 9, as the game's own cart
  listing `0x2c52160(manager, 9, &list)` filters), `+0x40` position (3 f64), `+0x88` flags (bit 0 set while attached
  to the porter: 0x20 -> 0x21 on Attach Carrier). Entity world transform `+0xc8` / `+0xe0`.
- Creation: `0x2669710(&id, request)` (the only formatter of `DSCart_Debug_%d`; called by the cargo manager when a
  Floating Carrier item is placed) fills a 0x70 creation record and asks the GameActor manager `*(image+0x7bbb8c0)`
  for actor type 9 (`0x22fbe60(manager, 9, record, &id)`). Request: `+0` position, `+0x18` rotation (36 bytes), `+0x40`
  variant word (from the item `+0xc4`; 0xffff picks the default), `+0x48` the item's cargo record, `+0x50` id (the
  image's default at `0x4af1150`), `+0x54`/`+0x55` bytes, `+0x58` level-2 flag. Live with no record: a cart appeared
  at the place asked, could be attached, towed and ridden ("Detach Carrier", "Open Cargo Menu", "Ride Carrier").
- Moving: `Entity_ExportedSetWorldTransform` (`0x2361ea0`) does not last (the cart's mover puts it back). The game's
  own placement `0x2cb2e00(record, transform, 1)` sends the entity a teleport message: object with vtable
  `0x3dd96b8`, `+8` byte 0, `+0x10` position, `+0x28` rotation, sent by `0x235c990(entity, &msg, flag)`; live this
  moves the cart and it stays. For a cart record (list item `+0x3b` == 0xa, record `+0x80` == 0xf) it also moves the
  cart's GameActor (`0x2c56650`, virtual `+0x10`).
- Removal: when a cart's record goes away the cargo manager marks the actor (byte `+0x110` = 1) and calls
  `0x22fbd10(GameActor manager, &id)` (finds the unit of `id >> 13`, then `0x22f8df0`); live the call alone removed
  the cart (its carrier gone, the game running on).
- A cart made with no record (`+0x48` = 0) is not saved: made, autosaved by using the terminal, game restarted from
  that autosave: no cart carrier (live). Another caller (`0x26cd664`, in `0x26cae00` of the player system) sets `+0x54` = 1.
- Lab commands: `cart N` (make one N m east of the porter), `cartmove N`, `cartdel ID`. `carts.h` is the feature.

## Real captures and the end-of-fight message

**Evidence:** Live (2026-11-14).

- A real capture is scriptable: two copies, the shared rain at the BT area by 668,252, and one porter walked with
  scripted input to the gazers there is caught within about five minutes. The game then starts its own catcher fight,
  and the caught porter usually dies in it: a real voidout with a 75 m crater. `Is_Drag` / `Int_Is_GazerCatch`
  (vitals.h) read caught, then the dead bit read dead. Kit regression `capture`.
- Equipping the Anti-BT handgun on the Episode 3 baseline: wheel `key 1 700`, `key 1 900 mouse 3000 2400`, then
  `key 1+LMB 250 mouse 3000 2400` (release alone does not equip; the cursor starts on the equipped item). Aim
  `key RMB`, charge `key RMB+LMB 1200`, fire on release; Q scans and shows the gazers. Gazers 13 m away came to the
  porter and caught him before a shot hit. From 20 m, aimed by the scan image (blue BT particles: B > 130, B - R > 70,
  B - G > 35; the turn while aiming is about 800 mouse counts per screen width), two charged shots killed a gazer:
  the mod sent it and the partner's game removed the same gazer. The scan also paints terrain edges blue, so picking
  the target from the image alone is not reliable yet.
- `0x2a6cf20(catcher manager, id, &reason, 0, 0)` sends an end message with a reason hash: the second argument is a
  fight id (the record's catcher actor id; 0 the newest fight `C+0x9c`, `-1` every active record with an entity;
  correction 2026-11-24, [several bosses](../research/multiple-bosses.md)). Catcher command 1 passes `-1` (`0x2a92a9c`),
  so it ends every fight, not only the mod's; `catcherat_end 2 ID` sends it to one id (prologue pinned:
  `4c 8b dc 55 53 49 8d 6b a9 48 81 ec b8 00 00 00`). It sends to every
  active catcher with `-1`. Callers pass `0x3dc0213f` (catcher command 1: ends with a cleared sphere), `0x243ae63b`,
  `0x6c0c039c`, `0x073933db` (wrapper `0x2a93770`), `0x01e6fd55` / `0x1ba871e8` (beside manager `+0x2ad`) and
  `0x1d19464f` (a timer at `+0x8c` running out). Live with lab command `catcherend HASH`: `0x6c0c039c` and `0x1d19464f`
  left the fight running. `0x073933db` ended it without a cleared sphere, then the porter voided out. Whether that
  reason caused the voidout ("the catcher took him") or the fight did is **unknown**. Catcher command 4 (a
  `0x3d4cf4a9` message) did nothing visible. The mod therefore does not end a partner's fight for him: he leaves it
  as in the game, by getting out of the tar.

## The game's death and drag poses on the body

**Evidence:** Static, then live (2026-11-13).

- The body is a `DSPlayerAKukanEntity` (vtable `0x3d7de48`, 0x7a0 bytes), not a `DSPlayerEntity`: it has no player
  state machine and no control table at `+0x4dc8` (an earlier experiment that wrote there wrote past its end).
- The player's states play these poses with ordinary named controls (no animation request): death (state 9) writes
  `Is_Dead` = 1 and `Temporary_Bool0/1` = 0, then `Temporary_Bool0` = 1 once lying; the BT drag (state 16) writes
  `Is_Drag` = 1, `Temporary_Float0` = a heading (plus or minus 90) and pulses `Action_Rewind` and `Action_Rewind_Long`.
  Every frame the game ORs these into `Is_Actions`: the network leaves locomotion only through that gate, which the
  mod had held shut for a downed partner.
- Live: with the gate open and the death writes the body plays the game's own collapse, then holds its last frame
  upright: the lying part of the porter's death is physics (the dying sub-state starts the porter's ragdoll and pushes
  it along the hit for 0.3 s, `0x2858a6e`), and the body has no ragdoll. Entering the "dead" sub-state directly
  (`Temporary_Bool0` = 1 before the pulse) changes nothing. What works (`partner_poses`, the default): the collapse
  pose laid on its back with the old transform: a body curled on the ground. The BT drag needs nothing more: the
  drag writes give the game's own drag (face down, clawing). Both end cleanly when the partner is up again (the
  controls go back and the body stands).
- `Is_Landed` is a landing pulse the fall code writes, not a contact flag; the body's own class binds 18 controls
  (`Is_AKukan`, `Temporary_*`, guard and upper-body ones) and nothing writes its records but the mod and the
  exported setters, which skip a write of the value already stored (`0x23971f4`).
- Rest (live): the porter's rest state keeps `Is_TakeABreak` set while sitting or sleeping (also when the game seats
  an idle porter by itself). It is a bool control: its byte read as a float is a denormal, and the game's DAZ/FTZ mode
  compares it equal to zero, so the mod compares the raw bits. On the body, `Is_TakeABreak` = 1,
  `TakeABreak_State` = 1, `TakeABreak_Type` = 0, `Temporary_Float2` = 0, `Temporary_Float8` = 1, `Temporary_Bool5`
  and the `Action_Rewind`/`Action_Rewind_Long` pulses sit it down in the game's rest pose; `Is_TakeABreak_LoopEnd`
  stands it up.

## Wheels: how the game poses them, and the partner's display vehicle

**Evidence:** Static, then live (2026-11-14).

- No Morpheme: the vehicle update `0x2f78dc0` (MsgEntityUpdate of VehicleEntity) calls entity virtual `+0x168` (bike
  `0x2f9d170` -> `0x2fa3370`, truck `0x2f9e750`), which writes the wheel joints (and their suspension arms, the bike's
  handle, the truck's steering wheel) straight into the model's current pose record from the Havok wheel state
  (physics `+0x330`, instance `*(+0x28)`, wheels `*(inst+0x88)` stride 0xc0: suspension length +0x50, spin axis +0x70,
  steering quaternion +0x90, spin angle +0xa8; per-wheel transform `0x215b870`). It sets no dirty flag.
- The display vehicle has no `+0x330`: the update returns at `0x2f78df7` (and skips the pose for flag `0x08000000` at
  `0x2f79004`), so nothing ever poses its wheels.
- Pose record: model `vehicle+0xb8`; current record index model `+0x250` (0/1); record k at model `+0x170 + 0x70*k`
  (skeleton `+0x20`, joint array `+0x30`); skeleton joint count `+0x20`, joint table `+0x28` (stride 0x10, parent int16
  at `+8`); a joint is 0x30 bytes (rotation quaternion xyzw, translation, scale).
- Wheel joint indices, set from the resource on MsgEntityInit (valid without physics): the "motorbike" is the reverse
  trike, 3 wheels at entity `+0xcb0/+0xcb4/+0xcb8`; the truck has 4 wheels at `+0xc60..+0xc6c`, each under a 3-joint
  suspension arm.
- Live: the driver's truck model has 47 joints; its 4 wheels with up to 3 parents each are 16 joints. Sent with the
  animation sample (core VehicleJoint) and written into the display truck's current record each tick (index and
  joint-count checks, plain writable memory, then entity `+0x88` bit 0 as the game's transform writer sets it): the
  write is accepted (same 47-joint model).
- The vehicle's resource is `*(*(*(entity+0x58))+0x20)` (getter `0x1dde990`, used by the init `0x2f74e90` to copy
  resource `+0x2e8..` into entity `+0xc60..`); its handle joint is `+0x308` (truck: the cab's steering wheel, joint 31
  of 47) and `+0x2f4` (bike handlebar). With it all 47 truck joints matched live.

## Mirroring the porter's animation controls

**Evidence:** Live (2026-11-13).

- The porter's MorphemeAnimationManager (component vtable `0x3d09910`) holds 434 records (+0x50 count, +0x58 array,
  48 bytes each: name +0, network id +8 (-1: the network does not use it), value +0x20, a byte for a bool, a float).
  270 are the player registration (bool and float enums, research-pose). Of the other 164 (the engine's generic
  humanoid names) 14 are in the porter's network: `Speed`, `Sprint`, `Move_Heading`, `BalanceIK_Weight`, `Aim_Heading`,
  `Aim_Pitch`, `Parallel_Shift`, `Dash_Ready_Rate`, `Is_Move_Stop_Short`, `Turn`, `Reload` and three
  `Sequence*Active` flags.
- `Speed` is not the speed over ground: standing after a walk it reads 1.8 (with `Stop_Speed` and
  `Action_Move_Speed`); the network takes it with `DSMove` and the move floats.
- Hazard: the exported Init (`0x23970b0` float, `0x2397050` bool) creates a record for a name the manager lacks and
  reads the control's current value from the network (`0x2390e70` -> instance virtual +0x90 -> `0x1a4ba70`). For
  some of those 14 (values the network computes, like `BalanceIK_Weight`) the value slot in the body's instance is
  unset (-1) and the read faults at `0x1a4ba9f` (live: a game-thread access violation, the mod stalled). The mod
  binds only the registration's names plus `Sprint` and `Speed`, which it had bound before.
- Writing every registration control the porter has into the body (changed values only; one-frame pulses through
  `TriggerBool`) reproduces his animation: the body sat, dozed and walked like the porter, and both games' records
  matched value for value.

## Voidout craters

**Evidence:** Static, then live (2026-11-13).

- Boss BT manager `C = *(image+0x7bee060)`: active craters `+0x280` (count) / `+0x288` (records of 0x60), pending
  `+0x290` / `+0x298`, id counter `+0x2a8`, "rebuild" byte `+0x2ac`, crater resource `+0x2a0`. Record: `+0x18`
  position (3 f64), `+0x30` radius, `+0x3c` activated, `+0x44` countdown (8.1 s), `+0x48` id, `+0x50` area,
  `+0x54` yaw, `+0x58` flags (bit 0 disabled crater, bit 1 remove). The only creator is the voidout itself
  (`0x2a003d0`, from the catcher's annihilation); the update `0x2a74d90` moves pending records to the active list
  and, when the countdown ends, activates them (area effects) and spawns the crater entity (`0x2a014e0`: a world
  data map deformation and an effect component) and a topography rebake region. The active list is saved.
- Adding one without a voidout (voidout.cpp): append to the pending list (grow with `0x2a6a260(list, data, count)`),
  fill position, radius, area, yaw, a new id, `+0x3c = 1` (already activated: only the entity and the rebake), set
  `+0x2ac`. Live: a 30 m crater appeared at once, a deep bowl with its floating debris, the porter unharmed.
- Area: `0x262a8c0(*(image+0x7be6318))` (the current area, 22123 near Lake Knot); records are processed only in their
  area.

## Riding along

**Evidence:** Static, then live (2026-11-13).

- No seat objects: every rider is parented or attached to a helper. For the player the "follow a helper" part is a
  mode of `DSPlayerMover` (vtable `0x3d6f018`, the porter's `+0xb0`): `0x26bcfa0(mover, u32 joint = *(porter+0x934),
  Ref* carrier, String* helper, float local[16], float blend)` holds him at the helper of the carrier's model each
  frame; `0x2696c50(mover, float blend)` lets go. State byte `mover+0x720`: 0 free, 1 blending in, 2 held, 3 out.
  The carrier is a registered ref slot `{entity+0x20, 0, 0}` (`0x191c790`), which the routine releases itself; the
  name is a game string (`0x190aa00` / `0x190ad20`). It checks nothing about the vehicle: a missing helper just ends
  the hold. The game carries the player on a buddy bot this way (`0x2911e30`, `HLP_C_SitDown`).
- Live: on the mod's display truck (pooled, no physics, moved by transform playback) `HLP_Enemy` holds him on the
  driver's side (`_2`, `_3`, `_4` other places along the sides); the hold followed the truck while it moved and the
  porter walked normally after the release.
- The display truck has no collision objects: its model's collision parts (part flag bit 8) have no instance at
  part `+0xd0` (live), because the pooled creation skips the physics setup `0x2f73170`. Nothing to switch on.
- The motorbike has only `HLP_C_Driver` of these (live: `HLP_Enemy` and `HLP_C_SitDown` are not on its model, the hold
  ends at once); held there, the porter stands where the driver sits. A pillion seat needs an offset (the local 4x4).
- Hold at a fixed place (2026-11-20, static): `0x26bd130(mover, u32 joint, const World*, float local[16], float blend)`
  copies the place to `+0x7c0` (3 doubles) and `+0x7d8` (3x3 floats), the local to `+0x770`, the blend to `+0x72c` and
  `+0x73c`, sets state `+0x720` = 1 and `+0x7b8` = 1 (place, not helper), zeroes `+0x734`/`+0x738` and the joint
  `+0x760` (0xffffffff: none). The mover's update `0x26ca560` takes `+0x7c0` (or the helper's transform when `+0x7b8` is
  0) times `+0x770` as the target `+0x800` (x, y) / `+0x810` (z); `+0x734` > 0 would blend the height towards a ground
  probe, 0 keeps it. `0x268a688` steers the velocity `+0x410` towards the target while the blend `+0x740` is above 0
  and, once it reaches 1, hands the target over as the position. So the held place carries its height; live a porter
  held from a roof stayed 9.5 m above the place, so something after this (most likely his collision) stops him going
  down: unknown. The mod moves such a porter to the vehicle with the teleport first (passenger.h `board`).

## Carrying another player

**Evidence:** Static only, nothing called (2026-11-21).

How the game carries a body, read in build 13300582 (`ds.exe` sha256 `9d5306d7...edd2b`, opened read-only):

- **A carried body is cargo.** The President's corpse, porters the player rescues, Mama and the like are all
  `DeadBodyBag` entities (`DeadBodyBagEntityResource`, `DeadBodyBagModelResources`, `DeadBodyBagMoverResources`) with
  extra components for a living person: `DSDBBAlivePorterComponent` (+ `...FacialComponent`), `DeadBodyBagMamaComponent`,
  `DeadBodyBagFoodWomanComponent` (all names from RTTI). Their records are `DSBaggage2` with case type 6 `BodyBag` and
  volume type 4 `Human` (above, "Skip or substitute nonstandard objects"); the private room refuses a porter who carries
  one ("Cannot enter to the privateroom : CorpseBag"), `Deactive_Vehicle_CorpseBag` and `DSSdRestingWithBodyBag`,
  `DSSdBodyBagPickUp` exist for the vehicle, rest and pick-up cases. So the game has no "carry a humanoid" path: it carries
  a body-bag cargo record on the porter's carrier, and the record's entity draws a body.
- **Where it hangs.** `HLP_DeadBody`, `HLP_DeadBody_2nd`, `_3rd`, `_4th` (string `0x3dd9f20`, `0x3dd9f30`, ...), the
  vehicle variants `HLP_LR_DeadBody`, `HLP_RR_LR_DeadBody` and the private-storage `HLP_PSDeadBody*`. References:
  `0x2c54810` (the slot's helper chooser, "Carried cargo" above), `0x2cc33b0` (the cargo entity's update, which re-parents
  a body bag to the holder and sets the helper), two more in `0x2cbfc7d` and `0x2cc21bd`, and `0x2d60340`.
- **`0x2d60340`, the body bag's "held" state.** Called only from `0x2d46b0f`, a dispatch in `0x2d46630` on a state byte
  (2 -> `0x2d60340`, 5 -> `0x2d60880`, others to `0x2d627e0`/`0x2d63080`): with `this` a component of the bag entity
  (`this+0x48` the entity), it looks at the holder (`entity+0x70`, then `+0x70`), and when that is a `DSPlayerEntity`
  (metadata `0x4bc6e00`, the porter's own class) and `0x2717100(holder, 3)` holds, it chooses a posture number in
  `*(this+0xd8)+0x190`: 100 (one case), 0x40 or 0x41 by whether the slot helper (`0x2c54810`) is `HLP_DeadBody`, else 99 or
  5/4 likewise, then `0x2d420a0(this, arg, posture, blend)` applies it (that looks up a component of the entity by type
  `0x4baac00` and steps its own state `+0x2e8`). **Inference:** the bag's body takes a pose by where it hangs (on the back
  under `HLP_DeadBody`, in another slot, on a non-porter holder). Not established: what the numbers mean, what `0x2717100`
  checks, whether a non-bag entity can take these postures.
- **The mod's drawn body is not a bag.** It is a `DSPlayerAKukanEntity` (the resident double's class), driven by the mod's
  transform playback; nothing above makes it hang on a helper. The visual route that exists is the one in "Carried
  cargo: what a porter carries" above: `Entity_ExportedSetParentAndAttachToHelper` (thunk `0x2361dc0` -> `0x234ceb0`:
  entity, parent, helper name as a C string, bool) sets the parent and an `AttachToHelperMover` with the helper name.
- **The carried player's side** uses what is live already: the player mover's hold at a fixed place (`0x26bd130`, "Riding
  along" above), the passenger code's `place` seat; nothing new is called.

What the mod does without a live run (`carryplayer.h`, mod/README.md "Carrying another player in group play"): the carried
player's porter is held 0.35 m behind and 0.25 m above the carrier by that hold; the carrier's game draws the carried body
there by its transform, in the pose its presence says (the collapse or the drag), not hung on a helper.

The live experiment for the carrier's side (one copy first; the body guard and update link as they are):
1. With A carrying B, stop driving B's body in A's game (no goal for that key) and call `0x2361dc0(body, A's porter
   entity, "HLP_DeadBody", false)` on the game thread. Read the body's world transform each frame against A's porter and
   the body's `+0x70` parent and `+0xb0` mover (an `AttachToHelperMover`, vtable from type `0x4b140a0`). Expect it on A's
   back and following A without the mod's playback.
2. Judge the pose on screen: the body lies in the collapse pose of the presence; if it hangs wrong, try the drag pose and
   no pose; record which looks carried.
3. Undo: `0x2361dc0(body, 0, "", false)` or the body's own parent back, then the playback again; read that the body
   stands where its presence says and that removing it later does not fault (the deferred-call corruption: "Deferred rep
   calls" below).
4. Also read, with a real body bag on the porter (an episode 1 save carries the President's), the bag entity's
   `*(component+0xd8)+0x190` and the state at `+0x2e8` while carried and while set down, to name the posture numbers.
## A seated rider and solid vehicles

**Evidence:** Static only, nothing called (2026-11-21).

Pinned build 13300582 (SHA-256 checked), objdump, `.pdata` bounds and rel32/pointer scans. No game ran.

- **The pose the game gives a porter on a vehicle is a handful of his own animation records, written with three leaf
  setters** on the porter entity (the `[state+0x30]` the mount passes, the same entity whose `+0x934` is the joint):
  `0x273f7f0(porter, u32 enum, bool)` sets the bool record at `porter+0x4dc8+12*enum` (bit 4 the value, bit 2 dirty),
  `0x2741df0(porter, u32 enum, float)` the float at `+0x470c+12*enum` (dirty bit 2 of `+0x4708+12*enum`; the value is
  the third argument, `xmm2`), `0x2741c80(porter, u32 enum)` a one-frame pulse (bit 1). No lock, no call out; the
  player's flush (`0x278b4d1..`) hands dirty records to his animation network. The mount `0x2772c10` writes
  `Is_Vehicle` (0x19) true, pulses `Action_Rewind_NoInter` (0x44) and `Is_Force_Upper_Reset` (0x7d), then
  `Vehicle_Type` (0x1b), `Vehicle_Seat` (0x1c) and `Turn_Heading` (0x04); the riding state's cleanup `0x27e96fb`
  clears `Is_Vehicle`.
- The bool setter's calls with an immediate 0x19 (a byte scan of the 270 call sites; a register-held enum would be
  missed) are `0x2772ee9`, `0x27749be`, `0x277992c` (true) and
  `0x27e96fb` (false); no code in the player's range addresses that record (`+0x4ef4`) directly, and its one reader
  through the getter `0x2717c40` is the action selector (`0x2803f0b`, which makes `Is_Actions` from it and pulses
  `Action_Rewind` when the set changes). So a value written once stays until cleared. Writers of `Vehicle_Type`:
  `0x2774469`/`0x277448c`/`0x27744b5` (0, 1, 2 or 3 by vehicle) and `0x2779942`.
- **`Vehicle_Type` 10: riding a floating carrier.** `0x27794d0` is the entry next to the vehicle mount `0x2772c10` in
  one handler table (`0x4bcd230..`, slots `0x2772c10, 0x2774a40, 0x2777120, 0x2778170, 0x27786f0, 0x2778fd0,
  0x27794d0, ...`). Its phase 0 links the actor at `state+0x1e0` (a carrier) with `0x265a260(carrier, porter, false)`
  and `0x265a5a0`, parents the porter to it (`0x235e990`), and at `0x277992c..0x2779978` sets `Is_Vehicle`, then
  `Vehicle_Type` = the constant at `0x3b9c178` (10.0), `Turn_Heading` 0 and `Temporary_Float0/1` 0.
- The buddy bot's carry (`0x2911e30`, `HLP_C_SitDown`) parents the porter and holds him on the helper with the mover's
  follow mode (`state+0x58` vtable `+0x338`, then `+0x230`, `+0x10` with 6, `+0x2d0`, `+0x280`); no animation setter is
  called there, so its sitting pose comes from another state (not found).
- **What the mod does with it (`rider_pose`, passenger.h `Pose`):** on getting on, `Is_Vehicle` true, the two pulses,
  `Vehicle_Type` (truck 1, bike 0, a carrier 10), `Vehicle_Seat` 0 and `Turn_Heading` 0, in the mount's order; on
  getting off (key, link, event, the game letting go) `Is_Vehicle` false. The setters' first bytes are checked; the
  ride works without them. The truck's rider is held at the cab's other seat (0.43 m right, 0.82 m ahead, 1.94 m up of
  the truck's origin, where the driver's game holds his body, live 2026-11-13) with the mover's "hold at a place"
  form, like the bike's. **Unknown until live:** whether the network shows the seated pose while the player's own
  state is on foot (the mover holds him, the player state is not the riding state), and whether anything else reads
  `Is_Vehicle` through the record (none found).
- **Keeping him at the seat's height:** a `place` seat carries its height (`0x26ca560` takes `+0x7c0` with its z), but
  live a porter held from a roof stayed 9.5 m above the seat (something after the mover, most likely his collision).
  The mod reads him every tick; three ticks off the seat's height by more than 0.75 m once held put him there exactly
  (the player teleport, mode 0) and hold him again, at most every 2 s and five times a ride (passenger.h `Height`).
- **Set down on the ground:** the ground placement of the player teleport (`DSPlayerEntity` slot `+0x20`,
  `0x3737930`) casts from 2 m above to 2 m below the place and leaves the place as given when nothing is hit
  (`0x3737ad2`). The teleport writes the entity transform at once, so a read-back after it tells whether ground was
  found: still at the asked height (within 5 mm) means no hit. The mod tries beside the vehicle on his side, the other
  side, behind and in front, each at the vehicle's height plus 1 m, and keeps the first that stands within 2.5 m below
  to 2 m above the vehicle's height; with none, beside him at the vehicle's own height exactly (passenger.h
  `setDownPlaces`, `landed`, `lastResort`). Nothing longer than the game's 2 m probe was found to call.
- **Other players' vehicles are solid:** none has collision objects (pooled creation, above), so for a porter on foot
  the partner truck's keep-out box now covers every vehicle the fleet shows, parked ones too (othervehicles.h
  `keepOut`, the exact teleport as before). For a porter driving his own vehicle (`vehicle_push`): the vehicle is an
  entity with physics; `Entity_ExportedPlaceOnWorldTransform` (`0x2361c00`: `test rcx,rcx; je; xor r9d,r9d; jmp
  0x235a010`) is the game's scripted entity placement: without placement it writes the transform under the entity
  lock and delivers `MsgEntityTeleported` to the entity's physics representation and handlers (see "Moving the
  porter"), which moves the physics bodies and the children (the seated porter). The mod moves his vehicle out of the
  other's box across the ground by the smallest separating move (two boxes, separating axes; not when deeper than
  2 m), checking the call's bytes and that the vehicle's vtable is the motorbike's, truck's or speed car's
  (`0x3e25db8`, `0x3e26790`, `0x3e274d8`). **Unknown:** what the teleport does to the vehicle's velocity (it keeps
  driving into the box until the driver stops, so it may jitter at the side); no vehicle-specific velocity or brake
  setter was found (the VehicleMover's velocity slot reads the physics object, see "VehicleMover"). A game routine
  that teleports a vehicle through its mover was seen (`0x2fee525..0x2fee65f` writes mover `+0xa68` and calls
  `0x235a010`), but the mover type it checks (`0x4cacb20`) was not identified, so it is not used.

## Carried cargo: where the game puts each case

**Evidence:** Static, the reads confirmed live (2026-11-13).

- The porter's carrier is also at `*(image+0x7be7980)+0x20220`. Per stack of a slot: `+0x3c` the helper it hangs on
  (a name hash; `0xffffffff` = the entity itself), `+0x40` its place on that helper, `+0x80` its world transform
  (smoothed, written every frame). Per record: `+0x38` the case's world transform (3 f64 and 9 f32, rows right,
  forward, up), written by the game's packing each frame, and `+0x148` its mesh (0: not drawn, as for worn gear).
- Live (Episode 3 save): five back stacks on helper `0x024334b7` (two of them sideways or on top, with another
  rotation), one case on each hip (slot types 4 and 5, helpers `0x0e83efbc`, `0x47f05029`), gear slots 10 and up on
  the entity with no mesh.
- There is no way to draw a load on another entity without real cargo records (the cargo menu's double shows the
  porter's own carrier). So the mod sends each case's transform relative to the porter's backpack entity and places
  its own case meshes at the same places on the body's backpack copy (carry_place.h).

## Structure levels

**Evidence:** Live (2026-11-13).

- The construction object starts 0x18 before the table record described under "Structures" (record `+0x18` id is
  object `+0x30`). Level: object `+0x84` (record `+0x6c`): 0 for ladders and ropes, 1 for a structure as built
  (a bridge still waiting for its materials too), 2 and up after upgrades; the top level is `*(object+0x90)+0x98`.
- `0x2c5d9d0(object, u32 level, i32 out[6])` fills what that level needs in all (the sum of the steps up to it).
- Materials from other players (`0x2c321a0`, see the pavers) are counted on any construction, but only a paver
  takes its level from them at once. Other structures level up through the manager's queue
  (`0x2c69170(manager, object)`, what the structure's own menu calls after a delivery): the level changes when the
  game's build has run, about 50 s later (live: a generator, in range of the player).

## Roads: auto-pavers

**Evidence:** Static; reads, delivery and completion confirmed live (2026-11-13).

- An auto-paver is a construction (type byte `+0x34` = 36) in the construction manager `*(image+0x7bf4960)`: object
  list `+0x56a258` (count) / `+0x56a260` (pointers). Per paver: `+0x30` construction id (the same in every game: 52
  pavers, ids 252 and 2031..2511), `+0x40` position, `+0x84` level (1 = no road, 2 = road built), `+0x520` road hash,
  six i32 per material set (0 chiral crystals, 2 metals, 3 ceramics used; 1, 4, 5 unused by roads): `+0x210`
  delivered by this player, `+0x248` delivered by others, `+0x524` online materials not yet counted.
- `0x2c59770(paver, i32 need[6], i32 have[6])` returns 1 while the next level is not supplied and fills `need` with
  the whole requirement of that level (live: unchanged by a partial delivery), 0 when supplied.
- The terminal's delivery ends in `0x2c41540(paver, i32 mats[6])` (adds to `+0x210`) and, when supplied,
  `0x2c69170(manager, paver)` (queues the level-up, which plays the build and then tells the road system).
- Materials from other players: `0x2c321a0(paver, u64 *(paver+0x458), i32 mats[6], u8 1, null)` adds to `+0x248`
  and recomputes the level at once; with the requirement met the paver goes to level 2 without the cinematic and the
  road is printed. This is what the mod calls for the partner's deliveries (roads.cpp).
- The global at `image+0x7c173b0` is the online ledger of highway resources (upload queue, totals, contributors),
  not the road state; the drawn road belongs to the road system `*(image+0x7bfa148)`, keyed by the road hash.
- All pavers exist as objects whatever area is loaded (live: the Episode 1 map lists the same 52), and while a save
  loads they read as empty: a reader must not take the jump after a load for deliveries.

## Catcher life

**Evidence:** Static; read and write confirmed live (2026-11-13).

- Each catcher of a fight has a record (manager `+0x88` count / `+0x90`, stride 0x110: `+0x0` weak entity (entity =
  value - 0x20), `+0x20` actor id, `+0x28` type (0 octopus, 1 quad, 2 whale, 3 titan, 4 ghost), `+0xf0` 0 = active,
  `+0xf4` life in percent, written by the component every tick).
- The life is in the entity's catcher base component (vtable `image+0x3daf340`; found among the entity's components,
  count `entity+0x90`, pointers `entity+0x98`; `+0x48` entity, `+0x58` actor id): `+0x138` full life (100),
  `+0x13c` life, `+0x140` the life the bar shows (follows at 10 per second). Hits are converted to percent by the
  catcher's full life and the difficulty, so percent compares between two games.
- A written life is honoured by the bar, the record and later hits. Death is not polled: it happens only inside the
  hit that takes the life to zero, and that handler leaves at once when the life is already zero. So zero must never
  be written (the catcher would be unkillable); the mod leaves 0.05.
- A cleared sphere is {x, y, encounter radius, countdown from 300}; it goes when the countdown ends.

## BTs: the gazer and catcher managers

**Evidence:** Static; the reads confirmed live (2026-11-12).

Gazer manager `G = *(image+0x7bebec0)`: `+0x238` byte "timefall here" (the weather map at the sampled position
`+0x118`: on below -0.5, off above -0.3); registered BT areas `+0x320` (count) / `+0x328` (pointers), active ones
`+0x330` / `+0x338`, rebuilt every frame; live gazer actor ids `+0x78` / `+0x80`. An area object: position `+0x20`
(3 doubles), radius `+0x22c`, a byte `+0x29b`, its UUID at `+0x98`. A gazer actor (in the unit with vtable
0x3da58a8, index = id & 0x1fff minus the unit's first): locator `+0x18`, LOD `+0x24`, transform `+0x28`, flags
`+0x2e4` (bit 0 has an entity, 3 dead, 9 active), life `+0x2b0` (float). Catcher manager `C = *(image+0x7bee060)`:
streamed territories `+0x308` / `+0x310` (`DSCatcherTerritoryLocator`: UUID `+0x8`, encounter radius `+0x80`,
annihilation radius `+0x84`), catcher records `+0x88` / `+0x90` (stride 0x110, `+0xf0` byte 0 = active), cleared
spheres `+0xa8` / `+0xb0` (4 floats each). Hunter manager (inferred) `*(image+0x7becbd0)`, `+0x140` non-zero while
a hunter crowd is up. `*(image+0x7becbc0)` is the catcher jellyfish manager.

Live, Episode 3 save: 25 areas registered around Lake Knot City, none active in clear weather. In the area at
668,252 (radius 250): on arrival 74 gazer actors were live (each with a locator UUID) and one territory streamed
(encounter radius 230, annihilation 75); the byte `+0x29b` of that area was 1, of far ones 0. When the mod's shared
rain made the map wet there, `G+0x238` went to 1, the area was in the active list, and the ten gazers with an
entity (20 to 45 m away, life 300 to 1500) had flags 0x90a01 or 0xa0a01; the others 0x90200 and 0x10200 without an
entity, and 35 with bit 2 (0x10004, 0x1010004) not decoded. No catcher record, no cleared sphere, no hunter crowd.

## Culling job and a drawable that left the tree

**Evidence:** 2026-11-13: crash record, then static.

- The crash that looked like a hang near delivery points: an access violation reading address 0 at `ds.exe+0x1d5cb8a`
  (`mov rcx,[rax]`, `rax = [r14+8]`) on a worker thread; the game then sits in its own crash handler, so the window
  stops answering. Stack: `0x1d5898d` < `0x1d5a344` < `0x1d5a3b6` < the job system.
- The job is the renderer's `CullDrawableObjectsSGTriggeredJob` (execute `0x1d5a3a0`, body `0x1d5a260`): it walks
  the leaves of the culling KD tree (`0x1d58690` per batch) and for each visible drawable calls `0x1d5ca70`, which
  reads the drawable's leaf pointer (`+0x8` of the cull sub-object at `GeometryObject+0x60`) and its index in the
  leaf (`+0x10`) without the null check the game makes at its other users (`0x1d5a96e`, `0x19402d2`, `0x1941829`).
  The pointer is null exactly while a drawable is not in the tree (new, removed, or being moved between leaves).
  The job takes neither the culling manager's lock nor the tree's: the engine relies on the tree not changing
  while it runs. A drawable removed or moved between the job's two reads gives this fault.
- What the mod did at that moment: a player who takes an order at a terminal has, for a while, another resource as
  his cuff link; the gear mirror (which models the partner's pieces on this porter's own) took that for a change of
  gear, removed the cuff's copy on the partner's body and made one from the new resource. One time in four that left
  a drawable listed in a leaf with its leaf pointer null: not a torn read but a lasting state (with the guard in, the
  job met it about 300 times a second for as long as the run lasted). Removing and re-making all the copies in a
  quiet moment does not do it (20 full rebuilds, 160 visibility flashes, a dozen pause menus and terminal visits
  without an order: no fault). The mirror now knows a piece by its helper alone and leaves the copy alone
  (gear.cpp), which takes that replacement away entirely.
- Why the state lasts (static follow-up): the culling manager is `*(image+0x578c130)` (vtable `0x3c0e780`; `+0x8`
  cull jobs running, `+0x10` SRW lock, `+0x18` KD tree, `+0x20` node count, `+0x28` nodes of 24 bytes, `+0x3c` pass
  active). Adding and removing a drawable take the lock; the bounds update (`0x1d5a950` -> `0x19402a0`) takes none
  and reads the drawable's leaf first: when the leaf it holds is stale (the cull-end swap of a rebuilt tree, a second
  update, or a remove and add in between) it re-inserts another item and leaves this one with leaf 0 and index -1
  while its true slot still lists it. Only a tree rebuild rewrites the back-pointers, and the game's later removal
  of the mesh would fault at `0x194192b`. Live: the object was a `DSMovableSkinnedMeshInstance` (the cull sub-object
  at `+0x60` has the secondary vtable `0x3d5ea88`), flags `0x5523300`.
- The guard (guard_win.h): that read faulting with the null resumes at the function's epilogue `0x1d5cc09` (no loop
  in the function; `rbx`, `rsi`, `rdi` and `xmm6` are saved before the read and reloaded there; `rsp` is unchanged
  since the prologue). Before that it mends the drawable as the game's rebuild would: the slot being walked is the
  dword at `rsp+0x90`, its leaf the qword at `rsp+0x100` (cross-checks: `rsp+0xc0` holds `r14`, `rsp+0xc8` the
  slot's low four bits; the slot's item pointer in the leaf's block, `(leaf[0] & ~3) + (slot >> 4) * 0x240 + 0x1c0
  + (slot & 15) * 8`, must be `r14 + 8`), and when all agree it writes the index (`r14+0x10`) and the leaf
  (`r14+0x8`). The mod's tick also waits (at most 4 ms) for a running cull pass to end before it moves anything.

## Deferred rep calls: what "the creation callback with no function" is

**Evidence:** Static, 2026-11-13, after a live record.

- The call site `0x22bdf18` (in `0x22bdee0`) is not an entity-creation callback. It is the dispatcher of the engine's
  "call this member function on a component's rep at the entity's next rep update": `component->CallOnRep`
  (`0x22bcf70`, 70 callers) makes a 0x58-byte node (`+0x00` dispatcher, `+0x08` next, `+0x20` delegate with a weak
  pointer to the rep at `+0x30`, `+0x48` function) and appends it, without a lock, to the entity rep's queue
  (`*(entity+0x60)`: head `+0x228`, tail `+0x230`; append `0x237a3f0`). `0x237e240(entity rep)` walks the queue, calls
  each node, and empties it; the game calls it in the entity's rep update and when an entity leaves the world.
- The nodes live in a per-frame arena (`*(image+0x7bc7df8)+0xe0`) that the frame job "ProcessEventQueues"
  (`0x23d4090`) resets every frame, whether or not the queues are empty. A node whose entity gets no rep update
  before that reset dangles: a later walk reads reused memory (a null or garbage function, a `next` that may point
  back at the node, which never ends). Live: the function read as zero, 1.7 s later as a heap address; the game
  stopped with its main thread waiting for that job.
- The art-part shader-variable setters (`0x22bdcc0`, `0x22bd420`) queue such calls ("mark the rep dirty") all the
  time, and the in-place art-parts swap announces the messages that lead there. A call made from the mod's tick
  (outside the game's update jobs) takes the queued form.
- What the mod does about it: at the end of each of its ticks it runs the partner body's queue with the game's own
  walk when the queue was empty at the start of the tick (so the nodes are that tick's and still good; live this has
  not been needed: the mod's own calls left nothing queued). The guard (guard_win.h) leaves a dangling queue: a bad
  function called from the walk, any access violation inside the walk's loop (`0x237e267..0x237e2d1`; live: a read
  of zero at `0x237e2c8`, the call through a node's payload vtable, after five bad functions) or a bad payload
  call resumes at the walk's own end `0x237e2d2` with `rbp = 0`, which empties the queue and returns.
- Whose queue, and why (live, then static): the walks that faulted were this porter's own entity's and three
  entities next to it, never the partner body's, and the mod's own calls left nothing queued. A call on a
  component's rep made while its entity waits for its update (entity `+0x88` bit 21, set when the entity is
  collected, cleared by its own job at `0x24027eb`) is appended at once, on the caller's thread, with no lock
  (`0x237a3f0`): the engine assumes that only the entity's own sequential update group touches it then. The partner
  body is a second entity of the player's kind in another group: its copy of the player's code reaches this porter's
  entities through the game's globals (one such writer: the inventory component's update `0x272a070`, through the
  global at `image+0x7be79b0`; keeping that one switched off on the body did not end the faults, so there are
  others). Two unlocked appends, or an append against the end of a walk, lose a node; its weak link then dangles
  once the arena is reset, and later writes through it land in live nodes: a function pointer zeroed, a pointer into
  a rep object where a `next` was, a payload vtable zeroed, rings.
- The fix: update groups are the sets of entities joined by update links (table at entity `+0x208`: count `+0x220`,
  entries of 0x30 bytes at `+0x228`); a parent and its children are joined by `0x23f4040(owner+0x208, other, owner,
  kind)`, which is all SetParent does for the grouping. The mod makes that call for the body with this porter as
  owner (kind 0), once per body: the two are then updated in order, never side by side. Live: the scenario that
  stopped the game about one run in six (5 of 33) ran 14 times in a row without a single guarded fault.
- Kept as tripwires (guard_win.h): any access violation in or below the walk is unwound to the walk with the game's
  unwind data, the entity lock its message path holds (`r12` between `0x237c469` and `0x237c6bc`) is given back, and
  the walk is left; a watchdog on the mod's thread sends a thread that stays in the walk to its end after 2 s
  without a tick of the game thread. Neither the unwinding nor the watchdog has been seen to act live.

## Creation callback with no function

**Evidence:** From two crash dumps (2026-11-12).

`0x22bdee0(delegate)`: if `delegate+0x10` (a weak target, object = value - 8) is set it calls the function pointer at
`delegate+0x28` (this-adjust at `+0x30`) with the target, unchecked: `call rax` at `0x22bdf18`. It is reached through
`call [rax+8]` at `0x237c5c0`, in the completion of an entity creation (`0x237c5xx` <- `0x237e2b0`), on a worker
thread while the main thread waits (`0x1a0413b` <- `0x2400eb4` <- `0x23f5f98` <- `0x23ff9c5` <- `0x237e4a3` <-
`0x358b1f5`). Twice, with a partner connected and the porter arriving at a prepper's shelter with an order's cargo,
the function pointer was null. Which creation and whose callback is unknown.

## The partner's own body, live

**Evidence:** Live, 2026-11-07.

`EntityResource_ExportedCreateEntity` (0x23806a0; the existing puppet probe's signature-checked call) **does** create
a second Sam when given the resident double's own resource (`double+58`, read with 0x2362ba0) instead of the
porter's: a new `DSPlayerAKukanEntity` (vtable 3d7de48) at the requested transform (readback exact), which also moved
exactly and was removed on request, with the porter unchanged and the game running. Unlike the parked double it
starts visible and awake (flags `0x232854453`). After parking it (SetVisible false, SetSleeping true) the double
backend took it like the resident double: shown, woken, its mover target set, the porter's animation network
borrowed, driven to the partner (memory readback equal to the partner's position), released and taken again. So
the partner can have a body that belongs to the mod, and the game's own double (private room, cutscenes) can be left
alone. Built only into experiment DLLs so far (`MOD_PUPPET_DOUBLE_RESOURCE`); the default build still borrows the
resident double. Open: one run showed only a small signal icon where the new body stood without being driven
(unexplained), switching bodies while the resident double is borrowed left the resident double standing (it must
be handed back first), and the body's lifetime across loads is untested.

Own-body mode (`puppet.double` command `own`, default build, 2026-11-07): the mod makes the body once per world,
parks it, and drives it with a second Double backend; the resident double is handed back (parked flags, resting
transform) and left to the game. Live: the body was made, taken and held exactly at the partner's position
(memory readback), with the resident double parked. **But only the body's Odradek renders, not Sam.** The made body
has 12 components where the resident double has 15: it lacks `DSFacialRigComponent` (vtable 3cf6050),
`DSCoverAndAnimModelComponent` (3cf5e80) and `DSCoverModelComponent` (3cf55d0), the visible model, and its art-parts
table is empty. On the resident double those three components have no resource pointer (+30 is 0), so the game
builds them in code, probably while it sets the double up for the private room. Finding that step (or adding the
three components another way) is what remains before the partner can use its own body. `peer` (the resident
double) stays the default.

Drawing the own body (2026-11-07, live, one copy, 90 s hang watch per variant):
- The body's `ArtPartsData` (entity+180, vtable 3cf2b18) has get-or-create accessors for the three model components:
  22b2010 (cover, cached at +60), 22b1f80 (cover+animation, +68) and 22b20a0 (facial rig, +70); each builds the
  component with the generic constructor (22b4fc0) and attaches it (2348210). Built this way they are empty (no
  model or resource pointers, unlike the double's). Cover, or cover and cover+animation: not drawn, stable. Any mask
  with the facial rig: drawn, then the game hangs within about 20 s (main thread waiting in ds.exe+1a0873b).
- The real difference: the double's `ArtPartsData` uses the porter's art-parts resource (+30 = the 52-part
  resource); a made body keeps the one-part resource of its entity resource. `ApplyArtPartsVariation` (22bc100) with
  the double's art-parts resource adds a second `ArtPartsData` from it, which builds all three model components
  properly: **the body is drawn and walks, with no hang over 90 s.** It shows stretched-polygon artifacts (long
  lines and a large flat triangle reaching away from the body) at a distance and while walking, with or without
  the borrowed animation network; standing 4 m from the camera it looked clean over 18 s (gear on its back, no
  stretched polygons).
  The per-part state bytes (+2c) equal the double's. Removing the body's original `ArtPartsData` afterwards
  (EntityComponent_ExportedRemove, 23618c0) hangs the game. `own` now uses the apply step.

The stretched polygons (2026-11-07, one run, parts switched one at a time with the research command
`puppet.cargo "part <index*2+on>"`, which calls the toggle worker 22b8fe0 only when part +2c bit 0, the enabled
request, differs): they appear while the body walks (also with no teleport, and not at distance as such) and come
from **part 20 of the porter's 52-part set**, a cable-like part whose far end is anchored to something the made body
lacks. Switching it off once after the body was shown removed the line for that run. Switching it off at
creation did not last (it was on again a few seconds after the body was shown), and enforcing it once a second while
the body was shown made the drawing much worse (very large flat polygons across the view, distant buildings gone).
Correction from two more runs: switched off once, 3 s after the body was shown, part 20 stayed off for 40 s and two
screenshots were clean; but with part 20 confirmed off from memory (+2c 0x0c) a later run still showed the long
line. The line is intermittent, so a three-screenshot search cannot pin it to one part; part 20 is at most part of
it. Not fixed. Next: detect the line from the game's state rather than screenshots (the model's bone or cable
positions), or count dark thin lines in many frames, before blaming a part.
A measured scan (fixed camera, changed pixels against a reference frame outside the porter, HUD and the partner's
path; clean frames score about 500 to 1000, frames with the line 4000 to 16000) failed for a different reason:
after switching parts 0-25 off and 0-19 back on with the toggle worker, the body drew as huge flat polygons across
the view. Switching parts back on this way corrupts the drawing, so part toggling cannot locate the line, and the
earlier one-part conclusions are void. The research command stays for reading states, not for fixes.
The artifact also appears while the body stands still (2026-11-07: a large dark flat polygon from the hand
of the standing body). `Application_sExportedContinueLastSave` called during gameplay does nothing (it works from
the title screen), so a world-change test of the own body needs the pause menu. With `own`, the one-copy regression
passes (the body driven is the made one, 0.032 m from the partner, cargo and structures both ways).

Static lead (2026-11-07): `AddComponentFromResource` (234ae90; callers: ApplyArtPartsVariation 22bc111 and 234b025)
refuses when entity+88 bit 31 is set; with its third argument true it first removes the entity's components of the
resource's component type that were built from the same resource (resource+30 equal), then builds and attaches the
new one (22b5970, 2348220). It never removes a component built from another resource, which is why a made body ends
up with two `ArtPartsData` (its own one-part one and the porter's). The game's double, made from the same entity
resource, has only the porter's, so the game removes the original somewhere else; removing it right after the
apply froze the game, and so did removing it after the body was parked and asleep (before it was shown; live,
hang within 20 s). Next: find that removal (callers of 235b930 near the double's setup: the double's class is
referenced at 26f329e, 26fb1d4 (vtable) and 2711a80, 291160c, 2922d5b, 2cc37b3 (type)), or avoid the second
component altogether (replace the original's resource before the body is activated).
Switching the original one-part `ArtPartsData`'s part off once after the body was shown made no measurable
difference (15 scored frames before and after). Frame scoring with a fixed camera is confounded after about a minute:
an idle porter sits down to rest and the camera moves. Clean measurements need the porter kept standing (input).
The double's class code does not set its model: 26f3270 is its constructor, 26fb1c0 its destructor, and the other
type references (291160c, 2922d5b, 2cc37b3) are is-this-the-double checks followed by component lookups. The
porter's art parts reach the double from outside, most likely from the private-room or outfit system that copies
the porter's look; that system is the next place to look (callers of ApplyArtPartsVariation's registration
22ba011 from scripts, and the outfit/ArtPartsVariation resources it uses).
The double's 15 components by RTTI name: ArtPartsData, DSCoverModelComponent, DSCoverAndAnimModelComponent,
DSFacialRigComponent, DSFacialRigManagerComponent, DSTalkComponent, VoiceComponent, MorphemeAnimationManager,
SkinnedModel, FixedPositionMover, NodeGraphComponent, DSPlayerAKukanConfigComponent,
DSPlayerAKukanInventoryComponent, DSBaggage2CarrierComponent, DSCustomSoundComponent. No outfit component; the
outfit system's exports (`PlayerOutfitComponent_sExportedApplyPlayerOutfit`, `...SetPlayerOutfit`,
`...ApplyPlayerOutfitPart`) and the double's own `NodeGraphComponent` script are the candidates for how its look
is set at load. A made body has the same graph component but is not dressed.
`PlayerOutfitComponent_sExportedApplyPlayerOutfit` (34ef380 -> 34ef670) and `...SetPlayerOutfit` (34ef400 -> 34efaf0)
look up a `PlayerOutfitComponent` (type 4e07de0) on the given entity and do nothing without one; the double and a
made body have none, so these cannot dress them. Remaining candidate: the double's `NodeGraphComponent` script.

## Story progress and join-at-host research

**Evidence:** Static only (2026-11-07).

Pinned build 13300582, hash as above; opened `<game dir>/ds.exe` read-only. This
pass searched `.rdata` for Episode, GameProgress, StoryProgress, ChapterManager,
MainOrder, teleport and respawn names, followed name pointers and RIP-relative
references, then disassembled the relevant `.pdata` ranges. No game ran.

Observed static chain (all addresses are RVAs):

- `CurrentEpisodeHashFact` string `0x3eb7380` has a reflection field descriptor at
  `0x4dc3cf0`, encoding offset `+0x68`. `CurrentEpisodeIndexFact` at `0x3eb7478`
  has a descriptor at `0x4dc3e78`, encoding `+0xa0`. These are **fact resource
  references**, not direct integer values.
- Registration at `0x332935c` associates `DSMissionGoalsResource_sExportedSetEpisode`
  (`0x3eb7728`) with thunk `0x335e500`, which jumps to `0x335f3a0`.
  The latter obtains `goals = *(*( *(base+0x7c0b000) + 0x28) + 0x1f0)`.
  It searches the goals' episode pointer array (signed count `+0x40`, array
  `+0x48`) for a resource UUID at resource `+8/+0x10`, computes the two x86 CRC32
  instructions' CRC32C with seed zero and no final XOR, and writes that hash
  through the fact resource at goals `+0x68`, database `*(base+0x5794720)`,
  scope UUID at `base+0x4dd9600`, using `0x1afce50`. The optional index fact at
  goals `+0xa0` is cleared to -2; reading its resource bytes as an episode number
  would be wrong. ClearEpisode (`0x335f0f0..0x335f16b`) writes hash zero and
  clears the optional index similarly.
- The integer getter `0x1afc710..0x1afc7e8` looks up the scope in database `+0x20`
  with `0x1b038f0` (32-byte rows, nonzero hash at +0, UUID +8, values pointer +24).
  It looks up a fact resource's UUID at resource `+8` in values `+0x50` with
  `0x1b037e0` (24-byte rows, nonzero hash +0, UUID +4, integer +20). Table headers
  hold row pointer +0 and capacity +12. Hashes use CRC32C(UUID) OR `0x80000000`.
  Native lookup compares the full UUID as well as the hash. Its missing-value
  fallback is resource `+0x30`; the discovery reader deliberately returns unknown
  instead of treating that resource default as current save progress.

`join::ProgressReader` follows that read path without calling the setters or
getter. It uses the hash-validated discovery Sampler's guarded copies; validates
code prefixes, module data spans, pointers, power-of-two table capacities (max
4096), unique scope/fact rows, and an episode count 1..64; then rechecks every
copied span. It matches the current hash against the episode resource array and
reports the matching array index. A missing, duplicate, unreadable, torn, changed,
zero-cleared or unmatched value returns unknown. No story memory is written.
Fake-memory tests exercise the layout and refusal paths, with failing mutants.
Repeated guarded reads cannot establish allocation lifetime or atomicity.

**Unknown:** correspondence of this resource index to the episode number shown
in the UI, live table sizes/read availability, episode transitions and a main-order
or chapter ID. The protocol progress ID therefore stays unknown. An authorized
read-only live comparison against the save's displayed episode is required before
claiming numeric episode semantics. The hash is only a discovery diagnostic, not
a main-order ID and not replicated world state.

Teleport leads: `SequenceNetworkTeleportPlayerNode` at `0x3d406c0` references
metadata `0x4b79d20`; direct references include type checks at `0x24e182b` and a
metadata getter at `0x24ef570`. `GameMovie_ExportedPlayMovieAndTeleport` at
`0x3f176b0` registers thunk `0x3634f60`, which jumps to
`0x362b550..0x362b5d0`. That path checks a global and object state, copies a
60-byte transform into a queued movie operation, sets state +0x18 and +0x60,
and calls `0x324b5a0`/`0x325bf20`. It is not established as a standalone porter
teleport. The generic Entity SetWorldTransform path described above updates the
entity and marks its subtree; it does not prove that Sam's mover/controller,
physics, streaming or respawn state is reset. NPC teleport is also not evidence
for the local player's contract. **No safe local-porter relocation path was
established.** Join-at-host therefore produces a game-thread decision and a
`JOIN would move ...; native teleport unavailable; no move performed` log only.

(Superseded for the move itself by "Moving the porter" below.)

### Moving the porter: the game's own player teleport

**Evidence:** Static, 2026-11-08, nothing called.

Pinned build 13300582, `<game dir>/ds.exe` read-only; `.rdata` names, data pointers to them, `lea r8,[name]`
script-export registrations, `.pdata` bounds and direct call/RIP references, as above. No game ran.

Routes looked at, and why they were not chosen:

- Fast travel (script)
  - Where: `DSMissionLogicCommand_sFastTravel` -> 0x33c9a10 -> 0x341f760
  - Reading: Takes one integer. Queues a request (type 8, the integer at +4) in a 32-entry queue of the game-flow
    manager at global 0x7c0d6c0. A destination id, not a position; ids for a host's arbitrary spot do not exist. Loading
    screen and facts (`Fact_FastTravelDisabled`, `IsUsingFastTravelFact`) belong to this path.
- Area change
  - Where: `DSMissionLogicCommand_sChangeArea` -> 0x33cb320
  - Reading: Same family; an area, not a position.
- Player PlaceOn (script)
  - Where: `Player_ExportedPlaceOn` -> 0x18e9b10
  - Reading: `ret`: a stub in retail.
- Spawn locator (debug)
  - Where: `DSMissionLogicCommand_sDebugSetPlayerSpawnLocatorUUID` -> 0x18e9b10
  - Reading: Stub.
- Sequence restore
  - Where: `DSPlayerSystem_sExportedPop/PushWorldTransform` -> 0x26e9940 / 0x26e9a60
  - Reading: Push saves the porter's transform into the player system (global 0x7be7980, +0x202c0, flag +0x206d0 bit 0);
    Pop needs a pushed transform and porter byte +0x678 == 0, then writes it raw (0x22dff80) and sends
    `MsgEntityTeleported` itself. Only returns to a saved spot.
- Movie and teleport
  - Where: `GameMovie_ExportedPlayMovieAndTeleport` -> 0x362b550
  - Reading: Queues a 60-byte transform behind a movie; needs a movie resource.
- FloatAndMovePlayer
  - Where: `DSPlayerSystem_sExportedFloatAndMovePlayer` -> 0x26e8cd0
  - Reading: Posts a message (vtable 0x3d6f5c8) with a 16-byte float vector and four floats to the dispatcher at
    0x7bbb8c0; meaning unknown.
- Voidout return
  - Where: `DSPlayerSystem_sExportedSetHighPrioReturnTransformAfterAnnihilationAttack` -> 0x26e7360
  - Reading: Sets where a voidout returns the porter; needs a voidout.
- Raw transform
  - Where: `Entity_ExportedSetWorldTransform` (0x2361ea0 -> 0x22dff80)
  - Reading: Writes the transform only; no teleport message, so no physics or mover reset.

**Chosen: PlayerGame's teleport virtual.** The world map's developer callbacks are a table at 0x4e7f0e0 (name,
signature, function): `FastTravelToCrosshair` -> 0x3663ea0 -> 0x3668a10, `FastTravelToMarker` -> 0x3668b20.
0x3668a10 returns false unless global byte 0x7c26e3c is set (a developer switch; off in retail), gets the local
Player through the manager at 0x7bc7568 (type 0x4b1acd0), copies its entity's 60-byte transform (entity+c8..+103),
replaces the position with the map cursor's three floats (cursor object +0x100, +0x80/+0x84/+0x88, widened to
double), and calls `player->vtable[+0xa8](player, &transform, 2, 0)`. No fade, no loading screen, no other check.

- Player class vtables (slot 0 is the type getter): `Player` 0x3d0f1c0 (getter 0x23c6120), `PlayerGame`
  0x3d5c860 (getter 0x262b920). Slot +0xa8: Player 0x23c6940 (entity teleport, mode != 0 -> placement flag),
  PlayerGame **0x2634f00**.
- 0x2634f00 (player, const WorldTransform*, int mode): returns if `player+0x70` (the entity) is null; sends
  `MsgDismount` (message vtable 0x3d03e48, type 0x4b07fe0) to the entity through 0x235c990; mode < 0 does
  nothing more; mode 0 or 1 calls the entity teleport with placement = (mode == 1) and sets dword player+0x16c = 0;
  mode 2 calls it with placement on and sets player+0x16c = 1. What reads player+0x16c is unknown.
- Entity teleport **0x235a010** (entity, const WorldTransform*, bool place, bool): with `place`, the transform goes
  through entity vtable slot +0x20 first. Then the rotation is re-orthonormalised (0x19c38d0), the transform written
  to entity+c8 under the entity lock at +0x288, flag bit 0 set at +0x88, and `MsgEntityTeleported` (message vtable
  0x3d03c68, type 0x4b03960) delivered to the entity's physics representation (entity+0x60, via 0x2376490 and the
  physics world at 0x7bc7df8) and to its message handlers (entity+0x2b0, 0x237c430). `Entity_ExportedPlaceOnWorldTransform`
  (0x2361c00) is the same call with the last argument zero. The Entity handler 0x2357520 (which sends
  `MsgEntityRepTeleported` and marks the subtree changed through 0x235bf60) is the kind of reset this message
  triggers: previous transform saved at +0x108, children walked, physics bodies moved.
- `DSPlayerEntity` vtable 0x3d7d0d8 (getter 0x2711b40), slot +0x20 **0x3737930**: ground placement. It casts a
  ray from 2 m above the target to 2 m below (constants 0x3bb8360 / 0x3d19e20, z up) in the physics world at
  0x578c140, up to 5 hits, ignoring the porter's own entity tree (it walks to the root through +0x70), and puts
  the porter on the hit. With no hit the target is used as given (branch at 0x3737ad2).
- Thread: the map callback runs in the game's menu update on the main thread; the mod calls from its verified
  game-thread callback. The entity write takes the entity lock; nothing here waits.
- Streaming: nothing in this path loads the world. Decima streams around the camera/porter on later frames, so at
  600 m the ground's collision may not be loaded yet when the porter arrives; whether he then falls, is held, or is
  caught by the game's fall recovery is **unknown**. The ground probe only reaches 2 m.
- Cargo and orders: the move carries the entity tree (carried cargo is attached to the porter); fast-travel facts
  are not consulted, because this is not fast travel. Whether a story order that forbids fast travel misbehaves
  after a move is unknown; the live check uses an ordinary early save.

`join::Mover` (join_move `native`) calls 0x2634f00 with mode 2 and the porter's own rotation, as the map callback
does, once per session, only in normal gameplay, on foot (`vehicle::Reader`), with a target inside a sanity box,
after checking the three code prefixes (40 bytes each, unique in the code), the call from 0x2634f7f to 0x235a010,
both vtables' type getters and slots, and the live objects' vtables. It reads the porter back (same player and
entity, within 5 m of the target) and checks again 3 s later that he has not dropped more than 5 m. It never retries.

## Dressing the own body: the engine's model swap

**Evidence:** Static, 2026-11-07, nothing called.

Read from `<game dir>/ds.exe` with the PE and name-reference method (objdump, `.pdata` bounds, rel32 call and
RIP-relative scans, Decima type descriptors). Answers to the four questions about the own body's drawing, in order.

**Where a made body's art parts come from.** The entity initialiser 234f3e0 builds one component per component
resource in the entity resource (generic constructor 22b4fc0, attach 2348220) and caches the first `Model` at
entity+b8 and the `ArtPartsData` (type 4adfe00) at entity+180 (234fb34; a default one at 234fe24 when there is none).
So a body made from `ds_player_akukan_entity` wears that resource's own one-part `ArtPartsDataResource`. The double
wears the 52-part one, so the game changes the double after it is made.

**The engine's model swap, SetModel 235e010** `(Entity*, ModelResource*, float blend)`, not virtual, 13 game callers.
`ModelResource` (type 4b13080, size 0x58) has `ArtPartsDataResource` at +30, `ModelPartResources` +20, `Helpers` +40.
Every component keeps its resource at +30 and its owner at +48. The sequence:
1. build the new model component from the resource (22b4fc0, with the resource's virtual +20/+28 type getters);
2. take the entity lock (entity+288; 3b3a578 try, then 3b3a588);
3. if entity+180 is set: calls that read as taking the entity out of its world lists (2376490 on entity+60's +208
   and 23d4660 on the global 7bc7df8; 237c430 on entity+2b0; names unknown), then remove the old `ArtPartsData`
   (235b930) and clear +180;
4. if the entity is active (flags +88 bit 14) call its virtual +f0 with 0; unregister the old model (237bdf0 on +2b0);
5. store and attach the new model (+b8, 2348220); if `ModelResource+30` is set, build an `ArtPartsData` from it
   (22b5970), attach it, cache it at +180 and send two messages (235c990, message types 3d03bc0 and 3d03f00);
6. 2360400(entity); with blend > 0 the new model takes the old pose (model virtual +c8); model virtual +60;
7. virtual +f0 with 1 when it was active; register again (236e260, 2376490, 237c430); 235bf60 (transform changed);
8. release the lock, then remove the old model component (235b930).

Game code calls it the way the mod would: 2cfb570 checks a resource is a `ModelResource` (type 4b13080), compares it
with the owner's model resource (owner+b8, +30) and, if they differ, calls `235e010(owner, resource, 0.0)`.

**Why removing the one-part `ArtPartsData` hangs.** `EntityComponent_ExportedRemove` (23618c0) is a jump to
235b930(owner, component), the same removal SetModel uses, but without steps 2-4 and 7: the entity stays in its world
lists with the removed component still cached at +180. The hang site 1a0873b is in 1a086a0, the job system's counter
wait: it spins (pause, then a yield 1a04200 after 50 rounds) running other jobs (1a07fa0) until a job counter reaches
zero. The other addresses on the hung main thread fit that: 363ef34 is the return from 1cd4890 (global 578c148) in the
large per-frame function 363eb40, and 3649124 follows a release of a job handle (refcount +28, then 1a08060) in
3649060. Reading, UNVERIFIED: a frame job still uses the removed component (or the stale +180) and never finishes, so
the main thread waits forever. The engine's own removal of a primary `ArtPartsData` is SetModel.
`AddComponentFromResource` (234ae90) in replace mode also uses the plain 235b930. That removal is used only for
same-resource variation components, which are not at +180.

**Who dresses the resident double.** Not found in this pass; found on 2026-11-08 (next section: the porter's
`DSPlayerStreamingControlComponent` with the in-place replacement 235d320). `ApplyArtPartsVariation` (22bc100) has no direct callers (script
only); the art-parts apply (22bae20) is called from 22bb6c0, 32e1730 and the porter's update 2cc2ea0 (a component of
type 4ae3af0 on the porter). None of the six code references to the double's type (2711a83, 29115fc/291160f,
2922d49/2922d5e, 2cc37a3/2cc37b6) dresses it. Of SetModel's 13 callers, 2cb7f10 is the cargo manager (entities with a
pending-model byte at +33c), 2bd54d0 sets a model right after initialising an entity (234f3e0), and 37b7490, 2cfb570 and
2e38130 set the model of a component's owner (component+48). The rest were not read. The porter's
`DSPlayerStreamingControlComponent` (vtable 3d815d8, resource type 4bd0560: `DefaultBodyModelResource` +20,
`DefaultShoesModelResource` +28, `DefaultArtPartsVariations` +30, `Variants` +48 of `DSPlayerBodyVariant` (type
4bd03e0: `SkinnedModelResource` +38, `BootsSkinnedModelResource` +40, `ArtPartsVariations` +48, `ShoesArtPartsVariation`
+58)) is the porter's body-model switch and the best candidate for also dressing the double. Whether it does is
unknown. The mod can replay the result without finding the caller. The double's own model component (double+b8)
holds the `ModelResource` it was given, so SetModel with that resource should rebuild the made body like the double.

**Part 20.** Part names are not in the executable. The art-parts resource's name map (`ModelNameHandleMap`, resource
+e0, 12-byte entries {used, CRC32C name hash, part index}, capacity at +ec) maps names to indices. The reverse lookup
is 22b6a00(resource, index) -> hash, and 22b69b0 is the forward lookup used by `EnableModelPartFromHash` (22b5090).
Part 20's name, and what it is anchored to, are unknown. Mask 0x40 logs its hash; match it against CRC32C of the
archive's part names.

**A body built dressed (question 4).** SetModel is that path: called right after `EntityResource_ExportedCreateEntity`
with the double's `ModelResource`, the body would get the double's model and one `ArtPartsData` built from its 52-part
resource, with the one-part one removed the engine's way. A different entity resource is not needed.

Research mask bits (`puppet.double` command `own<hex> <stamp>`, one or two lowercase hex digits; default `own` = 8
is unchanged). The body is made once per world, so send the command before the first `own` of a game process.
Host-tested in `double_test.cpp` (`modelSwap`, `bodyReport`, `ownCommand`). Mutants that must fail:
`MUTANT_OWNBODY_{OWN_PARSE,MODEL_OWNER,MODEL_EXACT,DRESSED_COUNT,APPLY_ALWAYS}`.
- `0x10`, ranked first: SetModel(body, double's `ModelResource`, 0) before parking, only when the double's model is
  its own and its `ModelResource+30` is exactly the double's art-parts resource. Success leaves one `ArtPartsData` of
  the body's own at +180, built from the 52-part resource (checked by reading).
- `0x20`: the same swap without the exact condition (the model must still build some art parts), then the variation
  apply only if the body is still not dressed like the double. The apply is never repeated with the same resource:
  its replace mode would remove the swap's component with the plain removal.
- `0x40`, read-only: after dressing, one log row per component of the made body and the resident double (vtable as an
  image offset, owner, resource), the primary `ArtPartsData`, each `ArtPartsData`'s part count and part 20's state
  byte and name hash. Combine it with the other bits (`50`, `60`, `48`).

## Who dresses the resident double: the porter's streaming control

**Evidence:** Static, 2026-11-08, not called yet.

Live facts this starts from (2026-11-08): the resident double has exactly one `ArtPartsData` (vtable 3cf2b18), whose
resource has 52 parts (part 20 state 0xf, name hash 0x5acbbf14), but its own model's `ModelResource` (component vtable
3d0adb8) builds a different, one-part art-parts resource. So the game replaces the double's primary `ArtPartsData` in
place after the double is made. With mask 0x60, SetModel ran safely but also left two `ArtPartsData` (the model builds
the one-part one, then the apply adds the 52-part one).

Read from `<game dir>/ds.exe` with the PE and name-reference method (full objdump, `.pdata` bounds, rel32 call index,
Decima type descriptors and their names at descriptor+0x40).

**The only code that rebuilds an entity's primary `ArtPartsData` from a resource in place** is 235d320
`(Entity*, ArtPartsDataResource*, bool force)`. The builder of an `ArtPartsData` from a resource, 22b5970, has six
callers: the entity initialiser 234f3e0, SetModel 235e010, `AddComponentFromResource` 234ae90, a variation-group
builder 2353a33 (not +180), a message handler 2352700 (attach only, not +180) and 235d320. 235d320, in order:
1. returns at once when entity+180 is set, its resource (+30) is the given one and `force` is false;
2. announces `MsgArtPartsWillChange` (message vtable 3d03f18, type 4b0ae60) to the scene (2376490 on entity+60 +208,
   then 23d4660 on global 7bc7df8) and to the entity's own listeners (237c430 on entity+2b0), as SetModel step 3 does;
3. under the entity lock (entity+288; skipped while the byte at 7bc4e7c is set, which 36448b0 clears after the
   frame's scene jobs): **22b4310(old ArtPartsData)**, then the plain removal 235b930, then clears +180;
4. builds the new one (22b5970), attaches it (2348220), caches it at +180;
5. announces `MsgModelPartsChanged` (3d03bc0, type 4b03f60) and `MsgArtPartsChanged` (3d03f00, type 4b0ada0) with the
   new component, the same two messages SetModel sends (its 235c990 calls).
It does not deactivate the entity, unregister or replace the model, or mark the transform changed (SetModel's steps 4,
6 and 7). 22b4310 is the step a plain `EntityComponent_ExportedRemove` lacks: for the entity's model (owner+b8) it opens
an update (2391620(model, 1)), takes every part of the old `ArtPartsData` off the model (each part's mesh from part+20
+38 +48, or the resource's +20 +48 for an empty slot: 23948f0(model, mesh), or 23948a0 when there is none; parts whose
virtual +60 is non-zero are skipped) and closes the update (23966a0). Reading, UNVERIFIED: the hang after removing the
one-part `ArtPartsData` came from the model still holding parts of a component that no longer exists.

**The caller.** 235d320 has exactly three call sites, all in 27caae0 (chunk 27cae90), the update of
`DSPlayerStreamingControlComponent` (type 4bcf890, size 0xb0; the porter keeps it at porter+54f8, filled at 271fc90 by
the component lookup 22b2a60, and the porter's update calls it at 26d64aa). It is a small state machine on
component+70:
- state 0: when the wanted body variant (component+76; 8 means "ask" 298d7e0) differs from the current one (+74), it
  picks `Variants[n]` of its resource (component+30, `DSPlayerStreamingControlComponentResource` 4bd0560, array
  data at resource+50) into the reference at +80 and asks the streaming manager (global 7ae90e0, virtuals +28 and +38)
  to load it; state 1;
- state 1: waits for the loaded flag (+a1 bit 0), then state 2;
- state 2 (27cae74): with the loaded `DSPlayerBodyVariant` (type 4bd03e0: `SkinnedModelResource` +38,
  `BootsSkinnedModelResource` +40, `ShoesArtPartsVariation` +58, `ReflectShoesArtPartsVariation` +60):
  `235d320(porter, variant+38 -> +30, true)`, then **`235d320(resident double, variant+38 -> +30, true)`**, then
  `235d320(owner of the component at (porter+54c8)+4d88, variant+40 -> +30, true)` (the boots) and stores +58/+60
  in that component; it tells a manager at global 7bf6e78 (name unknown; 2dcdae0, 2dcd360, 2dcd770 read entity+180's
  resource) about the old and new resources of the porter only, releases the previous variant and keeps the new one
  at +78; state 3 with a 1.0 timer at +98;
- state 3: counts the timer down and returns to 0.
The second entity is `269c560(global 7be79b0)`: the global's reference at +30, minus 0x20 (a reference points at
entity+20). Read statically as the resident double, three ways: 273bb10, which 2757d40 calls with it, uses its
resource's array at +118/+120, where `DSPlayerAKukanEntityResource` (4bca0e0) keeps `SentenceResourceContainers`;
273bb10 locks entity+790, inside the 0x7a0-byte `DSPlayerAKukanEntity`; and 26c7760 skips its work while that
entity's flags (reference+68 = entity+88) have bit 8, sleeping, set, as the parked double does. The global is the
object `DSPlayerEntity_sExportedHasBaggage` also reads (above). No writer of the global's +30 reference was found by the
direct-access scan. The 0x40 report now logs `BODY report streaming double <address> (the double)` when this entity is
the double the mod found, which settles it live.
So the game dresses its double exactly like the porter, whenever the porter's body variant streams in (at load and
at every outfit variant change), and a body the mod makes is not on that list.

**Replaying it: research mask bit 0x80** (`puppet.double` command `own80 <stamp>`, or `ownc0 <stamp>` with the
report). After the body is made and before it is parked, the mod reads the resident double's primary `ArtPartsData`
resource and calls `235d320(body, that resource, true)` once, the game's own sequence. Refused, with nothing called,
unless the body has exactly one `ArtPartsData` of its own and it is the primary one, the double's primary one is its
own, and the body does not wear that resource already; refused too when the function's first 48 bytes differ. Success
is checked by reading: the body then has one `ArtPartsData`, cached at +180, built from the double's resource. 0x80
runs alone: with it, bits 1, 2, 8, 0x10 and 0x20 are ignored (0x40 still reports). Host test `inPlaceSwap` in
`double_test.cpp`; mutants that must fail: `MUTANT_OWNBODY_INPLACE_{SINGLE,RESOURCE,SAME}` (accept a body with a second
`ArtPartsData`, take the art parts the double's model builds instead of those it wears, repeat on a dressed body) and
`MUTANT_OWNBODY_STREAMING_REF` (the report's reading of the global without the 0x20 adjustment).
Not replayed: the boots entity and the 7bf6e78 manager calls, which the game makes for the porter only. Unknown: whether
the made body's cover, cover+animation and facial-rig components appear after this swap (the apply built them; the
attach here is the same 2348220), and whether a later outfit change should be replayed on the body too.

**What the hang at 1a0873b waits for.** 1a086a0 is the job system's wait for a counter to reach zero (it runs other
jobs, 1a07fa0, while it waits). On the hung main thread it is called from 1cd4890, whose profiling label is the string
`RenderSystem::FinishDraw` (3c02398): it waits on the counter at (render system, global 578c148)+e0 -> +5ba280, with
the job system at 577b780. That counter is raised when 36448b0 submits the frame's jobs (1a06860 with the counter) and
lowered by them (lock xadd -1). So the main thread waits for the frame's draw jobs, and one of them never finished.
Which job, and why, is unknown; a draw job touching the parts of the removed `ArtPartsData` fits the 22b4310 reading
above.

## Vehicles

### Riding

**Evidence:** Live, 2026-11-08; Episode 3 save, a truck in the Lake Knot garage.

The static ride-component path below is **refuted** for driving a truck: the seated porter has no
`DSRideVehicleMovementComponent` at all. What changes instead (read from the process, on foot vs seated):

| Field | On foot | Seated in the truck |
|---|---|---|
| porter `+0x70` (parent entity) | null | the `DSVehicleTruck` |
| vehicle `+0x78` (first child; siblings at `+0x80`) | not the porter | the porter |
| `DSPlayerMover` (porter `+0xb0`) `+0x880` / `+0x898` | not the truck | truck `+0x20` |
| `DSPlayerPadOperatorComponent` `+0x58` / `+0x60` | not the truck | the truck |
| `DSPlayerParamComponent` `+0xad8` | not the truck | truck `+0x20` |

Vehicle `+0x4c4` read 2 on all three trucks and 3 on the motorbike, as the constructors write. The seated porter's
world position follows the truck (it is a child); porter minus truck was (-0.80, -0.44, +1.95), z up. `vehicle.cpp`
now reads riding as: the porter's parent is a type-checked bike, truck or speed car, its kind field agrees, and its
child list contains the porter. Presence carries the vehicle block (kind, offset from the rider, yaw/pitch/roll);
two copies live: the receiver logged kind 2, a 2.1 m offset and the truck's 15 degree pitch on the exit ramp.

### The partner's vehicle

**Evidence:** Live, 2026-11-08.

`ride.cpp` makes a display vehicle with the pooled creator wrapper `0x2f532c0(pool, &word, &WorldTransform, float)`
(word: unit type 2 truck / 3 motorbike in the low four bits, variant 0; float 0), from a mod-owned pool laid out like
the game's (`0x2f5af30`: entities `+0`, sources `+0x20`, four `0x50` records at `+0x40` built with `0x2f51e90`), and
removes it with `0x2b7b9e0(pool, entity)`. The resource comes from the vehicle unit table (below), so no vehicle needs
to be nearby. Each tick it calls `0x2f801b0(VehicleMover, &WorldTransform)` (mode 1) on the vehicle's own
`VehicleMover` (found among its components). Live, one copy: a truck and the reverse trike were drawn and followed
an 8 m lead target; changing kind removed one and made the other; removal left nothing; no fault recorded. With the
stand-in partner riding a bike, the bike appeared under it, stayed parked when it got off, and Sam standing beside it
was offered no prompt (no "Use Vehicle"); the vehicle was removed when the partner left. The created entity's
`+0x560` read `0x08114002` (the creator's `0x08004000` bits set).

Resolved live (read-only): `*(0x7bfecc0)` -> `+0x38` `DSVehicleTruckGameActorUnit`, `+0x40`
`DSVehicleMotorbikeGameActorUnit`; unit `+0x80` -> `...GameActorUnitResource`; its `+0x38` reference -> `*ref` ->
`+0x20` = `GameActorSpecificData`; its `+0x38` = `DSVehicleTruckResource` / `DSVehicleMotorbikeResource`. The
reference's loaded flag is bit 59 of the referenced object's `+8` (resolver `0x1dde990`).

The partner's body on the vehicle: setting `Is_Vehicle`, `Vehicle_Type`, `Is_Actions` and `Is_Landed` on the body's
manager left it standing (live, twice). Two changes from "Vehicle animation entry" below made it sit (live, the stand-in
on a bike: legs bent, hands on the handlebars; standing again after getting off): the handles are resolved while the
manager resource's `+0xd8` points at the definition of the instance the body runs (`*(manager+0xa0)+0x38`, restored at
once), and on getting on `Action_Rewind`, `Action_Rewind_NoInter` and `Is_Force_Upper_Reset` are pulsed once for 0.1 s
with `AnimationManager_ExportedTriggerBoolAnimationVariable` (`0x2397310`), with `Vehicle_Seat` 0.

### Static ride-component path

**Evidence:** Static, 2026-11-07; refuted live for the truck, kept for reference.

Scope: the pinned build/hash at the top of this file, opened read-only. The old
37-match vehicle type-check window remains rejected: it is common Decima ancestry
code, not a unique riding signature. This pass instead followed the exact export
name references, `.pdata` ranges, compound descriptors and slot-zero type getters,
then independently disassembled the relevant functions. Reproduce focused reads with
`x86_64-w64-mingw32-objdump -d -M intel --start-address=<base+RVA> --stop-address=<base+end RVA> "<game dir>/ds.exe"`.
Addresses below are RVAs, with image base `0x140000000`. No bytes, resources or
other game content are distributed here.

### Entity and resource identities

The compound-descriptor method is the same as for the own body above: standalone
name pointer at descriptor `+0x40`, kind 4 header, base descriptors at `+0x60`.
Sizes and inheritance are metadata evidence, not a live allocation inventory.

| Class | Descriptor | Size | Base | Primary table / slot-zero type getter |
|---|---:|---:|---|---|
| `VehicleEntity` | `0x4ca59a0` | `0xbe0` | `Entity` | `0x3e25580` / `0x2f6bda0` |
| `DSVehicleMotorbike` | `0x4ca65a0` | `0xdb0` | `VehicleEntity` | `0x3e25db8` / `0x2f6bb60` |
| `DSVehicleTruck` | `0x4ca6d60` | `0x1120` | `VehicleEntity` | `0x3e26790` / `0x2f6bcb0` |
| `DSVehicleSpeedCar` | `0x4ca7660` | `0xd20` | `VehicleEntity` | `0x3e274d8` / `0x2f6bc10` |
| `DSRideVehicleMovementComponent` | `0x4c6b160` | `0x330` | `DSMoverSupportComponent` | `0x3dfe930` / `0x2dbbe70` |
| `VehicleMover` | `0x4ca7ed0` | `0x170` | `PhysicsMover` | `0x3e28010` / `0x2f6be60` |

The getters are `lea rax,[rip+descriptor]; ret`, not engine calls made by the
provider. `DSPlayerEntity` is checked too: table `0x3d7d0d8`, getter `0x2711b40`,
descriptor `0x4bc6e00`. Constructors independently select the bike/truck tables
at `0x2f61b9c` / `0x2f62470` and write vehicle `+0x4c4 = 3` / `2` at
`0x2f61cfc` / `0x2f62571`. The speed car constructor writes 1 at `0x2f62201`.
The provider supports bike/truck only; base vehicles, speed cars and subclasses
with other tables are **unsupported**, never silently treated as a bike.

| Resource | Descriptor / size | Base | Primary table / getter | Entity selector (slot `+0x68`) |
|---|---|---|---|---|
| `VehicleEntityResource` | `0x4ca5ca0` / `0x280` | `EntityResource` | not needed by the provider | not used |
| `DSVehicleMotorbikeResource` | `0x4ca6420` / `0x330` | `VehicleEntityResource` | `0x3e246b8` / `0x2f5dba0` | `0x2f5dbb0` loads `0x4ca3508`, whose file pointer is the motorbike descriptor |
| `DSVehicleTruckResource` | `0x4ca6be0` / `0x310` | `VehicleEntityResource` | `0x3e266b8` / `0x2f6bd30` | `0x2f6b050` loads `0x4ca1568`, whose file pointer is the truck descriptor |
| `VehicleMoverResource` | `0x4ca7e10` / `0x58` | `PhysicsMoverResource` | not needed by the provider | not used |
| `DSRideVehicleMovementComponentResource` | `0x4c6ac00` / `0x58` | `DSMoverSupportComponentResource` | not needed by the provider | not used |

`VehicleEntityResource` has static `TopSpeed` at resource `+0x11c`, battery at
`+0x130`, and inherited `EntityComponentResources` at `+0x90`; these are resource
settings, **not instantaneous vehicle speed**. The motorbike resource names
front-left, front-right and back wheels at `+0x2e8/+0x2ec/+0x2f0`. This is a lead
for the reverse trike, not proof of a particular loaded variant. No separate
compound descriptor exactly named `Vehicle`, `Bike`, `Motorbike`, `Truck`,
`Trike` or `Ride` was found by this method; do not infer extra classes from the
earlier `Vehicle` string alone. Resource instances/variants loaded by a later
save remain unknown.

### Porter -> ride component -> vehicle and seat

The local root stays the reviewed manager -> selected Player -> `Player+0x70`
entity chain. Entity components have count at `+0x90` and pointer array at
`+0x98`. Static callers at `0x2af2b44..0x2af2b64` and
`0x2b5f48f..0x2b5f4ab` ask the component lookup `0x22b2a60` for the
`DSRideVehicleMovementComponent` descriptor. `0x22b2a60` looks up the associated
sorted type IDs and returns the component pointer; the provider instead walks
the bounded pointer array and checks the exact table/getter pair.

The following are observed machine operations; riding semantics still require
the live action sequence below:

- Component `+0x48`: Owner entity; `0x2dbbedc` uses it to read the porter's transform. Require it to equal the local
  porter.
- Component byte `+0x60`, bit 0: Active predicate `0x29aa8c0`; `0x2dbbe90` compares that predicate with requested
  activation. `0x2dae6b0` checks/changes the owner's active mover at entity `+0xb0`, then updates the bit. Require
  active bit and `entity+0xb0 == component` to agree.
- Component `+0x318`: Pointer to seat/ride state. Activation `0x2dc2696` reads it and `state+0xa68`. Exact state class
  and how this pointer is assigned remain unknown.
- State `+0xa68`: Vehicle reference, stored as vehicle primary address **plus `0x20`**. `0x2dc26a3..0x2dc26e4` converts
  it to/from the primary address and stores the reference in component `+0xe0`. The provider requires both references to
  agree and subtracts `0x20` once.
- State dword `+0`: Helper/seat selector: `0x2dc2706`, dispatch `0x2dc2761..0x2dc279b`; also `0x2dc27b7` and
  `0x2dc27da`. Selector 0 chooses `HLP_Driver`; 1..4 choose `HLP_Enemy_3`, `HLP_Enemy`, `HLP_Enemy_4`, `HLP_Enemy_2`
  respectively (`0x2dc8520` and its string initialization). Reading: driver vs numbered passenger helpers; physical seat
  positions and local passenger support unknown. Other values stay unknown.
- Vehicle `+0xc8` / `+0xe0`: Inherited Entity world position (3 f64) / rotation (9 f32). The common entity factory
  itself copies the 60-byte world transform to these offsets at `0x23739b6..0x23739eb`. This is the vehicle transform,
  not the seated porter's transform or a bone.

The generic `Entity_ExportedIsMounted` is a different predicate: registration
at `0x2332e31..0x2332e59` points at `0x2362cf0`, which calls `0x2381780`.
That function checks for `MounterComponent` (`0x4b40da0`) through the entity's
component list. Its `+0x50` references `MountableComponent` (`0x4b409f0`), whose
owner is `+0x48`; reflection also names its `Mounter` at `+0x58`. This generic
mount path has not been established as the DS bike path, so the provider does
not substitute it when the DS ride component is absent.

`VehicleEntity_sExportedIsDriving` registration `0x2f5e337..0x2f5e35f` selects
wrapper `0x2fa68c0` -> implementation `0x2fa7450..0x2fa7514`:
mode true returns `vehicle+0x4cc` not in {0,5,6}; mode false requires
`+0x63c != 0`, `+0x528 != null`, and `+0x4cc == 2`. This says nothing about
**which porter** occupies the vehicle. In particular, `+0x528` is not a proven
driver entity pointer: `0x2f66450` reads its `+8` as float control input. The
provider neither calls this export nor equates its result with local riding.

### Speed, creation and parking/driving proposal

The existing Entity velocity path (`0x234c180`, mover `+0xb0`, virtual `+0xc8`,
fallback model `+0xb8` / virtual `+0x130`) still requires engine calls; a stable
vehicle-physics velocity storage offset was **not established**. The read-only
provider therefore reports a separately marked finite-difference speed from
successive vehicle positions and monotonic sample times, including vertical
motion. First sample, identity/seat change, unavailable reads, 10 ms minimum /
500 ms maximum interval, clock reversal, and discontinuities above 200 world
units/s invalidate the estimate. It is never clamped to the 20 m/s walking
provider limit or substituted with resource `TopSpeed`.

Static creation route: both concrete vehicle-resource tables have factory slot
`+0x80 = 0x2366570`, which jumps to `0x2373940`. At `0x2373973` that factory
calls the resource's entity selector (`+0x68`), allocates through `0x1a8eee0`,
sets the transform, and initializes using the supplied resource. The existing
script creator `EntityResource_ExportedCreateEntity` (`0x23806a0`) forwards to
`0x2374400`, which calls precisely this resource factory. Thus a **correctly
loaded and retained concrete vehicle resource reaches the matching vehicle
allocation path through the same creator as the own body**. This is static
dispatch evidence, not a successful or approved spawn: activation dependencies,
physics/world registration, save/game-actor ownership, resource lifetime and
cleanup remain unknown. Nothing was created or removed in this pass.

Vehicles have a `VehicleMover : PhysicsMover`, not the double's
`FixedPositionMover`. As corroboration, the game's vehicle-creation path
`0x2f534e0..0x2f5360e` looks up `VehicleMover` on a created vehicle at
`0x2f53570`, sets mover dword `+0x128 = 2` at `0x2f53598`, then adds it to the
world. The mover constructor `0x2f5da60..0x2f5da99` starts this mode at 0.
A further static trace identifies its transform-playback path:

- Set a target transform: `0x2f801b0..0x2f801f5`: takes mover in RCX and a 60-byte world transform in RDX, sets dword
  `+0x128 = 1`, copies position to `+0x130..+0x147` and rotation to `+0x148..+0x16b`.
- Update transform: Primary mover table slot `+0x130` points at `0x2f899d0`. Mode 0 tail-calls normal PhysicsMover path
  `0x23b7060`; mode 1 tail-calls `0x22e97f0(mover, mover+0x130)`; other modes, including 2, return without this update.
- Apply target to owner: `0x22e97f0..0x22e98ef`: compares the full pose with owner `*(mover+0x48)`, locks owner
  `+0x288`, writes position at `+0xc8` and rotation at `+0xe0`, marks owner flag bit 0, and unlocks.
- Existing native caller: `0x2fa5a1f..0x2fa5a2d` loads `vehicle+0xb0`, passes `vehicle+0x8f8` as the transform, and
  calls `0x2f801b0`. This independently connects the setter to the vehicle's active mover, not an assumed component
  offset.

**Inference:** mode 1 supplies a candidate for parking at a fixed world pose
or playing back successive partner transforms, analogous to the own body's
mover target, with a different layout and setter. Mode 2 suppresses this
transform callback only; its complete purpose and effect on simulation are
unknown, so it is not a proven parking flag. `VehicleMover` velocity slot
`+0xc8` is `0x23b3c90`, which obtains a physics-related object through the
owner and calls its virtual `+0x130`; it does not expose a direct velocity
storage field for read-only copying.

A future partner experiment would first inventory the occupied vehicle's
resource and mover read-only; then, separately authorized, create from a retained
vehicle resource, prove ownership/removal, and test a stationary mode-1 target
with independent entity **and physics-body** readbacks before attempting moving
playback. This is still not a complete park/drive contract. Neither writing the
double's mover layout into a VehicleMover nor driving via guessed input offsets
is justified. Passenger attachment/animation, wheel animation, collision,
steering, and preventing the vehicle's own simulation from fighting playback
remain open. No vehicle write API or config option is added.

### Provider and live evidence still needed

`vehicle.cpp` uses the hash/signature-validated `discovery::Sampler`, exact
loaded table/getter bytes, local-human/owner checks, a maximum of 256 components,
unique ride-component membership, matching activation and vehicle references,
finite proper world rotation, and post-copy dependency/selection rechecks. A
missing/unsupported component or vehicle yields unavailable, never a fabricated
on-foot result. Inactive components do not dereference cached vehicle/seat
references. This is bounded guarded copying; stable freed memory or ABA reuse
can still evade it. All interpretations remain provisional, even on available
rows. It does not alter the presence wire or partner body.

Host fake-memory oracles and independent mutants are in `vehicle_test.cpp` and
`test_vehicle_mutants.py` (`make -C mod vehicle-test`, also in `make test`).
They establish guard behavior only, not that this save contains a bike, that
mounting uses this component in the pinned runtime, or that passenger selectors
are available to the player.

The stamp-guarded `puppet.vehicle` commands and exact 30-second stand/mount/ride/
brake/dismount sequence are documented in `mod/README.md`, "Live test commands".
One copy is sufficient. Record the process's `VEHICLE` rows (`t_us`, riding,
kind, seat, vehicle address, full transform, speed and refusal reason) and
independent read-only memory/action evidence. Expected: on foot -> bike driver
at rest -> moving bike with positive derived speed -> on foot. Transitions may
briefly be unavailable; sustained refusal or a mismatch with the observed
vehicle refutes the candidate. Repeat for a truck and passenger seat; resource
variants, reload/death, despawn/address reuse and scene changes need separate
validation. No such live experiment ran for this provider.

## Map markers

**Evidence:** Static, 2026-11-08, nothing called.

Method as above: name strings in `.rdata`, their absolute pointers in reflection tables, RIP-relative references, `.pdata`
bounds, direct `call` cross-references. Throwaway scripts only.

- The names a search would try first are dead ends. `SetPlayerPlacedMarker` and `ClearPlayerPlacedMarker` are script
  bindings of a map class (`FastTravelToCrosshair`, `SwitchToLowerFloor`...) whose implementation is `jmp 0x18e9b10`, the
  retail `ret` stub. `AddUserMarker`, `RemoveUserMarker`, `RemoveAllUserMarker` and `AddUserMarkerLine` are fields
  (+0x28..+0x40) of a map-menu command-text resource, not functions. `DSUINodeGraphBindings_sDisableMarkerLocator` is a
  `ret` stub; `EnableMarkerLocator` (0x3054910) needs a marker locator placed in the level data.
- `EDSMarkerType` (enum table 0x3e1c100, 35 values): None 0, Player 1, Baggage 2, Structure 3, Mule 4, Gimmic 5,
  **UserMarker 6**, MuleLastKnown 7, MarkerLocator 8, Destination 9, Rope 10, Signboard 11, ...
- The marker manager: global `ds.exe+0x7bfd940` (read by the `EnableMarkerLocator` export), built by 0x2f1e7d0. It holds
  marker pointers at +0 (count +0x5dc0), per-type first index at +0x5dc4+4*type and count at +0x5e4c+4*type (0x2f28e80
  searches one type within a radius, at most 25), a dirty mask at +0x5f08 and the id counter at +0x5f00. The constructor
  gives type 6 a fixed pool of **50 records** (`+0x5e64 = 0x32`), allocated as one block at **+0x5ef8**, stride 0x50.
- User-marker record (0x50 bytes): +0x00 vtable, +0x10 position 3 x f32 (game axes, z up) + pad, +0x20 id (u64, the
  counter at manager+0x5f00, new on every set), +0x28 flags, +0x2c bit 0 in use, +0x2d type (6), +0x30/+0x38 type and id
  of another marker it is attached to (the per-frame update removes it when that one goes), +0x40 reached, +0x41/+0x42
  snap to ground (a `DSUserMarkerCollisionJob` ray, manager+0x5fe0, then corrects z), +0x43 flag, +0x44 a timer,
  **+0x4c group (0..4), +0x4d point in the group (0..9)**. Five groups of ten: a group is one pin or a route (lines
  between its points; `AddUserMarkerLine`).
- Set: **0x2f22d00**(manager, `const float pos[4]*`, group, point, snap, flag) replaces that point (the old record is
  switched off through its vtable+8), refuses when another point of the same group lies at the same x and y, then
  writes the record. The map menu calls the wrapper **0x2f22c90** with the same arguments, which adds a u16 from
  0x262a860(*0x7be6318) (a floor or layer value; meaning unknown). Map-menu flow (0x31c30a0..0x31c3300): group =
  0x2f29320(manager) (the first empty group, else it clears the oldest single-pin group: a sixth pin replaces the
  oldest), point = 0x2f29430(manager, group) (next free point), then 0x2f22c90(manager, cursor, group, point, 1, 0).
- Remove one: **0x2f378b0**(manager, record*) (switches it off, then closes the gap in a route). Remove a group: tail of
  0x2f29320 (loop at 0x2f293e0). Remove all: 0x2f37770(manager) (map menu "remove all", hold time from
  `UserMarkerAllRemoveHoldStartSec`/`FinishSec`); 0x2f38270 also clears manager flag bit 7.
- **Saved:** the load path (0x2f35a9e..0x2f35bc9) removes all user markers, checks a version (1) and reads 50 records of
  12-byte position + flags (bit 0 used, bit 1 snap, bit 2 flag) + group + point + u16, calling 0x2f22d00 for each.
  So a marker the mod sets is in the next save. The save writer and the moment of saving were not traced (unknown);
  no "do not save" flag was found. The mod therefore uses its own two groups, removes its markers whenever they should
  not show, and fingerprints their positions so a saved one is removed the next time the feature is armed
  (`mod/marker.h`).
- Reaching a user marker: the per-frame update (from 0x2f3dd02) compares each marker with the porter's position and
  sets +0x40/+0x43; whether a reached pin is removed was not established (unknown). The mod re-places the partner
  marker within a second if it disappears.
- Not script exports: the mod calls these internal functions by RVA after checking unique code signatures
  (0x2f22c90: 28 bytes, 0x2f378b0: 16 bytes), on the game thread only.

### Keys

**Evidence:** Static, 2026-11-08.

The co-op standard uses V / middle mouse for a ping, hold Tab for the player list and F1 for the guide. What the
executable shows: the game's actions are the `EDSFunction` enum (table 0x3df10f0), including `kDSFunctionCommon_Marker`,
`MarkerPrev`, `MarkerNext`, `Sensor` (the Odradek scan) and `Shout`; key assignments are `DSFunctionKeyBindDefinition`
resources and the key-assign menu (`DSUIKeyAssignMenuKeyBindResource`). The **default keyboard and mouse bindings are not
in `ds.exe`** (they are data resources in the packed archives), and the player's own bindings are in the profile's
settings. The profile's `bindings.cfg` (read 2026-11-09 in a test copy with default bindings: lines
`bind "<Context>_kDSFunction<Action>" "<Key>" "<0|1>"`) binds **V to Melee** and Tab to the main menu; keys 1-5, A, C,
D, E, F, F8, G, I, Q, R, S, T, W, Z, Space, Left Alt/Ctrl/Shift and the mouse buttons are taken. Free: B, H, J, K, L,
M, N, O, P, U, X, Y. The mod's ping key is therefore **B** (changeable at run time with the `key <vk>` command), read
only while the game window has the focus. Of the others the mod uses J (ride along), L (a like) and K (record a route
challenge, `route_record_key`; `docs/ROUTES.md`). Middle mouse has a menu meaning (`EMenuInputFunction_FUNCTION_MOUSE_MIDDLE`,
map menu `OnMouseMiddle...` handlers).

## Time of day and weather

**Evidence:** Static only, build 13300582.

Observed by hashing the pinned executable and following Decima registration
strings, RIP-relative references and focused disassembly. No game was launched,
no process memory was read and no native setter was called for this work. Runtime
semantics, visible sky/rain changes and object lifetime remain **unknown**.

Time exports are registered in `ds.exe+0x3656a30..0x36586ef`:

| Export string RVA | Export | Implementation RVA |
|---|---|---:|
| `0x3f1f978` | `NodeGraphBindingsGame::sSetTimeOfDay` / `Game_SetTimeOfDay` | `0x365d960` |
| `0x3f1f9b8` | `NodeGraphBindingsGame::sGetTimeOfDay` / `Game_GetTimeOfDay` | `0x365d470` |
| `0x3f1f9f8` | `NodeGraphBindingsGame::sEnableDayNightCycle` | `0x365ca10` |
| `0x3f1fa48` | `NodeGraphBindingsGame::sIsDayNightCycleEnabled` | `0x365d4a0` |

The getter loads application `A = *(ds.exe+0x7be6318)`, then time object
`T = *(A+0x58)`, then float `T+0x20`. When A is null the native getter returns
12; the mod refuses a null chain instead of announcing that fallback as a real
observation. The cycle predicate is byte `T+0x2c != 0 && T+0x2d == 0`.
The public `GameWorldTimeState` name is at `0x3f179c8`; that name alone does not
establish the runtime class of T.

The setter at `0x365d960` takes two floats in XMM0/XMM1, fetches the same T,
shuffles them into a member call and tail-jumps to `0x3631f90`. The first float is
target hours; the second is transition duration. The helper multiplies hour deltas
by 3600 (`0x3b88e94`) and wraps at 24 (`0x3bb5488`, with -24 at `0x3bb7584`).
A positive duration sets a remaining delta/rate at `T+0x30/+0x34`. A nonpositive
duration changes `T+0x20` immediately, clears the remaining delta and increments
integer `T+0x28` when wrapping forward across midnight. **A backwards clock
correction can therefore advance the native day counter.** The opt-in mod calls
this export with zero duration, skips circular drift within 0.01 hour (36 s),
and never writes fields directly or calls the cycle-enable export. Effects on
quests, saves, lighting overrides and elapsed game time are unknown. Host cycle
enablement/rate and day count are not synchronized.

`environment.cpp` verifies full instruction-span fingerprints at the pinned RVAs
inside executable image sections, after the ordinary SHA-256/signature sampler
gate. The wrapper's entire 30 bytes and the helper's entire 252 bytes are checked
again before every attempted call. These spans contain no absolute relocation
operands. The getter (31 bytes) and cycle predicate (34 bytes) are checked before
reading. Fingerprints use FNV-1a-64 to compare reviewed loaded instructions; the
executable SHA-256 pin remains the identity protection. These are pinned-build
checks, not signatures for unknown patches. The small leaf functions lack
`.pdata` entries; their explicit return/padding boundaries were disassembled.

Weather is a separate subsystem:

- `DSWeatherSystem` name `0x3e06b28`; exports are registered in
  `0x2e00750..0x2e00be5`. Global weather instance `W = *(ds.exe+0x7bf83b8)`.
- `weather::sGetRainyConditionFromMap` (`0x3e06ae0`) registers `0x2e1f6e0`,
  which passes W and a 3-double game position to `0x2e0c3f0`.
- `0x2e0c3f0` projects world x/y (z is up) using origin doubles `W+8/+0x10`,
  float4 scale `W+0x70` and offset `W+0x80`, clamps to dimensions
  `int32 W+0x38/+0x3c`, and calls `0x2e0b490`. That helper scales coordinates
  by the cached float4 at `ds.exe+0x7bf8a10` (initialized from `int32 W+0x6564`),
  subtracts 0.5, clamps again, and bilinearly reads four float4 cells through
  `*(W+0x64f0)`. The export returns `4*interpolated.z - 2`.
- The read-only provider reproduces that calculation, bounds dimensions/factor
  and reads only four cell channels. It refuses an uninitialized/different scale
  cache, bad pointers, nonfinite/range-invalid cells, or changed read dependencies.
  `rain_from_map` is this **signed native map condition**, not precipitation
  intensity or proof of timefall. Its visual/gameplay classification is unknown.
- `weather::sGetRainyCondition` (`0x3e06aa8`) registers `0x2e1f670`, which further
  clamps the map result using `W+0x69e0`. The mod does not apply that clamp or
  advertise its result as a percentage.
- `weather::sResetForecastTime` (`0x3e06a10`, implementation `0x2e1fc80`)
  reads float `W+0x64a8` and changes forecast timing/control fields, independently
  of the time-of-day object. The provider exposes `forecast_time` with unknown
  units. The weather map is derived state; it is never written by the mod.
- `SetForecastTypeOfRegionDirect` at `0x2e1fdd0` selects a table using
  `int32 W+0x64a0`, a byte region index and byte forecast type, then writes a
  regional override and timing fields. `DirectEx` at `0x2e1fe20` adds a current
  world/area check. Their table/region lifetime, duration/reset ownership,
  forecast-to-render propagation and safe complete state-transfer contract are
  unresolved. No weather setter is approved or called.

Whether weather is a deterministic schedule given additional seed/clock/region
state is **unknown**. These independent clocks and mutable regional overrides do
not establish that syncing time of day will sync weather. No shared-rain claim
is made; time-only sync is an explicit partial milestone.

Reproduce the focused disassembly with the method above, for example (absolute
VA = image base `0x140000000` + RVA):

```sh
x86_64-w64-mingw32-objdump -d -M intel --start-address=0x14365d470 --stop-address=0x14365d4c2 "<game dir>/ds.exe"
x86_64-w64-mingw32-objdump -d -M intel --start-address=0x14365d960 --stop-address=0x14365d97e "<game dir>/ds.exe"
x86_64-w64-mingw32-objdump -d -M intel --start-address=0x143631f90 --stop-address=0x14363208c "<game dir>/ds.exe"
x86_64-w64-mingw32-objdump -d -M intel --start-address=0x142e0c3f0 --stop-address=0x142e0c4c3 "<game dir>/ds.exe"
x86_64-w64-mingw32-objdump -d -M intel --start-address=0x142e0b490 --stop-address=0x142e0b6be "<game dir>/ds.exe"
```

Next evidence needed: a loaded-world read of the time path against a visible sky,
then an authorized one-copy time setter run with a stand-in, independent process
state observations and 90 s responsiveness. For weather, observe region/map and
forecast state through a rain transition, then trace its producer/reset/seed and
regional override lifetime before considering any weather-setting implementation.

## Vehicles: creation, resources and transform playback

**Evidence:** Static only (2026-11-08).

Inspected build 13300582, SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
All addresses below are RVAs relative to `0x140000000`. No game ran or native function was called. Names assigned to unnamed arguments are **inferences**.

### Type identification

Vtable slot 0 points to `lea rax,[rip+descriptor]; ret`; descriptor `+0x40` points to the class name.

| Class | Descriptor | Vtable | Slot-0 getter |
|---|---:|---:|---:|
| DSVehicleMotorbikeResource | `0x4ca6420` | `0x3e246b8` | `0x2f5dba0` |
| DSVehicleTruckResource | `0x4ca6be0` | `0x3e266b8` | `0x2f6bd30` |
| DSVehicleMotorbike | `0x4ca65a0` | `0x3e25db8` | `0x2f6bb60` |
| DSVehicleTruck | `0x4ca6d60` | `0x3e26790` | `0x2f6bcb0` |
| DSVehicleMotorbikeGameActorUnit | `0x4ca6790` | `0x3e261c0` | `0x2f6bbb0` |
| DSVehicleTruckGameActorUnit | `0x4ca6f70` | `0x3e26b98` | `0x2f6bd00` |
| VehicleMover | `0x4ca7ed0` | `0x3e28010` | `0x2f6be60` |
| DSNetVehicleInfo | `0x4dfbf70` | `0x3ee0010` | `0x34b55c0` |

For example, `0x2f5dba0` returns descriptor `0x4ca6420`, and `0x2f6bd30` returns `0x4ca6be0`.

### Resource acquisition without finding a nearby vehicle

There is a global table of vehicle GameActorUnits:

```text
manager = *[base + 0x7bfecc0]
unit    = *[manager + 0x28 + 8*vehicleType]
```

`0x2f6c840(manager, vehicleType)` reads that table under its lock:
`0x2f6c86f: mov rdi,[rdi+rsi*8+0x28]`.

The confirmed types are:

- **Truck = 2.** Constructor `0x2f626f0` installs vtable `0x3e26b98`; `0x2f62749` stores the unit into `manager+0x38`.
- **Motorbike = 3.** Constructor `0x2f61e00` installs vtable `0x3e261c0`; `0x2f61e59` stores the unit into `manager+0x40`.

Both constructors fill an empty slot; they do not replace an existing unit.

The caller at `0x2f532c0` demonstrates the resource chain:

```text
unitResource = *[unit + 0x80]
specificData = ResolveReference(unitResource + 0x38)
entityResource = *[specificData + 0x38]
```

Evidence:

| RVA | Instruction/action |
|---|---|
| `0x2f532e9` | Calls `0x2f6c840` using the input word’s low four bits as vehicle type. |
| `0x2f532f3` | `mov rdi,[rax+0x80]` |
| `0x2f53319–0x2f5332a` | Checks reference readiness with `0x1de12e0`, then resolves `rdi+0x38` through `0x1dde990`. |
| `0x2f5332f` | `mov rdx,[rax+0x38]` |
| `0x2f53356` | Passes that resource to `0x2f534e0`. |

Reflection corroborates the chain: `GameActorUnitResource`, descriptor `0x4af0e20`, names `+0x38` **DefaultSpecificData**; `GameActorSpecificData`, descriptor `0x4af0ee0`, names `+0x38` **EntityResource**.

There is a separate branch when `(inputWord & 0xfc0) == 0x1c0`: it uses `*[unitResource+0x58]`, then that object’s `+0x38` (`0x2f5330a–0x2f53317`). The branch’s complete semantic meaning is **unknown**.

**Inference:** registered units provide a resource source independent of nearby entity searches. This is not proof that both units and their dependencies are always resident. If the unit is null or DefaultSpecificData is unresolved, a reliable force-load contract is **unknown**. This path does not demonstrate a direct GGUUID-to-vehicle-resource lookup.

### The supplied creator: a separate four-slot entity path

`0x2f534e0` has this observed Win64 argument layout:

| Argument | Location | Observed use |
|---|---|---|
| Pool pointer | RCX | Four entity pointers at `+0`; four source pointers at `+0x20`; four `0x50`-byte records at `+0x40`. |
| EntityResource pointer | RDX | Calls resource virtual `+0x88`. |
| Integer | R8D | Written to vehicle `+0x4c8`; wrappers extract six bits. **Inference:** variant/customization selector. |
| Data pointer | R9 | Passed to vehicle virtual `+0x228`. Reviewed implementations consume a word. **Inference:** appearance/customization data. |
| WorldTransform pointer | Entry RSP `+0x28` | Passed to `0x22dff80`; 60-byte position/rotation layout. |
| Float | Entry RSP `+0x30` | Passed to `0x2f7f190(vehicle+0x670, value, vehicle)`. Meaning **unknown**. |

Return value: signed pool index. Wrappers `0x2f532c0` and `0x2f533a0` return the entity from that slot.

The creation sequence is:

| RVA | Evidence |
|---|---|
| `0x2f53522` | Calls resource virtual `+0x88`, returning an entity. |
| `0x2f53531` | Calls `0x22dff80(entity, transform)`. |
| `0x2f53550` | Calls `0x235d1d0` with an activation-policy pointer obtained through `0x2617d60`. |
| `0x2f5355d` | Stores entity in the pool. |
| `0x2f53561` | `or dword [entity+0x560],0x08004000` |
| `0x2f5356b` | Calls activation helper `0x234f3e0(entity,0)`. |
| `0x2f53570–0x2f53598` | Finds VehicleMover by descriptor `0x4ca7ed0`; writes mover `+0x128 = 2`. |
| `0x2f535ac` | Calls world-manager virtual `+0x18` with `(entity,0,1,0)`. |
| `0x2f535c1` | Stores argument 3 at entity `+0x4c8`. |
| `0x2f535c7` | Stores `pool+0x40+index*0x50` at entity `+0x898`. |
| `0x2f535d4` | Calls vehicle virtual `+0x228` with argument 4. |

`Entity` reflection names `+0x260` **ActivationPolicy**. Helper `0x235d1d0` refcounts and replaces that field (`0x235d1fc–0x235d217`); it is not evidence of assigning player ownership.

Both concrete vehicle resource vtables use:

- virtual `+0x80` → `0x2366570`;
- virtual `+0x88` → `0x22b74b0`.

`0x22b74b0` builds a default transform and invokes resource virtual `+0x80` at `0x22b74f5`. The pooled path therefore creates synchronously through the resource factory; it does not call asynchronous request creator `0x2380920`.

**Capacity hazard:** `0x2f53517` sets the index to `-1` when all four slots are occupied, but execution continues into creation and indexed stores. A caller must establish capacity before calling. Neither null-resource nor null-result handling is demonstrated here.

The game initializes its pool at global `0x7bfe668` in `0x2f5af30`: allocates `0x180` bytes, constructs four records with `0x2f51e90`, and clears both pointer arrays. **Inference:** a mod-owned pool could avoid competing with the game’s four slots; its allocation and lifetime contract still requires validation.

### Matching pooled removal and registration

`0x2b7b9e0(pool, entity)` is the matching removal routine. Caller `0x268d4a4–0x268d4ab` supplies the game’s pool at `0x7bfe668`.

It finds the entity among four entries, then:

```text
0x2b7ba29  call [worldManagerVtable+0x20]  ; entity, 0, 0
0x2b7ba2c  mov [pool+index*8],0
0x2b7ba34  mov [pool+index*8+0x20],0
```

World registration is real even for pooled entities. Initialization at `0x262d7f4–0x262d81e` installs world-manager vtable `0x3d5d140`; its add/remove slots resolve to `0x357dfb0` / `0x3587110`.

The add path calls `0x2370840`, which hashes the 16-byte key at entity `+8`, accesses the manager’s `+0x2c0` table, sets entity registered bit `0x20000000` at `0x2370a2f`, and inserts into another collection at manager `+0x130` through `0x2370bb8–0x2370bc2`. **Inference:** the key is the entity UUID. These operations do not establish save exclusion.

### Actual parking take-out and online shared vehicles

The named parking export is a different path:

```text
SpawnVehicleSelectedInParking
  registration 0x2d2088e–0x2d208b6
  thunk 0x2d6dc60 → 0x2d6ece0
  → 0x2d5cb20
  → call 0x2f830a0 at 0x2d5cddb
  → call 0x2f654e0 at 0x2f831f9
```

At the parking call, RCX is the vehicle manager; RDX is selected-row `+8`; R8 points to the calculated transform; R9B is 1; stack argument 5 points to parking-controller `+8`; stack argument 6 is 0 (`0x2d5cdaf–0x2d5cddb`).

`0x2f830a0` selects `manager+0x28+8*(recordWord&0xf)`, builds a `0x68`-byte request, and calls `0x2f654e0`. The latter queues up to four requests at unit `+0x240`, with count at `+0x3f8` (`0x2f656ad–0x2f656e1`). Unit update `0x2f98520` invokes queue processing `0x2f98f40`, then base processing `0x22f9300`.

The request flag derived from R9B becomes bit `0x4` (`0x2f831c5–0x2f831cc`). Queue processing tests that bit at `0x2f99609`; when set, it calls `0x2f5ab00` with the manager’s `+0x58` collection and sets actor `+0x19d` bit `0x40`. **Inference:** this is the parking/player vehicle-list registration control. It is not a proven no-save switch.

The online path also reaches this queue:

- `0x34b4ebd–0x34b4ec0` initializes a `DSNetVehicleInfo`.
- `0x34b4e79` gets the vehicle unit using `0x2f6c840`.
- `0x34b4fbd` ORs request flags with `0xc0a`.
- `0x34b4fcd` calls the same `0x2f654e0`.
- Another online caller occurs at `0x34b4557`.

**Inference:** online shared vehicles use a separate preparation path feeding ordinary vehicle GameActor creation, rather than the four-slot pooled creator. The flags’ complete ownership semantics, player-name assignment, and exact fabrication/terminal “Use vehicle” branches remain **unknown**.

Ordinary entity construction also links the GameActor: `0x2f6905a` writes it to entity `+0x8a8`. The reviewed pooled creator does not perform that assignment. Its resource factory and activation still have additional behavior; this is not an exhaustive proof of isolation from persistence.

### Flags relevant to an inert partner vehicle

The pooled creator’s `0x08004000` mask has concrete effects:

| Flag | Observed effect |
|---|---|
| `0x08000000` | `0x2f731c1–0x2f731ce` skips vehicle setup ending at `0x2f7359d`. |
| `0x08000000` | `0x2fa4b90–0x2fa4bab` skips code that automatically selects mover modes 0/1 and overwrites the target transform. |
| `0x4000` | `0x2f750dd–0x2f750e7` skips automatic construction/attachment of `QueryTriggersComponent`, descriptor `0x4af99d0`, at `0x2f75121–0x2f7512c`. |
| `0x4000` | `0x2f68a9a–0x2f68aa7` skips another creation path using resource `+0x1e0`, reflected as WheelHologram. |

- **`0x08000000`**: That setup includes body/model access and vehicle construction calls. **Inference:** suppresses
  vehicle physics setup.

**Inference:** preserving these flags, avoiding ordinary GameActor/list registration, and using paired pooled removal is the strongest identified candidate for a display-only partner vehicle.

Whether this fully prevents local entry, theft, collisions or save persistence is **unknown**. In particular, skipping automatic QueryTriggersComponent construction does not prove that the selected resource cannot supply interaction components itself. No verified “locked and never saved” flag was established.

### VehicleMover mode 1 and transform playback

`0x2f801b0(mover, WorldTransform*)` writes mode 1 and copies the complete transform into mover `+0x130`:

```text
0x2f801b0  mov dword [rcx+0x128],1
0x2f801bA  vmovups xmm0,[rdx]
0x2f801be  vmovups [rcx+0x130],xmm0
```

The remainder copies the third position double and nine rotation floats through `0x2f801ee`.

VehicleMover vtable `+0x130` resolves to `0x2f899d0`:

```text
mode 0 → 0x23b7060
mode 1 → 0x22e97f0(mover, mover+0x130)
other  → return
```

At `0x22e97fa`, the helper gets the entity from mover `+0x48`. When the transform differs, `0x22e988b–0x22e98bf` copies it into entity `+0xc8/+0xe0` under the entity lock, then sets transform-dirty bit 1 at `0x22e98c2`.

A second callback, `0x2f75df0`, returns immediately for nonzero modes (`0x2f75dfa`). **Inference:** mode 1 bypasses both reviewed normal mover branches and is suitable for testing transform playback, especially with the pooled creation flags. Freedom from all physics correction remains **unknown**.

The generic exported alternative is `Entity_ExportedSetWorldTransform`, `0x2361ea0`: calls `0x22dff80`, then `0x235bf60(entity,0)` at `0x2361ead–0x2361eb7`. No separate vehicle-specific exported transform setter was established.

Validation: standard-library PE parsing and **32 descriptor/instruction assertions passed**; focused MinGW objdump disassembly corroborated the sites above. The executable hash was unchanged afterward.

## Vehicle attachment and riding animation

**Evidence:** Static follow-up, 2026-11-08.

Inspected build 13300582 read-only. SHA-256 matched `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`; image base is `0x140000000`. All addresses below are RVAs. No game ran and no live observation was reproduced.

### Animation controls

The player’s animation-variable registration tables identify these names:

| Name | Player’s internal enum | Static evidence |
|---|---:|---|
| `Is_Vehicle` | bool `0x19` | Registration at `0x1883f62`; enabled at `0x2772ee9` and `0x27749be`; cleared at `0x27e96fb`. |
| `Vehicle_Type` | float `0x1b` | Registration at `0x1884d49`; riding setup writes it at `0x2774469`, `0x277448c` or `0x27744b5`. |
| `Vehicle_Seat` | float `0x1c` | Registration at `0x1884d66`; setup writes it at `0x2774681`; bike update changes it at `0x277645a`. |
| `Turn_Heading` | float `0x04` | Riding setup clears it at `0x2774693`; updates write it at `0x277666a` and `0x27766c0`. |
| `Temporary_Float8` | float `0x18` | Registration table `0x1884a40–0x18859ec`; mount setup writes it at `0x2773333`. Its complete riding-state value map is **unknown**. |

These enums are **not AnimationManager slot indices**. The player-side float setter `0x2741df0` addresses `entity + 0x470c + 12*enum`; bool setter `0x273f7f0` changes the corresponding packed record at `entity + 0x4dc8 + 12*enum`.

`Vehicle_Type` is distinct from the vehicle entity’s kind:

| Vehicle | Entity kind, `u32(vehicle+0x4c4)` | Animation `Vehicle_Type` |
|---|---:|---:|
| `DSVehicleMotorbike` | `3` | `0.0` |
| `DSVehicleTruck`, either door index nonnegative | `2` | `1.0` |
| `DSVehicleTruck`, both door indices negative | `2` | `2.0` |
| `DSVehicleSpeedCar` | `1` | `3.0` |

Evidence:

- Constructors write the entity kinds at `0x2f61cfc` (motorbike), `0x2f62571` (truck) and `0x2f62201` (speed car).
- Riding setup reads kind into its state byte at `0x277437f–0x2774391`.
- Kind `3` takes the zero-valued animation-type branch at `0x2774418–0x2774469`.
- Otherwise `0x2774474` calls vehicle vtable `+0x120`. True selects `1.0`; false selects `3.0` for kind `1`, otherwise `2.0`, at `0x2774483–0x27744b5`.
- Truck’s `+0x120` implementation, `0x2f6cc70`, tests resource `+0x300/+0x304`. The `DSVehicleTruckResource` descriptor `0x4ca6be0` names these `DoorLeftIndex` and `DoorRightIndex`. Motorbike and speed-car implementations return false (`0x1920dc0`).

`Vehicle_Seat` must not be interpreted as driver versus passenger. During bike mounting, `0x27744ba–0x2774681` derives its initial value from relative position/orientation. Bike update `0x27763df–0x277645a` changes it using direction tests and state `+0x3f0`. **Inference:** it selects mounting/foot-down side or a related pose variant. Its complete meaning is **unknown**.

For truck/speed-car steering, `0x2776680–0x27766c0` reads current vehicle `+0x58c`, multiplies by `180.0`, smooths toward that value, and writes `Turn_Heading`. Bike handling uses a longer calculation ending at `0x277666a`. **Inference:** replaying the named variable preserves the game’s steering/lean input more faithfully than deriving it from world yaw. Exact clip response and limits are **unknown**.

The animation manager also resolves these names through `0x238ffe0` during `0x2759e40`:

| Name | Resolution call | Stored result |
|---|---:|---:|
| `Vehicle_ToOnLoad` | `0x275b548` | output `+0x244` |
| `Vehicle_ToOffLoad` | `0x275b573` | output `+0x248` |
| `Vehicle_Driving` | `0x275b59e` | output `+0x24c` |
| `Vehicle_FootDown` | `0x275b5c9` | output `+0x250` |
| `Vehicle_ToFootDown` | `0x275b5f4` | output `+0x254` |
| `Vehicle_FootDownMove` | `0x275b61f` | output `+0x258` |

These are resolved animation names; this does **not** establish that they are writable bool variables. Fixed network node IDs and name hashes are **unknown**.

### Applying the variables to another Sam

The exported path targets the supplied manager:

- `InitBoolAnimationVariable`: `0x2397050`; `InitFloatAnimationVariable`: `0x23970b0`.
- `SetBoolAnimationVariable`: `0x23971e0`; `SetFloatAnimationVariable`: `0x2397220`.
- Setters calculate a 48-byte slot from `manager+0x58`, update slot `+0x20`, read its network control ID at `+8`, and dispatch only when that ID is not `-1`.
- Morpheme bool dispatch `0x239a1d0` loads **that manager’s** network instance from `+0xa0` and jumps to `0x1a52b30`.
- Float dispatch `0x239a1f0` similarly uses `manager+0xa0` and jumps to `0x1a52af0`.

There is no local-player lookup in these setter paths. **Inference:** another Sam with its own instance of the porter’s network definition can receive these controls through the existing exports. Whether this produces a complete seated pose without additional controls/IK remains **unknown**.

The committed `mod/double.cpp` creates a separate network instance from the porter’s definition; it does not share the porter’s running instance pointer. Resolve handles on the partner’s manager, and verify each slot’s control ID is not `-1`. A nonnegative `Init` result alone does not prove the network contains that control.

**Candidate experiment, untested:** set `Is_Vehicle`, the appropriate `Vehicle_Type`, and replay `Vehicle_Seat`, `Turn_Heading` and relevant temporary controls from a seated porter. A sufficient minimal set for bike foot-down/driving transitions is **unknown**.

### Mounting and helper placement

Player riding function `0x2772c10` contains a concrete parent assignment:

```text
0x2773040  rcx = [state+0x30]       ; porter
0x2773044  r8d = 0
0x2773047  rdx = r14               ; resolved VehicleEntity
0x2773051  call 0x235e990
```

It then records the vehicle through `0x2741370`, called at `0x277305d`. That routine stores a tracked reference to `vehicle+0x20` at player-param component `+0xad8` (`0x2741386–0x27413ba`), matching the supplied live observation.

The parent implementation is concrete:

- `0x235e990` calls `0x235ebc0`.
- `0x235ec51–0x235ec88` unlinks the child from the former parent’s `+0x78/+0x80` list.
- `0x235ed05–0x235ed09` clears child parent/sibling pointers.
- `0x235ed6c–0x235ed7b` stores the new parent at child `+0x70` and inserts the child at parent `+0x78`.

The helper and transform are selected later in the same riding function:

- Kind `2` (truck) selects `HLP_Driver` at `0x27733f1`.
- Kind `1` (speed car) selects `HLP_Driver` at `0x277345c`.
- Kind `3` (motorbike) selects `HLP_C_Driver` at `0x27734a0`.
- `0x277356c–0x2773595` constructs the transform from quaternion `(0,0,0,1)` and zero translation.
- `0x277359a–0x27735fe` passes the helper, tracked vehicle reference, transform and zero blend value through vtable `+0x338` of `state+0x58`.

Thus the supplied helper-local offset is **identity**, rather than a hard-coded truck-seat displacement. The concrete implementation behind that last virtual call was **not established**.

The supplied live world-position difference `(-0.80,-0.44,+1.95)` is not proof of a fixed local offset: helper placement, vehicle rotation and animation can contribute.

### Dismount

The riding state’s cleanup method is vtable entry `+0x30` (`0x27e9680`) in the table installed by constructor `0x2784c40`:

- `0x27e96e0` calls `state+0x58` vtable `+0x10` with `EDX=1`.
- `0x27e96ea` calls its vtable `+0x238`.
- `0x27e96fb` clears `Is_Vehicle`.
- `0x27e989a` calls vehicle vtable `+0x110` with the porter actor id and `R8B=0`, reversing the reservation made during mounting.
- `0x27e9b86` calls `state+0x58` vtable `+0x380` with zero.
- `0x27e9b92` calls `0x2741370(param,null)`, clearing the tracked vehicle reference.

The exact player-dismount instruction that ultimately clears `porter+0x70`, and the final exit transform calculation, remain **unknown**. The cleanup calls above must not be presented as a fully resolved unlink implementation.

### Read-only vehicle and driver detection

Vehicle class identity can be recovered through slot-zero compound descriptors:

| Entity vtable | Type getter | Descriptor | Class |
|---|---:|---:|---|
| `0x3e25db8` | `0x2f6bb60` | `0x4ca65a0` | `DSVehicleMotorbike` |
| `0x3e26790` | `0x2f6bcb0` | `0x4ca6d60` | `DSVehicleTruck` |
| `0x3e274d8` | `0x2f6bc10` | `0x4ca7660` | `DSVehicleSpeedCar` |

Each getter is `lea rax,[rip+descriptor]; ret`; descriptor `+0x40` points to the listed name.

A stronger driver test than parenthood alone is available:

1. Read and type-check `vehicle = *(porter+0x70)`.
2. Read porter actor id at `porter+0x314`.
3. Compare it with `u32(vehicle+0x8b0)`, also checking occupancy `u32(vehicle+0x63c)`.

Evidence: mount reads porter `+0x314` at `0x2772f7b` and supplies it to vehicle vtable `+0x110` at `0x2772fcb`. Truck implementation `0x2f7c310` delegates to common routine `0x2f7c4c0`, which sets occupancy to `1` and stores that id at vehicle `+0x8b0` (`0x2f7c537–0x2f7c547`). Release compares the supplied id at `0x2f7c7df–0x2f7c7e8`, then clears occupancy and sets the id to `0x1fffff` at `0x2f7c84d/0x2f7c85f`.

**Inference:** matching parent, occupancy and actor id identifies the porter as the registered driver. A parented entity whose id does not match is **not thereby proven to be a passenger**. Use guarded reads and recheck the chain during transitions.

Player-usable truck passenger seats are **unknown**. The executable contains passenger mechanisms, including five helper selections in `0x2dc8520` and `Passenger_Mounting`/`Passenger_Mounting_Direction` registration at `0x2b8746f–0x2b874df`. Their existence does not establish a player passenger action. The mapped player mount path selects driver helpers. This pass neither confirms passenger support nor proves its universal absence.

### Attaching the owned non-player Sam

The generic native exports are resolved:

| Export | RVA | Behavior |
|---|---:|---|
| `Entity_ExportedSetParent` | `0x2361dd0` | Calls `0x235e990(child,parent,0)`; optional flag sets entity flag `0x200`. |
| `Entity_ExportedClearParent` | `0x2361900` | Clears flag `0x200`, then calls `0x235e990(child,null,0)`. |
| `Entity_ExportedSetParentAndAttachToHelper` | `0x2361dc0` | Jumps to `0x234ceb0(child,parent,helperCString,flag)`. |

`0x234ceb0` parents the entity, then calls `0x23aa8d0` for a nonempty helper and nonnull parent. That routine obtains/configures an `AttachToHelperMover` and installs it through entity vtable `+0x40` at `0x23aa97d`.

For `DSPlayerAKukanEntity`, that slot is `0x235e3f0`: it replaces entity `+0xb0` at `0x235e53d`, registers the new mover, and removes the old one through engine paths.

**Inference:** this is an engine-supported candidate for attaching the owned plain-Entity Sam to a vehicle helper. It replaces the own body’s `FixedPositionMover`; parenthood alone does not establish helper-following movement. Retaining/restoring the original mover and stopping the existing mover-target writes would therefore be required. Exact mover lifetime ownership and successful attachment/restoration remain **unknown**.

The node-graph wrapper explicitly rejects Humanoids (`0x178602–0x178618`, diagnostic at `0x3f5c78d`). The owned AKukan body is a plain Entity subclass, as documented above, so **inference:** that particular restriction does not exclude it. This is not evidence that the player’s Humanoid mounting machinery can safely be reused on it.

Visual attachment would not itself register a second driver or establish a player passenger seat.

## Vehicle animation entry: native pulses, tags and Morpheme APIs

Static analysis of build 13300582; executable SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
All addresses below are RVAs; image base `0x140000000`.

### Native riding entry includes animation-variable pulses

The riding code does more than latch `Is_Vehicle` and `Vehicle_Type`.

At `0x2772edd..0x2772f05`:

```text
2772edd  mov rcx,[rsi+30]
2772ee1  mov r8b,1
2772ee4  mov edx,19
2772ee9  call 273f7f0       ; Is_Vehicle = true

2772eee  mov rcx,[rsi+30]
2772ef2  mov edx,44
2772ef7  call 2741c80       ; pulse Action_Rewind_NoInter

2772efc  mov rcx,[rsi+30]
2772f00  mov edx,7d
2772f05  call 2741c80       ; pulse Is_Force_Upper_Reset
```

A second riding-entry branch repeats `Is_Vehicle=true` at `0x27749be`
and pulses enum `0x44` at `0x27749cc`.

Names are established by the bool-name initialization routine
`0x1883ae0..0x1884a35`:

| Player bool enum | Name |
|---:|---|
| `0x19` | `Is_Vehicle` |
| `0x29` | `Action_Rewind` |
| `0x32` | `Is_BasicAction` |
| `0x44` | `Action_Rewind_NoInter` |
| `0x46` | `Is_Actions` |
| `0x7d` | `Is_Force_Upper_Reset` |

`0x2741c80` is a pulse setter, not a Morpheme message broadcaster:

```text
2741c80  mov eax,edx
2741c82  lea rdx,[rax+rax*2]
2741c86  movzx eax,byte ptr [rcx+rdx*4+4dc8]
2741c8e  and al,fb
2741c90  or al,2
2741c92  mov [rcx+rdx*4+4dc8],al
```

The flush at `0x278b4d1..0x278b520` recognizes bit 1, writes true to the
manager's variable record and invokes manager virtual `+0x148`. It then
marks the player-side state and requests false through `0x273f7f0`.
This supplies a true pulse followed by reset through normal updates.

### Is_Actions is an aggregate, not an established action-ID channel

The inspected selector at `0x2803e1a..0x2803fb2` reads player bools with
`0x2717c40`, including `Is_Vehicle` at `0x2803f03..0x2803f0b`, and builds
an action bitset.

When the new bitset is nonzero and differs from `DSPlayerState+0x474`,
it pulses enum `0x29`:

```text
2803f91  cmp [rsi+474],ebx
2803f97  je 2803fa6
2803f99  mov rcx,[r14]
2803f9c  mov edx,29
2803fa1  call 2741c80       ; Action_Rewind

2803fa6  mov rcx,[r14]
2803fa9  movzx r8d,dil
2803fad  mov edx,46
2803fb2  call 273f7f0       ; Is_Actions
```

The bitset is subsequently stored at state `+0x474`. This inspected path
does not export it as a numeric animation “action ID”.

`Is_BasicAction` is computed separately at `0x27fff90..0x280001a` from
controller flags. It is not established here as the native logical
inverse of `Is_Actions`.

**Inference:** replaying only the steady bool/float values can miss the
transition/reset pulse used to enter the riding branch. A snapshot of
nonzero variables can also miss a pulse that has already expired.

### Existing export for pulses

`AnimationManager_ExportedTriggerBoolAnimationVariable` is `0x2397310`:

```cpp
void TriggerBool(AnimationManager* manager, int handle, float duration);
```

Evidence:

```text
2397319  vmaxss xmm3,xmm2,[7bc6810]
2397321  lea r8,[rsp+20]
2397326  mov byte ptr [rsp+20],1
239732b  call 238a2f0
```

The helper writes the bool through virtual `+0x148`, stores a positive
expiry in variable-record `+0x10`, and registers the handle in manager
`+0x60/+0x68`. The update at `0x2393510..0x239353d` decrements the expiry;
`0x2393631..0x2393653` resets an expired bool to false.

The runtime value of duration floor `0x7bc6810` is unknown from this
static pass. Zero-duration behavior should not be assumed.

### Smallest justified next experiment

This is a candidate, not a demonstrated sufficient or minimal sequence:

1. Validate the controls against the partner's active porter definition.
2. Set the desired steady controls on the partner's own manager:
   `Vehicle_Type=1`, `Vehicle_Seat=0`, `Is_Vehicle=true`,
   `Is_Actions=true`, plus the existing stationary/landed controls.
3. Once on entry, pulse `Action_Rewind` and
   `Action_Rewind_NoInter` using `0x2397310`.
4. To reproduce the observed riding branch completely, also pulse
   `Is_Force_Upper_Reset`. Its necessity for the seated lower-body pose
   is unknown.
5. Keep the steady controls applied while allowing the pulses to expire.
   Ensure another mod update does not overwrite them before evaluation.

A short positive trigger duration, such as 0.1 seconds, is an experimental
choice, not a recovered native duration. Do not retrigger every tick.

Candidate return to locomotion: clear `Is_Vehicle`, clear `Is_Actions`
when no other action remains, and resume the ordinary locomotion controls.
The inspected aggregate selector does not pulse `Action_Rewind` when its
new bitset is zero. A sufficient exit sequence on the partner remains
unknown.

### Important binding caveat after borrowing the porter definition

A valid handle/node number does not establish the intended control name.

`0x2390d80` searches manager `+0x58` records by name. New records are
resolved in `0x2390e70`; at `0x2390f61..0x2390f7a`, bool/float lookup
dispatches through manager `+0x30` — the manager resource.

`MorphemeAnimationManagerResource` lookup `0x2399070` loads resource
`+0xd8` and calls `0x1a4aff0`. Existing matching records with a non-`-1`
binding can return without re-resolution (`0x2390f0a..0x2390f13`).

The current borrowing implementation restores the double resource's
`+0xd8` after rebuilding its instance. Consequently, controls initialized
later can resolve against that restored definition. Whether this explains
the supplied failed experiment is unknown.

Compare each handle's binding at:

```text
manager->records + 0x30 * handle + 0x08
```

with a lookup against:

```text
activeDefinition = *(manager->instance + 0x38)
```

Useful native lookup: `0x1a4bcf0(definition, const char* fullNodeName)`,
used by `0x1a4aff0` after constructing `ControlParameters|<name>`.
Failure is `0xffff`. Do not confuse the player enums above with
definition-specific control node IDs.

The setter disassembly establishes a **48-byte (`0x30`) record stride**.
The supplied IDs 72/73 being valid does not independently prove their
name/type correspondence in the active porter definition.

### The six Vehicle_* names are animation tags

`0x238ffe0` dispatches through resource virtual `+0xd8`:

```text
238ffe0  mov rcx,[rcx+30]
238ffe4  mov rax,[rcx]
238ffe7  jmp [rax+d8]
```

For resource vtable `0x3d0a7e8`, this is `0x2399210`, which loads resource
`+0xd8` and jumps to `0x1a4acc0`.

This is also the path used by
`AnimationManager_ExportedGetAnimationTagID` at `0x2397430`.
Resource metadata identifies the map at definition `+0x80` as
`AnimationTags`; `Messages` is a separate field at `+0x60`.

| Name | Output offset | Player tag enum |
|---|---:|---:|
| `Vehicle_ToOnLoad` | `+0x244` | `0x91` |
| `Vehicle_ToOffLoad` | `+0x248` | `0x92` |
| `Vehicle_Driving` | `+0x24c` | `0x93` |
| `Vehicle_FootDown` | `+0x250` | `0x94` |
| `Vehicle_ToFootDown` | `+0x254` | `0x95` |
| `Vehicle_FootDownMove` | `+0x258` | `0x96` |

The initializer stores these at `0x275b551..0x275b628`.
Its caller, `0x27498b4`, supplies entity `+0x6a8` as the output table.

Entity virtual `+0x140`, implemented by `0x270e330`, retrieves
`[entity + 0x6a8 + 4*enum]`. Query helper `0x2717100` passes the resulting
tag ID to the animation manager.

Confirmed consumers include:

- `0x278d484`: query enum `0x91`.
- `0x278d49b`: query enum `0x92`.
- `0x278d4c5`: query enum `0x94`.
- `0x278d50e`: query enum `0x95`.

These are observations of animation activity, not evidence that sending
those names starts the corresponding animation. Their tag IDs must not
be passed as message IDs or forced-state node IDs.

### Native message and force-state interfaces

The following methods exist independently of the bool-variable pulses:

| Purpose | RVA | Established behavior |
|---|---:|---|
| Resolve message name | `0x1a4bab0` | Definition plus engine String reference; calls `0x2202a50`; failure `0xffffffff`. |
| Broadcast request | `0x2399cb0` | Manager virtual `+0xd0`; `RCX=manager`, `EDX=message ID`, `R8B=queue`. |
| Select message preset | `0x2399cf0` | Manager virtual `+0xd8`; takes message ID, preset index and queue flag. |
| Force state path | `0x2399c10` | Manager virtual `+0xc8`; `EDX=node ID`, `R8=optional data`, `R9B=flag`. |

For broadcast, queue=false reaches `0x1a488d0`. It loads instance
`+0x40`, constructs a message with ID at `+0xc`, type `0xa` and status
true, then calls `0x21fd490`. That routine iterates the definition's
registered recipients. Queue=true appends `{message ID, 0xffff}` through
`0x1a50220`.

`0x2399cf0` reaches `0x1a48950` for immediate processing. It selects a
preset message from the distributor's `+0x20` array through
`0x21fcb50`, then uses the same broadcaster. Its preset argument is not
established as a target state/node.

For forcing, `0x2399c10` operates on `*(manager+0xa0)` and calls
`0x1a4a7c0`. That routine searches enclosing state-machine structure
through `0x1a4bf70`, recursively handles ancestors, and calls
`0x22009c0` to select the matching child state.

An existing native caller is `0x239f7b0`; at `0x239f8aa..0x239f8c2` it
passes a 16-bit node ID and calls manager virtual `+0xc8` with `R9D=0`.
The precise meaning of the optional data/flag is not fully established.

Vehicle-specific message names, message IDs and forceable node IDs:
**unknown**. No riding-to-broadcast or riding-to-force-state call chain
was established. The recovered riding entry uses bool pulses.

### Export-name search

The inspected `AnimationManager_Exported*` names include variable
initializers/setters/getters, the bool trigger, and tag/event queries.
No matching named Request, Message or State setter export was found.

Relevant query exports:

| Export | RVA |
|---|---:|
| `GetAnimationEventID` | `0x23973d0` |
| `GetAnimationTagID` | `0x2397430` |
| `IsEventActive` | `0x2397490` |
| `IsTagActive` | `0x23974b0` |

Static evidence establishes the entry pulses and native APIs. Whether
those pulses seat the partner, which subset is sufficient, and reliable
entry/exit behavior remain untested.

## Weather replication follow-up

**Evidence:** Static only, build 13300582.

Executable SHA-256 verified:
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
PE headers, section mappings, exception records, metadata and imports were parsed directly; code was inspected with `x86_64-w64-mingw32-objdump`. All addresses below are **RVAs**, relative to image base `0x140000000`.

No game was launched, no process memory was inspected and no native function was called. Visible results, runtime object lifetimes and a safe complete state-transfer contract remain **unknown**.

The reported Episode 1/3 observation—hour 12, cycle disabled and no lighting change after setting the hour—is supplied live evidence, not independently verified by this static analysis.

### Two weather objects

Distinguish these objects:

| Object | Address | Evidence |
|---|---:|---|
| Forecast/map state, called **W** below | `*(image+0x7bf83b8)` | Allocated as `0x6a40` bytes at `0x2e0dcab`; constructor `0x2e04fd0` |
| Engine `DSWeatherSystem`, called **S** below | `*(image+0x578c150)` | Consumers check descriptor `0x4c77980`; descriptor `+0x40` names `DSWeatherSystem` |
| `DSWeatherSystem` vtable | `0x3e09690` | Slot 0 → `0x2e0c310`: `lea rax,[descriptor]; ret` |

**Correction to the earlier notes:** `0x7bf83b8` holds forecast/map state, rather than the typed `DSWeatherSystem` object. W’s constructor installs primary vtable `0x3e09410`, whose slot-0 getter identifies `StateObject`.

### Forecast generation and spatial rain

W contains four banks of 64 regional records:

```text
R(bank, region) = W + 0x8a0 + (bank*64 + region)*0x5c
bank           = int32(W+0x64a0)
active regions = uint64(W+0x48)
```

The constructor initializes 256 records at `0x2e05033..0x2e05050`. Record layout established by scheduler, query and serialization code:

| Record offset | Meaning |
|---|---|
| `+0x00` | Forecast-type integer |
| `+0x04`, `+0x08` | Schedule window boundaries |
| `+0x0c` | 32 generated forecast bytes |
| `+0x2c` | 32 effective forecast bytes, after additional processing |
| `+0x4c` | Additional control value |
| `+0x50`, `+0x54` | Evolving control/blend values |
| `+0x58` | Flags |

Important W fields:

| Offset | Established use |
|---|---|
| `+0x64a4` | Fractional clock accumulator |
| `+0x64a8` | Forecast clock |
| `+0x64ac`, `+0x64b0` | Forecast rebuild boundaries |
| `+0x64b4` | Forecast interval; constructor default `600.0` |
| `+0x64b8` | Countdown affecting clock advancement |
| `+0x6514`, `+0x6515` | Reset/rebuild controls |
| `+0x64d0` | Coarse scalar weather grid |
| `+0x64e0` | Spatially/temporally filtered scalar grid |
| `+0x64f0` | Final float4 map sampled by the existing reader |
| `+0x6a00` | Byte region-index map |
| `+0x90`, `+0x98` | Count/pointer for local weather influence records |

The scheduler/map producer is `0x2e183f0`. At `0x2e18431..0x2e1849f`, it adds elapsed time to the accumulator, calls `floorf` through `0x3b24d08`, conditionally advances the forecast clock, and retains the fractional remainder. Seconds are a reasonable inference from the elapsed-time path and interval, but the public reader’s units have not been independently verified live.

The normal forecast generation at `0x2e1875b..0x2e18856` computes a fixed arithmetic hash from interval-aligned forecast time and region index, then selects a forecast byte using the probability table at `0x4c77ed0`. **No mutable seed is read in this particular calculation.**

Forced forecast types have degenerate probability rows:

| Type | Name | Generated byte |
|---:|---|---:|
| 3 | RainyOnly | 2 |
| 4 | CloudyOnly | 1 |
| 5 | HeavyRainOnly | 3 |
| 6 | SunnyOnly | 0 |

Enum metadata is at `0x3e03fc0`; `14` means `Invalid(NotChange)`.

However, the complete pipeline is not determined by this hash:

- `0x2e1861c` and `0x2e1864c` call shared RNG `0x19051c0` in additional regional-control branches.
- That RNG reads/writes global `0x4f6bb40`, using `state = state*0x19660d + 0x3c6ef35f`.
- Those branches also consult manager `*(image+0x7bf57a0)`.
- `0x2e082a0` refreshes regional controls from additional world state.
- Effective forecasts and rain maps retain evolving blend/history values.

The byte region map determines which regional forecast applies at a location. `0x2e0c6b0` projects game x/y into W’s grid and returns `*(W+0x6a00)[cell]`. `0x2e0e430` constructs this map from a loaded resource or fallback data. `DSWeatherRegionResource` metadata identifies `MapWidth`, `MapHeight`, `OriginOffsetX/Y`, `MapScaleX/Y` and `MapData`.

The producer approaches regional target values in the coarse grid at `0x2e19340..0x2e1942d`, applies spatial filtering and temporal blending at `0x2e19461..0x2e196bb`, then resamples and writes float4 cells at `0x2e19790..0x2e19b45`.

Consequently, identical forecast type/time can still produce different **current** rain maps.

### Signed condition and rendering

The existing map getter remains:

```text
condition = 4 * bilinear_sample(final_map).z - 2
```

Lower values mean wetter conditions in the native classifier. `0x2e0c7f0` applies the `W+0x69e0` adjustment and an optional float bias, then returns:

| Adjusted condition | Return |
|---|---:|
| `> 0.5` | 0 |
| `[-0.5, 0.5]` | 1 |
| `[-1.5, -0.5)` | 2 |
| `< -1.5` | 3 |

The forced forecast rows and map producer support interpreting these as sunny/cloudy/rain/heavy rain. Their precise visible thresholds remain untested.

`0x2e1d600` samples the local player’s position and selects S’s weather state at `S+0x5b4`, incorporating encounter/world controls as well as the rain map. `EDSWeatherStateType` metadata at `0x3e04d58` separately names `Sunny`, `Cloudy`, `Rainny`, `RainnyBt`, `Knot`, `Subspace`, `HeavyRain`, `DarkCloudy` and `RainyBtTar`. These metadata values are not interchangeable with the zero-based internal state field.

`0x2e1c460` consumes the final float4 map for the rendering path. At `0x2e1c530`, it loads `W+0x64f0` and passes it onward with the rendering resource. Copying only `.z` would reproduce one scalar query, not all weather rendering inputs.

### Native setters and force candidates

These are Decima script registrations, not Windows PE exports.

| Export/candidate | RVA | Observed contract |
|---|---:|---|
| `weather::sSetWeatherOfRegion` | `0x18e9b10` | **No-op:** registered target is `ret 0` in this build |
| `weather::sSetForecastTypeOfRegion` | `0x2e1fce0` | RCX region-name string; EDX forecast type. Searches region names and changes one active-bank record |
| `weather::sSetForecastTypeOfRegionDirect` | `0x2e1fdd0` | CL region index; DL forecast type |
| `weather::sSetForecastTypeOfRegionDirectEx` | `0x2e1fe20` | CX area ID; DL region; R8B type. Applies only when the current area matches |
| `weather::sResetForecastTime` | `0x2e1fc80` | CL control byte; invalidates rebuild boundaries, sets rebuild controls |
| `weather::sSetStartControlFlags` | `0x2e1fed0` | Nonzero CL sets control bit 0 and countdown `0.2`; this is not a general rain-start function |
| `WeatherSystem_ExportedSetWeatherOverride` | `0x1acaf20` | RCX `WeatherSystem*`; RDX `const WeatherSetup*`; XMM2 float |
| `WeatherSystem_ExportedResetWeather` | `0x1acaf10` | RCX `WeatherSystem*`; sets byte `this+0x3a0` |

Weather registrations are at `0x2e00750..0x2e00be5`. Engine override/reset registrations are at `0x1a9aff1..0x1a9b046`.

For the direct forecast setter:

```text
0x2e1fde5: load bank from W+0x64a0
0x2e1fdfb: add bank*64, region and record-base adjustment
0x2e1fdfe: multiply by 0x5c
0x2e1fe02: record.type = requested type
0x2e1fe06: load record+4
0x2e1fe0b: record+8 = record+4
```

It rejects type 14, but does **not** establish bounds checking for arbitrary supplied region/type bytes. It invalidates a regional window; it does not immediately replace the final rain map.

`SetWeatherOverride` delegates to `0x1ac10a0` with an initial blend value of zero and the supplied float forwarded as another blend parameter. Metadata confirms `WeatherSystem*`, `const WeatherSetup*`, and `float`. The helper manages setup references and override records under a lock. A transition-duration interpretation of the float is an inference. Null setup disables existing entries in the selected override list. Ownership, restoration and interaction with DS-specific state selection remain unresolved.

Two additional native spatial-weather candidates were found:

```text
0x2e14f60(W, double_position*, float radius,
           float lifetime, owner_pointer, bool detach_owner)
0x2e14fa0(W, double_position*, float radius,
           float lifetime, owner_pointer, bool detach_owner)
```

Both call `0x2e15df0`:

- `0x2e14f60` supplies target `-1.0`, type 2: **rain candidate**.
- `0x2e14fa0` supplies target `+1.0`, type 0: **clear-weather candidate**.
- The helper projects the double position, scales radius, and inserts/updates a `0x30`-byte record in W’s influence list.
- Record `+0x18` is decremented and expired records are removed at `0x2e18bd0..0x2e18c39`, supporting the lifetime interpretation.
- `owner_pointer` is used as an identity key; the boolean can clear it.
- The map builder applies horizontal distance/radius falloff at `0x2e19960..0x2e199e5`.

These are stronger candidates for forcing local rain/clear weather than the no-op named setter. They are **not verified callable APIs**.

No separately named `StartRain`, `StopRain`, `StartTimefall` or `StopTimefall` export was found in the inspected ASCII registration-name search. This does not prove that no other forcing path exists.

### Thread and update-phase constraints

The forecast producer runs through a queued job:

```text
0x2e045a0: load W+0x6990; jump to 0x2e183f0
0x2e17edc..0x2e17eea: submit W+0x6998 job
```

The spatial influence helper and scheduler share a lock at `W+0x69a8`. Direct forecast setters contain no equivalent locking in the inspected bodies.

**Exact required thread/update phase is unknown.** A game-thread callback alone does not establish that the weather job is quiescent. Any implementation needs the native scheduling/lifetime contract; network-worker calls or unsynchronized field copies are unsupported.

### Save, story and BT coupling

Forecast state participates in serialization:

- Writer `0x2e1e990` writes forecast clock `W+0x64a8`, then all four banks of 64 records.
- `0x2e1ea45..0x2e1eafb` writes record type, boundaries, both 32-byte arrays and control fields.
- Reader `0x2e12520` restores clock and regional state, then requests rebuilding.
- The writer also serializes selected influence-list entries whose owner pointer is null, at `0x2e1eb74..0x2e1eca8`.

Thus forecast forcing and ownerless local-weather influences can enter save data. Restoring only the current map would not undo changed forecast records.

DS weather serialization also writes `S+0x274/+0x278`. The inspected version-5 read path consumes two floats without a visible corresponding store, so persistence of those two rendering fields across reload is **unknown**.

BT-related weather is not represented by ordinary precipitation alone:

- Catcher-side code at `0x2a57206` checks a resource byte at `+0xb7` before calling rain candidate `0x2e14f60`.
- Reflected metadata identifies resource offset `0xb7` as `IsDisableWeatherControl`.
- Other encounter paths call clear candidate `0x2e14fa0`.
- The DS weather selector consults encounter/world state and chooses separate BT/dark-rain states.
- `DSWeatherDarkRainEventInstance` methods at `0x32ced60` and `0x32cee20` update `S+0x278` from event curves.
- Weather-effect code emits the named runtime signal `DSDarkRainActive` at `0x3352951`.

This establishes **encounters controlling weather** and separate BT weather presentation. It does **not** establish the reverse implication. Whether forcing a rainy map or preset spawns/enables BTs remains **unknown**. No quest-advance call was identified in the short forecast setters, but indirect story/mission effects have not been excluded.

### Replication conclusion

**Seed plus forecast time is not an established synchronization solution.** Normal schedule generation has a deterministic time/region calculation, but the full weather pipeline also depends on mutable regional controls, shared RNG branches, local influence records, filtering history and encounter state.

Two candidate approaches remain:

1. **Replicate forecast inputs:** active bank/regions, forecast clock and timing controls, regional records and local influences. This still needs a complete reconstruction/reset contract for filtered maps and DS rendering controls.
2. **Replicate host-derived weather output:** final float4 rain map plus matching grid mapping, followed by the native rendering upload/refresh path. This avoids relying on forecast determinism, but job synchronization, renderer transitions, overrides and encounter-state precedence remain unresolved.

For matching only the existing read-only scalar query at one position, four `.z` samples and matching mapping dependencies suffice; `W+0x69e0` is additionally needed for the adjusted getter. **That is not sufficient evidence of matching visible rain/timefall.**

The next static/runtime work should establish the weather-job completion boundary and observe S, map channels, local influences and forecast records through an actual rain transition. No weather-writing implementation is justified by this analysis alone.

### Shared rain

**Evidence:** Live, 2026-11-09.

Implemented with the third approach the static pass named only as a candidate: the game's own local weather
influence. The host sends its map condition where it stands (`ds::Environment::rain`); a guest whose own map
disagrees at the host's position calls `0x2e14f60(W, &position, 150.0, 45.0, owner, false)` (rain; `0x2e14fa0` for
clear) on the game thread with a non-null owner (the save writer keeps only ownerless influences) and renews it every
15 s while the host stays wet (`mod/weather.cpp`). Live, one copy as guest outdoors in Episode 3 and the stand-in
host reporting -1.8: the guest's map at the porter went from 0 to -1.2, the game showed its "Timefall Storms" tip,
Sam pulled his hood up and the ground turned wet. With the host gone the influence lapsed and the map read 0 again
(about 100 s later). No fault record; real saves unchanged. Whether the forced rain can bring BTs is unknown (none
appeared in that run).

## Partner vehicle appearance, collision and wheels

**Evidence:** Static, follow-up.

Inspected build 13300582, SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
All addresses are RVAs relative to image base `0x140000000`. Static analysis only; no native calls or live validation.

### Variant and appearance are separate inputs

For both `DSVehicleTruck` and `DSVehicleMotorbike`:

| Location | Established meaning |
|---|---|
| Entity `+0x4c8`, u32 | Six-bit variant/configuration selector. |
| Entity `+0x664`, u16 | Retained appearance/customization word. |
| Entity `+0x8a8`, pointer | Linked vehicle GameActor, when present. |
| GameActor `+0x198`, u32, bits 22–27 | Actor’s variant selector. |
| GameActor `+0x1a2`, u16 | Actor’s appearance/customization word. |

Creator evidence:

```asm
0x2f5333c  lea   r9,[rsi+2]             ; appearance-word pointer
0x2f53340  shr   r8d,6
0x2f53347  and   r8d,0x3f               ; variant from descriptor word
0x2f535c1  mov   [rdi+0x4c8],ebp
0x2f535d4  call  [r8+0x228]
```

Concrete appearance implementations:

| Class | Entity vtable | Virtual `+0x228` |
|---|---:|---:|
| DSVehicleMotorbike | `0x3e25db8` | `0x2f80e00` |
| DSVehicleTruck | `0x3e26790` | `0x2f81400` |

The motorbike stores the supplied word at entity `+0x664` (`0x2f80e53`) and, when its GameActor exists, actor `+0x1a2` (`0x2f80e63`). The ordinary truck path reaches common routine `0x2f81790`, which performs the corresponding stores at `0x2f81a7a` and `0x2f81a8a`.

The ordinary initialization path independently establishes the actor-to-entity relationship:

```asm
0x2f77010  mov   rdx,[rsi+0x8a8]
0x2f77023  mov   eax,[rdx+0x198]
0x2f77029  shr   eax,22
0x2f7702c  and   eax,0x3f
0x2f77037  mov   [rsi+0x4c8],eax
...
0x2f77087  add   rdx,0x1a2
0x2f77091  call  [rax+0x228]
```

There is also a native copy precedent: wrapper `0x2f533a0` extracts `(actor+0x198 >> 22) & 0x3f`, resolves the source entity’s resource, and passes `actor+0x1a2` to the same pooled creator `0x2f534e0` (`0x2f533c2–0x2f53407`).

Thus the candidate read-only sampling and descriptor construction are:

```cpp
variant = read_u32(sourceVehicle + 0x4c8);
appearance = read_u16(sourceVehicle + 0x664);

// Require the pinned truck/bike class and variant < 64.
uint16_t descriptor[2] = {
    uint16_t(unitType | (variant << 6)), // truck 2; motorbike 3
    appearance
};
```

**Inference:** this reproduces ordinary player-vehicle customization more faithfully than `{unitType, 0}`. It has not been tested live. Matching appearance words do not establish matching entity resources for enemy or special configurations. The native copy wrapper uses the source resource; `0x2f532c0` instead selects from the unit table.

### What the appearance word selects

Common routine `0x2f81790` calls entity virtuals `+0x158` and `+0x160` before retaining the complete word:

```asm
0x2f81a5a  call  [rax+0x158]
0x2f81a69  call  [rax+0x160]
```

| Class | Word bits 0–5, virtual `+0x158` | Word bits 6–11, virtual `+0x160` |
|---|---:|---:|
| Motorbike | `0x2f82690` | `0x2f827f0` |
| Truck | `0x2f82750` | `0x2f828d0` |

These routines extract six-bit indices and call `0x2b96220(entity, &materialSelectorHash, index)`. That helper finds a model material selector, converts the integer index to float, and updates its material parameter.

For the non-broken ordinary truck:

- Low six bits reach selectors `0x4ab08872`, `0x3bd8a365`, and `0x182eff2d`.
- Bits 6–11 reach selector `0x6fd0472a`.
- The motorbike uses `0x4ab08872`/`0x3bd8a365` for the low channel and `0x0bf2faea`/`0x2ac3b3f5` for the next channel.

**Inference:** these are colour channels, likely primary/secondary. Their exact primary/secondary ordering and colour-index mapping remain **unknown**.

Additional established branches:

- Low-channel values `30` and `31` select resource fields `GoldApv` and `SilverApv` (`resource+0x1f8/+0x200`) in `0x2f81790`; broken variants use `BrokenGoldApv`/`BrokenSilverApv` (`+0x210/+0x218`).
- The truck’s enemy branch is selected through resource virtual `+0xb8`, getter `0x2f6f7a0`, which reads reflected field `IsEnemy` at resource `+0x30c`. This branch accepts low-channel indices below 10 and follows a different material path.
- Preserve the complete u16 appearance word. The reviewed channel consumers do not establish the meaning of its upper four bits.

The reflected `VehicleEntityResource.PaintResource` field at **resource `+0x1d8` is weathering configuration**. Its target `DSVehiclePaintResource`, descriptor `0x4ca5a60`, contains `MudHeight`, `MudFade`, `MudSpeed`, `TarSpeed`, `SnowSpeed`, and related fields. It is not the established source of the selected green colour.

UI reflection corroborates indexed customization:

- `DSUIVehicleCustomizeColor`, descriptor `0x4cd4bb0`, contains `ShaderColorIndex` at `+0`, `PaletteColor` at `+4`, and default/primary-only flags.
- `DSUIVehicleCustomizeResource`, descriptor `0x4cd1870`, contains named colour records, including `CustomizeColor_GRASS_GREEN` at `+0xf0`.

Those are resource-layout offsets, not green’s shader index. The actual index for the supplied live green truck is **unknown**; copying its retained appearance word avoids guessing it.

Variant is broader than colour: truck variant 6 selects reflected `HalflifeApv` at resource `+0x2b0`; bike variant 3 selects `RideTypeApv`/`BrokenRideTypeApv`; bike variant 8 can create `HitchCarrier`. Variant 7 also selects the wrapper’s alternate unit-resource path. A complete variant enumeration remains **unknown**.

### Collision setup and mode-1 playback

The skipped function starts at `0x2f73170`. Its early checks skip setup when flag `0x08000000` is set or entity `+0x330` is already non-null.

The reviewed block does not simply create one collision component:

| RVA | Established action |
|---|---|
| `0x2f731e4–0x2f731f4` | Obtains an existing model collision instance through `0x234dcd0`; caches it at entity `+0x340/+0x358`. |
| `0x2f73280` | Calls vehicle virtual `+0x250` to obtain pose data. |
| `0x2f73294` | Calls vehicle virtual `+0x150`, constructing vehicle-physics state at entity `+0x330`. |
| `0x2f732ff` | Calls `0x2f688e0` with motion type 3; retains an auxiliary collision instance at entity `+0x348`. |
| `0x2f73580–0x2f73596` | Passes the primary body to `0x23d3a00(..., true)` and sets entity `+0x564` bit 3. |

`0x234dcd0` forwards to model helper `0x2390260`, which searches model entries for an existing collision instance. `PhysicsCollisionInstance` is identified by descriptor `0x48c7d50`, getter `0x1c3ee90`, vtable `0x3bdde88`.

Concrete virtual `+0x150` implementations:

- Truck: `0x2f6e0e0`; allocates a `0x170`-byte object, constructs it with `0x1c145e0`, stores it at `+0x330`, initializes it with the primary body through `0x1c20970`, and registers it through `0x1c174c0`. It also creates an auxiliary keyframed collision instance retained at truck `+0xcd0`.
- Motorbike: `0x2f6dc30`; creates an auxiliary keyframed instance retained at `+0xd00`, constructs a `0x1f0`-byte vehicle-physics object through `0x1c146f0`, and initializes it with `0x1c20a60`.

The exact class names of those vehicle-physics objects remain **unknown**.

`EPhysicsMotionType`, descriptor `0x48c6578`, establishes:

```text
1 = Dynamic
2 = Keyframed
3 = Static
```

For `PhysicsCollisionInstance`, virtual `+0xe8` resolves to `0x1be4fd0`:

```asm
0x1be4fd0  mov [rcx+0x5c],edx
0x1be4fd3  jmp 0x1c3b590
```

The latter applies the selected motion type to the physics body.

Crucially, an existing native caller updates the collision body separately from the mode-1 mover:

```asm
0x2fa5a02  mov  rcx,[rdi+0x340]
0x2fa5a09  lea  rdx,[rdi+0x8f8]       ; WorldTransform
0x2fa5a10  xor  r8d,r8d
0x2fa5a19  call [rax+0xb0]            ; collision transform
0x2fa5a1f  mov  rcx,[rdi+0xb0]
0x2fa5a26  lea  rdx,[rdi+0x8f8]
0x2fa5a2d  call 0x2f801b0             ; mover target
```

Collision virtual `+0xb0` resolves to `0x1c46ee0`. Mode 1 itself reaches `0x22e97f0`, which updates the entity transform and dirty flag.

**Candidate, untested:** retain the pooled suppression flags, acquire the model’s primary collision instance, select Keyframed motion, establish its activation/filtering, and update its collision transform alongside each mover target. This could avoid constructing the ordinary driving simulation.

**A sufficient minimal recipe is unknown.** The pooled instance’s body availability, activation, collision filtering against the porter, teardown ownership, and persistence behavior were not established. Calling the entire skipped setup would construct normal vehicle-physics state and auxiliary bodies; it is not a proven static display-body solution. No claim of infeasibility is established either.

### Wheel rotation and steering

The reviewed native wheel-pose paths consume vehicle-physics state:

- Bike update `0x2fa3370`, called at `0x2f9d1fd`, reads entity `+0x330`.
- At `0x2fa39ed`, it calls `0x1c1e6a0` to obtain per-wheel orientations. That helper reads `*(physics+0x28)+0x88`, uses wheel-record stride `0xc0`, and derives orientations from record `+0x70/+0xa8`.
- At `0x2fa3a2b`, it calls `0x1c1dd10` for per-wheel positions/contact state from the physics structures.
- Bike resource fields `FrontWheelLeftIndex`, `FrontWheelRightIndex`, `BackWheelIndex`, and `HandleIndex` occupy `+0x2e8..+0x2f4`; they identify bones, not current wheel angles.
- Entity `+0x58c` feeds the seated porter’s `Turn_Heading` animation calculation. That does not establish it as a sufficient wheel-visual setter.

**Conclusion:** the reviewed wheel visuals depend on physics-derived pose data. A supported scalar wheel-spin/steer field or physics-free setter for pooled display vehicles is **unknown**. Direct bone-pose playback is a possible separate approach, but its update phase and overwrite behavior are UNVERIFIED.

### The partner's vehicle paint

**Evidence:** Live, 2026-11-09.

The reader takes the riding vehicle's variant (`+0x4c8`) and paint word (`+0x664`); the vehicle block carries them
(byte 97, bytes 112-113) and the partner's world passes them to the creator as `type | variant << 6` and the data
word, as the game's copy wrapper `0x2f533a0` does. Only ordinary looks are copied (variant 0 for a truck, 0 or 1 for
the bike, both colour channels below 30): anything else is drawn in the default finish. Live, two copies: the driver's
green truck had paint word `0x04d3` (both channels 19); the partner's truck in the other world got the same word and
drove up the ramp green instead of unpainted grey.

## Carried cargo mesh realization and native slot insertion

**Evidence:** Static, follow-up.

Pinned executable SHA-256:
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
PE headers and section mappings parsed independently; image base `0x140000000`.
All addresses below are **RVAs**. Evidence comes from
`x86_64-w64-mingw32-objdump -d -M intel`; nothing was called.

### Corrections to the previous layout

**Record `+0x90` points to its slot, not directly to its carrier.**
The slot points back to the carrier at `+0x28`.

The native stack append routine `0x2c2b530` establishes this chain:

```asm
; r14 = stack, rsi = cargo record
2c2b60e  mov r15,[r14+0xc0]       ; stack's slot
2c2b615  mov rax,[r15+0x28]       ; slot's carrier
2c2b619  movzx r13d,byte [r15]    ; carrier type
2c2b61d  mov edi,[rax+0x38]       ; carrier ID
2c2b63c  mov [rsi+0x80],r13b
2c2b643  mov [rsi+0x84],edi
2c2b649  mov [rsi+0x90],r15
```

Consequences:

- `carry_visual.cpp::readCarried` currently compares record `+0x90` with the
  carrier. Normally inserted records would fail this check. Validate against the
  current slot, then validate slot `+0x28` against the carrier.
- Record `+0x84` is written with the current carrier ID on this path. It must not
  be treated as an independently stable cargo identity.
- Slot `+0x04` is accumulated cargo **volume units**, rather than a literal case
  count. Insertion adds the volume result there; slot `+0x0c` increments once per
  appended record.

The executable also scans **`0x1e98` records (7,832)**, exceeding the reader’s
511-entry bound. For example, `0x2c55180`:

```asm
2c55183  lea rax,[rcx+0x38]       ; first record +0x18
2c551a1  add rax,0x240
2c551a7  cmp r8,0x1e98
...
2c551b6  lea rcx,[rax+rax*8]
2c551ba  shl rcx,6               ; index * 0x240
2c551be  lea rax,[r10+0x20]
```

This establishes the native scan extent, not how many records are occupied.

### What draws ordinary cases

The cargo code realizes a **`DSAnimatingSkinnedMeshInstance`** and retains its
pointer at **record `+0x148`**. An entity is not required by this branch.

Type evidence: getter `0x2c5d2a0` resolves descriptor `0x4c36e70`, whose name at
descriptor `+0x40` is `DSAnimatingSkinnedMeshInstance`. Its constructor
`0x2c1fd40` installs the RTTI-bearing interface vtable `0x3dd92d0` at object
`+0x168`; the full allocation size in the descriptor is `0x1e0`.

The relevant realization path is:

| RVA | Observed behavior |
|---|---|
| `0x2c47b50` area | Enumerates a carrier’s records through `0x2c53340`; calls `0x2c488c0` for eligible records at `0x2c47c4e`. |
| `0x2c488c0` | Returns an existing record `+0x148` instance; refuses category byte `+0x20 == 5`; selects resources and builds a mesh instance. |
| `0x2c5acc0` | Selects the model resource from the item definition and variant flag. |
| `0x2cd4660` | Allocates and initializes `DSAnimatingSkinnedMeshInstance` from a visual parameter structure. |
| `0x2c49328` | Stores the resulting instance at record `+0x148`. |
| `0x2c4e6b0` | Releases the instance through virtual `+0x80`, clears record `+0x148`, and handles additional visual objects. |

Concrete realization evidence:

```asm
2c48931  mov rax,[rdi+0x148]      ; existing instance
...
2c48978  mov rdx,[rdi+0x28]       ; DSGameBaggageListItem
2c4897f  shr r8d,5
2c4898b  and r8b,1               ; record +0x204 bit 5 variant
2c489a0  call 2c5acc0
...
2c489e5  mov rax,[rsi+0x30]      ; selected resource's loaded object
2c48a6e  mov [r14],rax           ; visual parameter +0
...
2c48cb5  mov rcx,r14
2c48cb8  call 2cd4660
...
2c49328  mov [rdi+0x148],rbx
```

**Inference:** this explains ordinary cases being visible without corresponding
cargo entities. Whether the renderer ultimately batches them into GPU instanced
draw calls is **unknown**; the established object is a mesh instance per realized
record.

There is also a separate queued visual path:

- `0x2c49b90` maintains record-keyed entries of stride `0x28` at manager
  `+0x46da10/+0x46da18`, each containing visual descriptions of stride `0x150`.
- `0x2c4a1e0` fills a description, including record pointer at description
  `+0x110`, then submits it through `0x32f7980` using global `0x7c09dd8`.
- Submission writes a handle at description `+0x148`.
- `0x32f4fc4` also calls `0x2cd4660`.

The queued path’s exact role in ordinary rendering versus visual transitions or
effects is **unknown**. Do not equate it with the permanent record `+0x148`
instance path.

### Where model and size come from

`DSBaggage2Config` RTTI establishes:

- `ModelResources`: config `+0x198` array, pointer at `+0x1a0`.
- `DeadBodyBagModelResources`: config `+0x250`.
- Manager `+0x08` points to the config used by model selection.

`DSGameBaggageListItem` RTTI establishes:

| Offset | Field |
|---:|---|
| `+0x3b` | `TypeOfCase` |
| `+0x3c` | `TypeOfContentsDamage` |
| `+0x3e` | `TypeOfVolume` |
| `+0x50` | `Weight` |

Selector `0x2c5acc0(manager,item,variant)` first searches the manager’s additional
asset list at `+0x46dfb0/+0x46dfb8`, matching item definition `+0x34`. A matching
asset can supply its model at `+0x38`. Otherwise it calls
`0x2c5ad70(config,item,variant)`.

The fallback selects model entries using case type, volume type, damage type,
specific definition hashes and the variant flag. In its generic volume branch,
volume values 0/1/2 select array byte offsets `0x08/0x10/0x18`, or
`0x20/0x28/0x30` for the variant; volume 3 selects `+0x68`. Special-case branches
override these choices.

`0x2c563a0(record)` converts ordinary volume values 0/1/2/3/4 to
**1/2/4/6/8 volume units**, with a case-type exception returning 8.

Resource lifetime matters: `0x2c6b8d0` walks the 31 model entries, takes each
resource’s `+0x30`, and registers it through `0x2dcd770` with argument 5.
**Inference:** the normal path expects resource/streaming setup before mesh
construction. Safe reproduction of that lifetime contract is **unknown**;
a model pointer alone is insufficient evidence of readiness.

### Native insertion calls

Two slot-level wrappers are established:

```cpp
// Inferred names; Microsoft x64 ABI.
bool insertInlineBatch(Slot* slot, InlineBatch* batch,
                       int placementMode, bool realize); // RVA 0x2c7dd50

bool insertPointerArray(Slot* slot, PointerArray* records,
                        int placementMode, bool realize); // RVA 0x2c7dde0
```

Observed contracts:

- Inline batch: signed count at `+0x00`, inline record pointers beginning
  `+0x10`.
- Pointer array: signed count at `+0x00`, array pointer at `+0x08`.
- Both wrappers enter slot `+0x78` and return the worker’s boolean.
- `0x2c7dd50` calls worker `0x2c7e280`.
- `0x2c7dde0` calls `0x2c7e9b0`, which converts the pointer array into an inline
  batch and calls `0x2c7e280`.
- Calls at `0x2cffd6a`, `0x2cffd7d` and `0x2cffdb6` demonstrate native use.
- Exact placement-mode meanings remain **unknown**. Native callers use 0 and 2.
- The final boolean is combined with slot eligibility at
  `0x2c7e2be–0x2c7e2ca`, then reaches the append routine’s mesh-realization gate.
  “Realize” is an inferred name.

Worker `0x2c7e280` checks compatibility through `0x2cd22c0`, checks record
location byte `+0x21` for 1 or 8, chooses or allocates stacks, and calls
`0x2c2b530(stack,record,realize,-1)`.

The append routine:

- inserts into stack `+0x10/+0x18`;
- updates stack volume `+0x34` and weight `+0x38`;
- updates slot volume `+0x04`, weight `+0x14`, and count `+0x0c`;
- updates carrier volume `+0x04` and weight `+0x0c`;
- writes record carrier type `+0x80`, carrier ID `+0x84`, and slot `+0x90`;
- changes applicable record locations to 2;
- can call `0x2c488c0` to realize the mesh;
- subsequently calls global cargo bookkeeping.

These are gameplay mutations. Slot locking does not establish arbitrary-thread
safety. The exact permitted thread/job phase is **unknown**; retain the game-thread
mutation boundary and do not invoke them from the networking worker.

### Requirements and remaining risks for a display carrier

Established layout requirements beyond the existing empty carrier include:

| Object | Fields consumed by the native path |
|---|---|
| Slot | carrier type `+0x00`, slot type `+0x01`, counters above, stack array `+0x18/+0x20`, carrier backpointer `+0x28`, initialized lock `+0x78` |
| Stack | shape/capacity pointer `+0x00`, record array `+0x10/+0x18`, volume `+0x34`, weight `+0x38`, slot backpointer `+0xc0`, flags near `+0xf0` |
| Record | valid item definition `+0x28`, state/location, initialized lock `+0x210`, holder fields and visual lifetime state |

`0x2c4bd90` creates a slot-appropriate stack and writes stack `+0xc0` at
`0x2c4bf1b`. A zeroed stack is therefore not an established substitute.

**Minimal sufficient initialization is unknown.** Merely inserting N pointers
into the copied backpack’s slot arrays is not proven to trigger realization or
maintain moving case transforms. The complete stack-to-world transform update
chain remains unresolved.

**Mod-owned records:** the mesh factory itself accepts visual parameters rather
than requiring a manager-table address. That is a candidate route for independent
visuals. However, native carrier insertion reaches global cargo systems, carrier
IDs, counters and record bookkeeping. Safe use with mod-owned records is
**unknown**.

**Allocation/free:** creation requests reach `0x2c470e0` through queue processing
(`0x2c957da`); this stages work and returns no demonstrated synchronous
allocate-and-attach contract. A safe record allocator/free pair for an arbitrary
display carrier was **not established**. The existing `DeleteBaggage` queue path
addresses the manager’s records by index and is not a destructor for external
records.

**Persistence and delivery risks:** native insertion changes actual carried
state and weight. Record reset `0x2ca4710` also constructs an actor ID from
record `+0xd4` and calls actor-registry removal. Consequently, bypassing manager
ownership can leave stale visual/actor references; using real manager records
can affect inventory queries and saved cargo. Exact save exclusion and
delivery/order side effects are **unknown**.

The most promising visual-only follow-up is the
`0x2cd4660` mesh-instance construction path with correctly retained resources and
explicit transform/lifetime management. It remains an untested candidate,
not a ready-to-call implementation.

## Visual-only cargo stack on the partner body

**Evidence:** Static, recipe.

Pinned executable SHA-256: `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. All addresses below are **RVAs**, image base `0x140000000`.

**Established** means supported by the cited disassembly or executable data. **Inferred** identifies the proposed record-free use. Nothing described here was called in the game.

### Creation and draw registration

**Established:** `0x2cd4660` allocates and fills the mesh instance; it does **not** complete scene registration. The native caller subsequently sends `MsgInit`:

```asm
2c48cb5  mov rcx,r14
2c48cb8  call 2cd4660
...
2c48cc8  lea rax,[3ba7b28]       ; MsgInit vtable
...
2c48cf8  call 19f4ae0           ; reflected message dispatch
```

The instance descriptor’s message table at `0x4c36f30` maps `MsgInit`, descriptor `0x486b1c0`, to thunk `0x2cdedf0`, which jumps to **`0x2c6f3b0(instance, message)`**.

**Established:** this initializer creates a `DSMovableSkinnedMeshInstance`, stores it at instance `+0x48`, initializes its transform, and registers its scene interface:

```asm
2c6f439  lea rcx,[4bab4f0]      ; DSMovableSkinnedMeshInstance
2c6f440  call 19f12f0
...
2c6f476  mov [rsi+48],rbx
...
2c6f65d  lea rdx,[rsi+b0]       ; initial transform
2c6f675  call 1e0b020
...
2c6f90f  mov rcx,[578c130]      ; scene interface
2c6f91b  mov rax,[rsi+48]
2c6f925  lea rdx,[rax+60]
2c6f92d  call [r8+28]           ; scene add
```

**Established:** `MsgInit` is `0x10` bytes, alignment 8. Native construction sets its vtable to `base+0x3ba7b28` and byte `+8` to zero; the remaining bytes can be zero-initialized.

**Inferred minimal creation sequence:**

1. Select and validate a loaded ordinary case model as described below.
2. Fill the visual parameter block below, using a valid initial world transform.
3. Call `0x2cd4660(&parameters)`.
4. Send `MsgInit`, either through the native reflected dispatch or its established handler `0x2c6f3b0(instance,&message)`.
5. Apply the initial transform through virtual `+0x78`.
6. Match the carried mesh’s finishing calls: virtual `+0x88(instance,4)`, `+0xa0(instance,9)`, then `+0x90(instance,true)`.

The finishing calls are established at `0x2c4978a–0x2c497c8`; their complete rendering semantics remain unknown.

### Visual parameter block

**Established:** the ordinary local block is **`0xa8` bytes**, initially zeroed at `0x2c489a5–0x2c489b8`. Its base is `rsp+0x2c0`. The following table covers its initialization and changes before the factory call. Unnamed fields retain offset names deliberately.

| Offset | Representation | Native initialization/source |
|---:|---|---|
| `+00` | pointer | Selected `ModelResource`’s loaded object at resource `+30`; `0x2c489e5`, `0x2c48a6e`. |
| `+08` | pointer | Initially null. Usually result of `0x2c541d0(manager,item,variant)`; case type `0xb` on carrier type `0xc` instead uses the pointer reached through config `+2b8`, then `+0`. `0x2c48b30–0x2c48b7a`. |
| `+10` | pointer | Null; optional override for instance `+30`, consumed only when nonnull. |
| `+18` | pointer | Null; optional override for instance `+40`, consumed only when nonnull. |
| `+20` | three doubles | Initial position, zero locally. |
| `+38` | nine floats | Initial basis, identity copied from `0x4591d70/0x4591d90`. |
| `+5c` | four bytes | Zero padding after the basis. |
| `+60` | 16-byte array header | Initially empty; count/capacity and pointer to 32-bit values. Conditional additions described below. |
| `+70` | 16-byte array header | Empty locally. |
| `+80` | `u32` | Initially `7`; becomes `2` for carrier type 1. |
| `+84` | `u32` | `0xffffffff`, loaded from `0x4563070`. |
| `+88` | byte | Initially 0; becomes 1 for carrier type 1. |
| `+89` | byte | Initially 0. Set to 1 unless the checks at `0x2c48c50–0x2c48c81` preserve zero; a further global predicate can set it at `0x2c48ca0`. |
| `+8a..+8c` | bytes | Zero locally. |
| `+8d` | byte | Set to 1 at `0x2c48a71`. |
| `+8e..+90` | bytes | Zero locally. |
| `+91..+97` | padding | Zero locally. |
| `+98` | pointer | Normally null. Special case type `0xa`, player hand slots, can select config `+230 -> +28 -> +18/+20`; `0x2c48ad1–0x2c48b22`. |
| `+a0` | byte | 1. |
| `+a1..+a7` | padding | Zero locally. |

**Established:** when record `+34 <= 0`, native code appends to `+60`:

- One of `0x4f2c5f8b`, `0x72d62591`, or `0x05064ba2`, selected by damage/case/volume fields.
- `0x2b3df951` for damage type 3, otherwise the value at `0x4c35d5c`.
- If predicate `0x2c63710(record)` succeeds, also `0x039e5aaa` and `0x616756be`.

Evidence: `0x2c48b7e–0x2c48c4c`; append helper `0x26867c0` copies one 32-bit value. The meanings of these identifiers are unknown.

**Established:** a caller-supplied parameter pointer replaces `r14` at `0x2c489e9`. Consequently, the local initialization does not establish defaults for that external block.

**Established factory mapping:** `0x2cd4660` copies position/basis to instance `+b0/+c8`, the arrays to `+90/+a0`, and:

```text
parameter +80 → instance +158
          +84 →          +13c
          +88 →          +15c
          +89 →          +15f
          +8a →          +161
          +8b →          +162
          +8c →          +163
          +8e →          +160
          +8f →          +166
          +90 →          +167
          +98 →          +188
          +a0 →          +1da
```

Evidence: `0x2cd46e4–0x2cd47d7`.

### Keeping the instance independent of cargo and physics

**Established:** none of this block’s ordinary fields receives a record, carrier or slot pointer. The factory consumes model/resource data and visual parameters.

**Established:** the cargo wrapper introduces a record association **after** initialization:

```asm
2c48d0a  mov rcx,[rbx+50]
...
2c48d16  lea rax,[rdi+8]        ; record interface
2c48d1e  mov [rcx+60],rax
```

Instance `+50` is a **`PhysicsCollisionInstance`**, established by descriptor `0x48c7d50` used in `0x2c47560`.

**Established:** parameter `+89=1` sets instance `+15f`, suppressing that collision-instance creation:

```asm
2cd46ed  mov byte [rbx+15f],1
...
2c6ed06  cmp qword [rcx+40],0
2c6ed0e  je ...
2c6ed10  cmp byte [rcx+15f],0
2c6ed17  jne ...
2c6ed19  call 2c47560
```

**Inferred minimal settings:** zero the block, set the model, transform, `+80=2`, `+84=-1`, `+88=1`, **`+89=1`**, `+8d=1`, and `+a0=1`. Leave `+08`, overrides, arrays, `+98` and animation-related bytes zero.

**Inferred restriction:** initially accept only models whose loaded object has an empty child-model list at `+d0`. `MsgInit` traverses this list through `0x2c70900`; child creation does not visibly copy the parent’s collision-suppression byte in the inspected assignment sequence. Root suppression alone therefore does not establish that an arbitrary compound resource is entirely collision-free.

**Established, bounded conclusion:** the inspected factory, transform setter and mesh update handler do not require a cargo record/carrier argument. The native collision owner rewrite above supplies the demonstrated record reference. Exhaustive behavior of arbitrary resource children and deeper renderer callbacks remains unknown.

### Per-frame transform and update

**Established:** the transform passed to the instance is:

```cpp
struct Transform60 {
    double position[3];     // +00
    float basis[9];         // +18, tightly packed
};                          // 0x3c bytes
```

Virtual **`+0x70`**, implementation **`0x2cb2a70(instance,&world)`**, writes the current transform:

```asm
2cb2aab  vmovups xmm0,[rdx]
2cb2aaf  vmovups [rcx+f0],xmm0
2cb2ab7  vmovsd xmm1,[rdx+10]
2cb2abc  vmovsd [rcx+100],xmm1
...
2cb2ade  vmovups ymm0,[rdx+18]
2cb2ae2  vmovups [rcx+108],ymm0
2cb2ae6  mov eax,[rdx+38]
2cb2ae9  mov [rcx+128],eax
...
2cb2af8  call 1e0b020          ; update underlying render instance
...
2cb2bd0  call 1c82920          ; bounds/spatial update
```

**Established:** on its first placement, `+0x70` dispatches to virtual **`+0x78`**, implementation `0x2cb32a0`. That implementation performs unconditional placement and marks instance `+15e=1`. Child meshes receive composed transforms through `0x2c56ba0`.

**Established native carried path:** slot update **`0x2ccb240`**, called by carrier update `0x2ccdbd0`, walks each stack and record. It collects record `+148`, constructs the case world transform, calls virtual `+70`, and stores the same transform back into record `+38`:

```asm
2ccc526  mov rdx,[r14+148]      ; mesh
...
2ccd262  lea r8,[rsp+920]       ; case-local placement
2ccd272  lea rcx,[rsp+970]      ; stack/model transform
2ccd27d  call 1ae4bd0           ; compose → rsp+c90
...
2ccd2c0  mov rcx,[rbx]
2ccd2c3  lea rdx,[rsp+c90]
2ccd2ce  call [rax+70]
...
2ccd2fb  vmovups [r14+38],xmm0
2ccd301  vmovsd [r14+48],xmm1
```

**Established inputs to native placement:**

- Stack `+3c`: helper identifier.
- Stack `+40`: local stack transform.
- Stack `+80`: cached/current placement transform.
- Stack `+c8`: optional preceding/supporting stack.
- Stack flags `+f0/+f1`: choose direct placement, helper variants and other paths.
- Holder’s `SkinnedModel` component: lookup with descriptor `0x4b132c0`, then component `+40`.
- Helper query **`0x23a80f0(model,&helperId,&matrix64,0)`**.
- Matrix conversion **`0x19c7000(&transform60,&matrix64)`**.
- Transform composition **`0x1ae4bd0(&parent,&output,&local)`**.

Evidence: `0x2ccb543–0x2ccb7dd`, `0x2cccd42–0x2ccd14c`. The helper query returns a boolean; failed lookup must be handled.

**Established:** the default player BackPack helper identifier is **`0x024334b7`**, stored at RVA `0x4c3a0bc`. The player-slot constructor selects it for slot type 1 at `0x2c4c8a1–0x2c4c95b`, `0x2c4d26b–0x2c4d27d`. Its string name was not established.

**Established:** native carried visuals also receive an update through **`0x2c75980(instance,&MsgUpdate)`**, called at `0x2ccdb10`. This updates the render instance, recursively updates children and optionally performs animation work.

`MsgUpdate` is `0x28` bytes, alignment 8. Native construction at `0x2ccd5ff–0x2ccd64a` supplies:

```text
+00 vtable = base+0x3badf50
+08 byte = 0
+10 u32 = 0
+18 u64 = 0xffefffffffffffff
+20 u32 = 0
+24 float = frame delta
```

**Inferred frame sequence:** resolve the partner’s current helper matrix after its pose is available; compose partner world transform, helper transform, mod-owned stack placement and case placement; call mesh virtual `+70`; then call `0x2c75980` with the update message. All placement state can live in mod-owned memory.

### Stack spacing

**Established:** native placement uses **accumulated volume below the case**, not its ordinal index. The slot updater starts the accumulator at zero, passes it to `0x2c5b010`, and adds each case’s volume afterward:

```asm
2ccc4b4  xor ebx,ebx
...
2ccd0e9  movzx r9d,byte [rsp+44] ; accumulated volume
2ccd0f7  movzx r8d,byte [rsp+28] ; this case's volume
2ccd0fd  mov rcx,[r12]           ; placement shape
2ccd104  call 2c5b010
...
2ccdb7e  add ebx,[rsp+28]
```

**Established:** `0x2c5b010(shape,out,caseVolume,volumeBelow)` scans four entries at shape `+28`, stride `0x30`. Each entry contains:

| Offset | Meaning |
|---:|---|
| `+00` | Case-volume key, byte |
| `+01` | Volume-below key, byte |
| `+10/+14/+18` | Three float translation components |
| `+20/+24/+28` | Three float rotation inputs |

It converts these into `Transform60`; no matching entry returns identity. Evidence: `0x2c5b02b–0x2c5b1ae`. These are packed arrangements, so total stack `+34` volume is **not a height in metres**.

**Established:** ordinary case dimension constants, initialized by `0x1891fb0`, `0x1892170`, `0x1892190`, `0x18921b0`, are:

| Volume units | Model-space dimensions |
|---:|---|
| 1 | `(0.382, 0.132, 0.274)` |
| 2 | `(0.382, 0.132, 0.548)` |
| 4 | `(0.382, 0.264, 0.548)` |
| 6 | `(0.382, 0.396, 0.548)` |

**Established:** native backpack placement separates neighboring stacks using half of each stack’s dimension in the **second local axis**, then adds the resulting negative-axis translation. Evidence: `0x2c4cf22–0x2c4cff8`, `0x2c4d154–0x2c4d258`. Native packing also rotates cases and changes depth offsets.

**Inferred simplest N-case display:** use one case per layer, retain one chosen case orientation, and separate layer centers by half the preceding height plus half the next height:

```text
center[0] = chosen anchor
center[k+1] = center[k] - localAxisY * (height[k] + height[k+1]) / 2
```

For identical ordinary medium cases, the separation is `0.132` model-space units. Compose this local axis through the helper/body transform; do not apply it directly to world Y.

This supplies a simple visual stack without reproducing native packed layouts. Exact model pivot alignment and the desired anchor offset remain visually UNVERIFIED. Special cases, body bags and volume-8 objects need separate treatment.

### Model selection and retention

**Established callable contract, Microsoft x64 ABI:**

```cpp
ModelResource* selectCaseModel(
    Manager* manager, ItemDefinition* item, bool variant);
// RVA 0x2c5acc0; RCX, RDX, R8B; result RAX.
```

It searches additional assets by item `+34`, returns a matching nonnull asset `+38`, or calls `0x2c5ad70(manager->config,item,variant)`. The inspected selector only reads these objects; it performs no allocation, loading, cargo insertion or reference acquisition. Evidence: `0x2c5accf–0x2c5ad5a`.

**Established:** the return is the **resource wrapper**, not its loaded object. Creation uses wrapper `+30`. The fallback reads item `+34`, `+3b`, `+3c`, `+3e` and the variant flag. Its complete implementation is `0x2c5ad70–0x2c5afbb`; ordinary generic choices are config model-array indices 1/2/3, or 4/5/6 for the variant, with volume 3 choosing index 13. Special case types and definition hashes override these choices.

**Established:** the 31 default model resources are **not permanently retained merely because config was once loaded**:

- Registration skips null wrapper `+30` and calls `0x2dcd770(streamingManager,loadedObject,5)`: `0x2c6b8d0–0x2c6b905`.
- A matching removal path walks the same 31 entries, calls `0x2dcdae0(...,5)`, and clears manager config `+8`: **`0x2c6d9b0–0x2c6da35`**.
- Registration maintains entries keyed by object identifiers `+8/+10`, increments entry `+18`, and issues requests through `0x22b6e50`: `0x2dcd904–0x2dcd9b5`.
- Removal decrements `+18` and releases request data when it reaches zero: `0x2dcdb54–0x2dcdc20`.

**Established:** the mesh’s own retention settings are balanced. With parameter `+88=1` and `+80=2`, initialization registers its model with request category 2 and sets instance `+15d`; the destructor unregisters it. Evidence: `0x2c6ef4b–0x2c6ef7c`, `0x2c2501f–0x2c25060`.

**Inferred requirement:** validate the selected wrapper, loaded object and factory-required nested model data before creation; keep ownership valid throughout the instance lifetime. A nonnull config array entry is insufficient. These routines do not establish synchronous GPU readiness or a complete lifetime guarantee for a cached raw loaded-object pointer.

### Removal

**Established:** release the owned mesh once through **virtual `+0x80`**. It reaches `0x2c4dee0`, the deleting-destructor path through the RTTI interface at `+168`, and destructor `0x2c253e0`.

The destructor removes the render instance from the scene:

```asm
2c25412  mov rdx,[rcx+48]
...
2c25425  mov rcx,[578c130]
...
2c25434  add rdx,60
2c25438  call [rax+30]          ; scene remove
```

It then releases renderer/animation allocations. The base destructor balances residency, unregisters collision if present and releases child meshes (`0x2c25010–0x2c2518e`).

**Established:** `0x2c4e6b0` additionally disposes record-owned visual-object arrays at record `+158/+160` and `+168/+170`. Those arrays are separate from a standalone mesh. **Inferred:** a mod owning only the mesh uses its virtual release and clears its own pointer; it must not call the record cleanup routine.

### Threading, remaining unknowns and fault risks

**Established:** native placement runs through carrier/slot update code, reads animation helper buffers, and mutates renderer and spatial state. The inspected functions contain no general-purpose dispatch to a safe engine phase.

**Inferred requirement:** create, initialize, place, update and release on the existing game-thread mutation boundary, with the partner’s pose available and before dependent scene teardown. This is a conservative boundary; the exact required phase is **unknown**.

| Step | Remaining unknown / risk |
|---|---|
| Model acquisition | **High:** loading completion and raw-pointer lifetime across resource-set unload are not established; stale nested pointers can fault. |
| Factory | **High:** allocation failure is not safely handled internally: after a null-allocation branch it still writes through `rbx` at `0x2cd468a`. |
| `MsgInit` | **High:** requires valid renderer/resource infrastructure and phase. Compound models may create children with their own behavior. |
| Collision suppression | **Established for the root; unknown for arbitrary children.** Restrict the first implementation to an inspected child-free case resource. |
| Helper lookup | **Medium:** helper presence and bone-buffer readiness on the partner body remain UNVERIFIED. Refuse placement when lookup fails. |
| Placement | **Low visual risk:** anchor, pivot and axis errors can cause clipping or misplaced cases; malformed pointers or transforms can still fault renderer code. |
| Update | **Medium:** the exact supported update phase and behavior of unusual model resources remain unknown. |
| Release | **High during teardown:** release once while scene/streaming infrastructure remains valid; double release or delayed release can fault. |

**Inferred conclusion:** the smallest justified implementation owns mesh pointers and transforms only, uses the factory plus `MsgInit`, suppresses root collision, updates through virtual `+70` and `MsgUpdate`, and releases through virtual `+80`. It needs no cargo-record allocation or mutation, carrier/slot insertion, or cargo-manager table writes. It remains an untested native-call recipe.

## Display vehicle wheels: spin and steering

**Evidence:** Static, recipe.

**Established — scope:** Static inspection of build 13300582, executable SHA-256 `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. Addresses below are RVAs from image base `0x140000000`. No game ran and no native game function was called.

**Established — result:** The inspected wheel paths produce joint transforms directly. They expose substantially more than the previously identified physics dependency, but do **not** establish a safe scalar spin/steering setter for a pooled display vehicle.

### Wheel state and its writers

**Established — shared physics layout:** For both concrete vehicles, let:

```text
V = vehicle entity
P = *(V + 0x330)             // game vehicle-physics wrapper
H = *(P + 0x28)             // hknpVehicleInstance
W = *(H + 0x88)             // WheelInfo array
wheel[i] = W + 0xc0*i
```

**Established — identification evidence:** Wrapper initialization `0x1c20970` calls `0x215a120`, storing its result at wrapper `+0x28` at `0x1c20a01`; bike initialization `0x1c20a60` does likewise at `0x1c20aee`. The Havok instance vtable is `0x3cc75b8`. Reflection identifies `hknpVehicleInstance` at descriptor `0x4ad1ba0`, and `hknpVehicleInstance::WheelInfo` at `0x4ad1a10`, with size `0xc0`.

**Established — fields:** The member tables at `0x3cb7e80` and `0x3cb9010` explicitly name these fields:

| Object | Offset | Reflected name | Representation |
|---|---:|---|---|
| `H` | `+0x108` | `mainSteeringAngle` | float |
| `H` | `+0x110` | `wheelsSteeringAngle` | float-array data pointer; count `+0x118` |
| `wheel[i]` | `+0x50` | `currentSuspensionLength` | float |
| `wheel[i]` | `+0x70` | `spinAxisChassisSpace` | float4 |
| `wheel[i]` | `+0x90` | `steeringOrientationChassisSpace` | quaternion float4 |
| `wheel[i]` | `+0xa0` | `spinVelocity` | float |
| `wheel[i]` | `+0xa4` | `noSlipIdealSpinVelocity` | float |
| `wheel[i]` | `+0xa8` | `spinAngle` | float |

**Established — frame writers:**

| Function RVA | Observed writes |
|---|---|
| `0x215ad70` | Computes wheel angular velocity, advances `spinAngle`, and stores `spinVelocity`. |
| `0x215db00` | Dispatches steering-component virtual `+0x18`, then stores main and per-wheel steering angles. |
| `0x215dd70` | Copies wheel-collision results, including suspension length, and constructs steering quaternions and spin axes. |

**Established — spin integration evidence:**

```asm
215b046  vdivss xmm3,xmm1,DWORD PTR [rcx+rbp]
215b04b  vmulss xmm0,xmm3,xmm9
215b050  vminss xmm1,xmm0,xmm14
215b055  vaddss xmm2,xmm1,DWORD PTR [rbx+rdi+0xa8]
215b05e  vmovss DWORD PTR [rbx+rdi+0xa8],xmm2
...
215b07d  vmovss DWORD PTR [rbx+rdi+0xa0],xmm3
215b090  add    rbx,0xc0
```

**Established — suspension and steering evidence:**

```asm
215de17  mov    eax,DWORD PTR [r15+0x1c]
215de1b  mov    DWORD PTR [rbx+rbp+0x50],eax

215de7a  mov    rax,QWORD PTR [rdi+0x110]
215de81  vmulss xmm1,xmm8,DWORD PTR [rax+r13]
...
215dee8  vmovups XMMWORD PTR [rdx],xmm4  ; wheel +0x90
215def5  vmovups xmm0,XMMWORD PTR [rax+0x60]
215defa  vmovups XMMWORD PTR [r8],xmm0   ; wheel +0x70
```

**Inferred — units:** `spinAngle` is radians and `spinVelocity` is radians/second: the angle feeds a half-angle sine/cosine quaternion constructor, while the integrator multiplies angular velocity by its timestep. Per-wheel steering angles use radians; their conversion constructs a normalized quaternion from half-angle times suspension direction and `w=1`. Suspension length uses physics/world distance units, rather than degrees or a normalized animation control.

### From physics state to mesh joints

**Established — common wheel-pose reader:** `0x2f6c980` calls `0x1c1f730`, which dispatches `H` virtual `+0x50`, resolving to `0x215b870`.

**Established — its inputs and calculation:**

```asm
215b8c0  shl    rbx,0x6
215b8c4  add    rbx,QWORD PTR [rcx+0x88] ; WheelInfo, stride 0xc0
215b8d8  vmovss xmm0,DWORD PTR [rbx+0xa8]
215b8e0  vxorps xmm2,xmm0,[signMask]
215b8e8  lea    rdx,[rbx+0x70]
215b8ec  call   0x1e77c60               ; quaternion(axis, -spinAngle)
215b8f1  vmovups xmm8,XMMWORD PTR [rbx+0x90]
...
215b965  vmovups XMMWORD PTR [rsi],xmm2
215b96d  vmaxss xmm2,xmm4,DWORD PTR [rbx+0x50]
215b977  vmulps xmm0,xmm1,XMMWORD PTR [rdi+0x10]
215b97c  vaddps xmm2,xmm0,XMMWORD PTR [rdi]
```

**Established:** This combines steering and spin quaternions, and obtains the wheel center from the suspension hardpoint plus direction times nonnegative suspension length. It subsequently transforms those results through the supplied chassis transform.

**Established — entity-side arrays:** Vehicle `+0x4c0` is the wheel count; `+0x4d8` points to joint indices. `+0x4e0/+0x4e8` point to current/previous wheel-center float4 arrays, **not scalar spin-angle arrays**. The copy loop at `0x2fa5e60` moves current centers to previous centers, then copies newly calculated centers into current centers.

| Vehicle | Count | Joint-index storage | Center storage |
|---|---:|---|---|
| Truck | 4 | entity `+0xc60..+0xc6c` | current `+0xbe0`, previous `+0xc20` |
| Motorbike | 3 | entity `+0xcb0..+0xcb8` | current `+0xbe0`, previous `+0xc10` |

**Established — array evidence:** Constructors `0x2f62450` and `0x2f61b80` establish these pointers and counts at `0x2f62563..0x2f625b0` and `0x2f61ce0..0x2f61d33`. Truck initialization `0x2f74e90` copies resource indices `+0x2e8/+0x2ec/+0x2f0/+0x2f4`; bike initialization `0x2f74820` copies `+0x2e8/+0x2ec/+0x2f0`.

**Established — truck pose writer:** Truck vtable `0x3e26790`, slot `+0x168`, selects `0x2f9e750`. It obtains physics wheel poses through `0x2f6c980` at `0x2f9f133`, obtains contact data at `0x2f9f170`, and invokes joint/suspension geometry helper `0x2f85410` for each wheel at `0x2f9f310`.

**Established — useful lower-level truck boundary:** The complete `0x2f85410..0x2f864f7` helper takes:

```cpp
// Inferred names; argument positions and buffer accesses established.
void TruckWheelGeometry(
    Vehicle* vehicle,             // RCX
    int wheelIndex,               // EDX
    Quaternion* jointRotations,   // R8
    Float4* jointPositions,       // R9
    const Quaternion* wheelRotations, // stack argument 5
    const Float4* wheelCenter);      // stack argument 6
```

**Established:** Its inspected body operates on supplied arrays, skeleton ancestry and bind transforms. It does not directly read vehicle `+0x330`. It follows several wheel ancestors without validating their indices, so this is not a generally safe arbitrary-joint API.

**Established — bike pose writer:** Bike vtable `0x3e25db8`, slot `+0x168`, selects `0x2f9d170`; its ordinary branch calls `0x2fa3370` at `0x2f9d1fd`. The bike builds wheel/fork/handle geometry through `0x2fa1fb0` and related helpers after obtaining complete wheel poses, spin-only quaternions and contacts.

**Established — bike helper hazard:** Calling `0x2fa1fb0` separately does not remove the physics dependency. It calls `0x2f6a800` at `0x2fa2135`; that helper immediately reads `vehicle+0x330`, then dereferences wrapper `+0xf0` at `0x2f6a82b`.

**Established — final pose destination:** Both full writers store local joint rotations and translations into:

```text
M = *(V + 0xb8)
k = int32(M + 0x250)
S = *(M + 0x190 + 0x70*k)       // skeleton
N = int32(S + 0x20)             // joint count
B = *(M + 0x1a0 + 0x70*k)       // writable pose records

joint[j].rotation    = B + 0x30*j
joint[j].translation = B + 0x30*j + 0x10
```

**Established — write evidence:**

```asm
; Truck
2f9f780  movsxd rax,DWORD PTR [rdx+0x250]
2f9f787  imul   rcx,rax,0x70
2f9f78b  mov    rax,QWORD PTR [rcx+rdx+0x1a0]
...
2f9f7ae  vmovdqu XMMWORD PTR [rax-0x30],xmm0 ; rotation
2f9f7b8  vmovdqu XMMWORD PTR [rax-0x20],xmm1 ; translation

; Bike performs the equivalent stores at 0x2fa427e and 0x2fa4288.
```

**Established — animation API distinction:** These inspected wheel writers use direct pose-array arithmetic and stores. Neither full writer directly calls the porter’s `TriggerBool` or float-variable setters. No named wheel-speed/steer variable binding was established here; the vehicle may still use animation components for other purposes.

### Playback gating and the smallest candidate

**Established — separate gates:** The normal vehicle update first bypasses its physics-dependent body when `vehicle+0x330` is null:

```asm
2f78def  cmp    QWORD PTR [rdi+0x330],0
2f78df7  je     0x2f79905
```

**Established:** When that body is reached, the pooled flag independently skips the wheel-pose dispatch:

```asm
2f79004  test   DWORD PTR [rdi+0x560],0x08000000
2f79012  jne    0x2f79069
...
2f79063  call   QWORD PTR [rax+0x168]
```

**Established:** `VehicleMover` mode dispatch at `0x2f899d0` does not perform wheel-pose updates: mode 1 tail-calls the transform application helper. Therefore changing mover mode or its target alone cannot supply spin, steering or suspension state.

**Established — unresolved requirement:** No single native call or scalar field write was established that accepts angular speed and steering angle and safely animates both pooled vehicle types without physics. Writing Havok fields requires objects the pooled path can omit; calling the complete vehicle pose writers can fault.

**Inferred — minimal physics-free candidate, not validated:**

1. Retain the pooled suppression flags and mode-1 transform playback.
2. Maintain mod-owned wheel phases: `phase[i] += angularSpeed[i] * dt`, using radians and seconds. Reset or freeze integration across teleports, stale samples and identity changes.
3. Build wheel rotations from a retained rest pose, using steering followed by spin about each wheel’s correct axle. Convert the resulting transforms into the skeleton’s parent-local space before writing them.
4. Write only the affected joint records at `B+0x30*j`, using the native rotation/translation layout above. The truck geometry helper is a candidate for reproducing its suspension linkage using supplied poses; the bike requires a separately derived physics-free joint calculation.
5. Apply these overrides after the mover has applied the desired chassis transform and after competing pose writers, before skinning consumes the pose.

**Inferred — speed estimate:** Signed longitudinal displacement divided by timestep and wheel radius can supply approximate angular velocity. Bike resource `FrontWheelRadius` is reflected at `+0x2e0`; a radius must be validated for each wheel/variant before use.

**Inferred — steering limitation:** The received porter `Turn_Heading` is not sufficient evidence of the actual road-wheel angle. Truck code separately scales control input by π/2 for its steering-wheel joint at `0x2f9f662`; this pass did not establish the inverse mapping from the porter variable to Havok’s per-wheel steering angles.

**Inferred — suspension limitation:** Chassis transforms and speed cannot uniquely recover individual suspension compression. A display implementation must retain rest suspension, synthesize it, or receive additional suspension data.

### Fault boundaries and unknowns

**Established — fault boundaries:**

- Null wrapper or Havok instance: the full wheel readers and writers contain unchecked dereferences.
- Invalid model, selected skeleton, joint index or ancestor: the pose and geometry paths use unchecked indexing.
- Bike helper reuse: `0x2f6a800` retains an unconditional physics dependency.
- Wheel-center caches are also consumed elsewhere; treating them as spin/steering scalars would corrupt positional state.

**Inferred — remaining risks:** Direct pose writes can be overwritten or race animation/skinning jobs. The exact frame phase, pose-buffer lifetime, required invalidation, rest-pose ownership, wheel-axis signs, bike steering/fork hierarchy and pooled-instance behavior remain **unknown**. Ordering merely after `0x2f801b0` is insufficient: that function sets a target rather than applying it immediately.

**Established — validation:** The executable hash matched; focused MinGW objdump windows corroborated the cited instructions; **29 read-only PE, metadata and disassembly assertions passed**. Runtime safety and visual results were not tested.

## Per-item case models for the partner's cargo

**Evidence:** Static, recipe.

**Established — scope:** pinned executable SHA-256 `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`, image base `0x140000000`. All addresses below are **RVAs**. Assembly was inspected with `x86_64-w64-mingw32-objdump -d -M intel`; nothing was called in the game.

### Resolve the transmitted identifier without creating cargo

**Established:** the definition lookup used by queued cargo creation is **`0x3439df0`**, on the separate global **`0x7c0dd98`**, rather than the cargo manager at `0x7bf4968`.

```cpp
// Inferred descriptive name; established Microsoft x64 argument/result layout.
DSGameBaggageListItem* findBaggageDefinition(
    DefinitionManager* definitions, uint32_t identifier);
// RCX = *[base+0x7c0dd98], EDX = identifier; RAX = item or null.
```

**Established — creation-path evidence:** request processing loads request `+0x48` into `EDX` at `0x2c844ef`. The intervening category/capacity checks preserve that argument, then:

```asm
2c845c7  mov rcx,[7c0dd98]
2c845ce  call 3439df0
2c845da  mov rdx,rax
2c845e0  mov rdi,rax
...
2c846ed  mov [rbx+28],rdi       ; cargo record's item definition
2c846fb  test rdi,rdi
2c846fe  je 2c8599a            ; missing definition leaves this path
...
2c84709  mov eax,[r14+48]
2c8470d  mov [rbx+c8],eax       ; request identifier used when +64 was -1
```

**Established — lookup structure:**

| Location | Meaning |
|---|---|
| definition manager `+0x158` | Entry-array pointer |
| definition manager `+0x164` | Capacity used by lookup |
| entry stride | `0x18` bytes |
| entry `+0x00` | Stored hash; zero means empty |
| entry `+0x08` | Original 32-bit lookup key |
| entry `+0x10` | Definition pointer |

```asm
3439df2  mov r8,[rcx+158]
3439e11  mov r10d,[rcx+164]
3439e18  xor edi,edi
3439e1a  crc32 edi,edx
3439e1f  dec r10d
3439e22  or edi,80000000h
3439e28  mov r9d,r10d
3439e2b  and r9d,edi            ; initial bucket
...
3439e34  lea rcx,[rdx+rdx*2]
3439e38  cmp dword [r8+rcx*8],0 ; 24-byte entries
...
3439e92  cmp edx,edi            ; stored hash
3439e96  cmp [r11+8],esi        ; original key
...
3439ee0  mov rax,[r8+rdx*8+10]
3439ee6  ret
...
3439ef4  xor eax,eax
3439ef6  pop rbx
3439ef7  ret
```

**Established:** hashing is the x86 `CRC32` instruction over the 32-bit argument, seeded with zero, followed by OR `0x80000000`. Lookup masks and wraps with `capacity-1`, and uses stored-bucket ordering for early termination (`0x3439e40–0x3439eba`). Missing entries and a null entry-array pointer return null.

**Established:** the complete lookup contains no calls, allocation, loading, locking, reference acquisition, or writes through game-object pointers. It writes only its stack/register state. It does not validate a null manager pointer or protect against concurrent table replacement.

**Established — signature:** the following 25-byte prefix occurs once in the pinned executable:

```text
40 53 4C 8B 81 58 01 00 00 48 8B D9
48 89 74 24 10 8B F2 48 89 7C 24 18
```

**Established — identifier correction:** item metadata distinguishes **`+0x30 = ID`** from **`+0x34 = NameCode`**, inherited from descriptor `0x4df2bc0`; the item descriptor is `0x4df3100`. Native code also calls this lookup with item `+0x34`, for example `0x2c563aa–0x2c563b4`. Therefore, do not assume those fields are interchangeable or validate a lookup result solely by comparing item `+0x30` with the transmitted value.

**Inferred — concrete read-only alternative:** a bounded linear scan of occupied entries avoids reproducing the native probe ordering:

```cpp
definitions = read_ptr(base + 0x7c0dd98);
entries     = read_ptr(definitions + 0x158);
capacity    = read_u32(definitions + 0x164);

// Apply mod-owned bounds, overflow checks and guarded reads first.
for (uint32_t i = 0; i < capacity; ++i) {
    entry = guarded_copy(entries + uint64_t(i) * 0x18, 0x18);
    if (entry.hash != 0 && entry.key == transmittedIdentifier)
        return validate_definition(entry.item);
}
return nullptr;
```

**Inferred — synchronization:** perform lookup and selection within the existing game-thread callback while the relevant resource set is alive. Recheck the global/table header after guarded copying and abandon an inconsistent result. This reduces races but does not establish an atomic snapshot or arbitrary-thread safety; the engine’s precise permitted phase remains **unknown**.

### Select the carried model and its variant

**Established:** carried realization `0x2c488c0` obtains its variant from **record `+0x204`, bit 5**, calls **`0x2c5acc0(manager,item,variant)`**, then passes the returned wrapper’s **`+0x30` loaded object** to the mesh factory:

```asm
2c48969  mov r8d,[rdi+204]
2c48978  mov rdx,[rdi+28]
2c4897c  mov rcx,rbx
2c4897f  shr r8d,5
2c4898b  and r8b,1
2c489a0  call 2c5acc0
...
2c489e5  mov rax,[rsi+30]
2c48a6e  mov [r14],rax          ; visual parameter +00
```

**Established:** creation sets that bit for item **`+0x3a == 1`**:

```asm
2c84757  mov rax,[rbx+28]
2c8475b  movzx edi,byte [rax+3a]
2c8475f  cmp dil,1
2c84763  jne 2c8476c
2c84765  or dword [rbx+204],20h
```

**Established:** metadata names item `+0x3a` `AttributeOfBaggage`; enum descriptor `0x4de8a20` names value 1 **Personal**.

**Inferred — default without a record:** use `item->AttributeOfBaggage == Personal` to approximate initial native selection. Explicit `false` selects the base branch and is a conservative fallback when reproducing the record’s variant is impossible. Neither choice establishes the current remote record’s appearance: exact matching requires transmitting bit 5 or an equivalent appearance flag.

**Established:** selector `0x2c5acc0` first searches additional assets:

```text
manager +46dfb0 : signed count
manager +46dfb8 : pointer array
asset   +28    : count of NameCode hashes
asset   +30    : u32 hash array
asset   +38    : model-resource wrapper
asset   +40    : ArtPartsVariationResource pointer
```

**Established:** it compares asset hashes against item `+0x34`, returns a matching nonnull model wrapper, or falls back to **`0x2c5ad70(manager->config,item,variant)`** (`0x2c5accf–0x2c5ad46`). Metadata descriptor `0x4c37010` confirms `ListItemNameHashes`, `SkinnedModel`, and `ArtPartsVariation`.

**Established:** fallback resources come from the pointer array at **config `+0x1a0`**, whose array header begins at `+0x198`. Selection has the following precedence (`0x2c5ad70–0x2c5afbb`; switch table `0x2c5afbc`):

| Condition, after preceding rules fail | Returned model |
|---|---|
| NameCode in special group A below | Model index 18 |
| NameCode in special group B below | Model index 29 |
| Case type `0x12` | Model index 30 |
| Volume type 3, case type 9 | Model index 21 |
| Volume type 3, contents-damage type 3 | Model index 22 |
| Other volume type 3 | Model index 13 |
| Case type 1 | Model index 13 |
| Case type 2 | Volume 0 → index 15; volume 1 → 16; otherwise → 17 |
| Case type 6 | First `DeadBodyBagModelResources` entry |
| Case type 9 | Volume 0 → index 18; 1 → 19; 2 → 20; otherwise generic |
| Case type `0xa` | Model index 11 |
| Case type `0xb` | Model index 7 |
| Case type `0xc` | Model index 14 |
| Case type `0x11`, volume 0 | Model index 27 |
| Generic volume 0/1/2 | Base indices 1/2/3; variant indices 4/5/6 |

**Established:** group A is `{093f5c71, 7b54df72, 68042c86, 1a6faf85, 4ea5cb6e, 3cce486d}`; group B is `{03e867fc, 7183e4ff, 62d3170b, 10b89408, 4472f0e3, 361973e0}`. Comparisons occur at `0x2c5ad82–0x2c5ae18`. The generic branch forcibly clears the variant for NameCodes `{1a8b69f4, 4e410d1f, 3c2a8e1c}` (`0x2c5af23–0x2c5af3e`).

**Established:** unrecognized volume values reaching the generic branch fall through to its small-model choice; this is not evidence that malformed values describe valid small cases.

### Parameter `+08` supplies appearance overrides

**Established:** native carried realization also calls **`0x2c541d0(manager,item,variant)`** and stores its result directly at parameter **`+08`**:

```asm
2c48b60  mov r8d,[rdi+204]
2c48b67  mov rcx,rbx
2c48b6a  shr r8d,5
2c48b6e  and r8b,1
2c48b75  call 2c541d0
2c48b7a  mov [r14+8],rax
```

**Established:** this selector searches the same additional-asset list and returns matching asset `+0x40`; otherwise it tail-calls **`0x2c54270(config,item,variant)`** (`0x2c541db–0x2c5425a`). Unlike model selection, a matched asset’s null appearance pointer is returned directly.

**Established:** its type is **`ArtPartsVariationResource`**, descriptor **`0x4ae3a30`**. Config metadata calls the array at `+0x2b0/+0x2b8` **ArtPartsVariations**. The resource describes:

| Resource offset | Metadata field |
|---|---|
| `+0x20` | `ReplaceTextureSet` |
| `+0x30` | `ReplaceShaderVariable` |
| `+0x40` | `OnMesh` |
| `+0x50` | `OffMesh` |

**Established:** the factory copies this pointer unchanged into mesh `+0x18`; it is **not** another wrapper requiring a `+0x30` dereference:

```asm
2cd468e  mov rcx,[rdi+8]
2cd4692  mov [rbx+18],rcx
```

**Established:** `MsgInit` finishes by calling `0x2c6ed00` at `0x2c6fc21`. That routine checks mesh `+0x18`, traverses the appearance resource and applies its entries through `0x2cb0f60`, including to applicable child meshes (`0x2c6ed46–0x2c6ef11`).

**Established:** null is supported: `0x2c6ed4a–0x2c6ed4d` skips appearance processing. The selector itself can return null (`0x2c547cd`), including its early contents-damage-type-3 path.

**Inferred:** this is the mechanism needed to reproduce item-dependent texture/shader/mesh appearance when native selection returns an override. Changing only the model cannot reproduce those overrides. Which replacements correspond specifically to colour or printed labels remains **unknown** without inspecting the loaded resources or testing visually.

**Established:** selection also depends on item `+0x64` (`MissionId`) through global `0x7c0aff8` and lookup `0x333b470`, plus contents parameters and specific NameCodes (`0x2c54386–0x2c547cd`). Therefore, a hand-maintained “material by size” table is insufficient.

**Established:** the ground-only case-type-`0xb` override at `0x2c48b39–0x2c48b56` applies when carrier type is `0xc`. It does not replace the ordinary selector for carried cargo.

### Skip or substitute nonstandard objects

**Established:** item metadata provides case type at `+0x3b` and volume type at `+0x3e`. Case enum descriptor `0x4de8a60` supplies these relevant names:

| Item condition | Native distinction |
|---|---|
| Case type 2, `Weapon` | Dedicated model indices 15–17 in the non-LL branch |
| Case type 6, `BodyBag` | Uses `DeadBodyBagModelResources`; volume helper returns 8 |
| Case type `0xa`, `Cart` | Model index 11; carried hand slots can also supply animation data at parameter `+0x98` |
| Case type `0xb`, `ConstractionMachine` | Model index 7; ground appearance override |
| Case type `0xc`, `Ladder` | Model index 14 |
| Case type `0x11`, `SmallDelicate` | Special small model index 27 |
| Case type `0x12`, `ToxicGas` | Model index 30 |
| Volume type 4, `Human` | Volume helper returns 8; no ordinary-case dimension mapping established |

**Established:** enum values 0–3 for volume are `S`, `M`, `L`, `LL`; value 4 is `Human` (descriptor `0x4de8c50`).

**Established — body-bag model evidence:**

```asm
2c5ae80  mov rax,[r9+258]       ; config +250 array's pointer
2c5ae87  mov rax,[rax]          ; first body-bag wrapper
2c5ae8a  ret
```

**Inferred — conservative display filter:** initially skip/substitute case types 2, 6, `0xa`, `0xb`, and any volume type outside 0–3. Treat the other dedicated models and additional-asset models as requiring separate bounds/child-resource inspection. For a strict ordinary-case implementation, accept only reviewed selected wrappers from generic indices 1–6 and LL indices 13/21/22.

**Inferred:** case-type detection deliberately excludes weapons even when the selector could supply a packaged weapon model. Item hash alone does not establish whether the desired remote display is an ordinary case, an exposed weapon, or a slot-specific attachment.

### Dimensions and mixed-size spacing

**Established:** `0x2c563a0(record)` returns ordinary volume units **1/2/4/6/8** for item volume types **0/1/2/3/4**. Its case-type-6 exception returns 8:

```asm
2c563b1  mov edx,[rbx+34]
2c563b4  call 3439df0
2c563b9  cmp byte [rax+3b],6
2c563bd  je 2c563e2            ; return 8
2c563bf  movzx ecx,byte [rbx+3e]
...
2c563e2  mov eax,8
2c563ed  mov eax,6
2c563f8  mov eax,4
2c56403  mov eax,2
```

**Established:** the ordinary dimension constants are:

| Item `+0x3e` | Units | Model-space dimensions | Constant RVA → initialized global RVA |
|---:|---:|---|---|
| 0 | 1 | `(0.382, 0.132, 0.274)` | `0x3ddab00 → 0x7bf4a50` |
| 1 | 2 | `(0.382, 0.132, 0.548)` | `0x3ddab10 → 0x7bf4a30` |
| 2 | 4 | `(0.382, 0.264, 0.548)` | `0x3ddab20 → 0x7bf49d0` |
| 3 | 6 | `(0.382, 0.396, 0.548)` | `0x3ddab30 → 0x7bf49f0` |
| 4 / body bag | 8 | **Unknown for ordinary-case layout** | Separate treatment required |

**Established:** initializers are `0x18921b0`, `0x1892190`, `0x1892170`, and `0x1891fb0`, respectively. Carried placement selects these constants directly from item `+0x3e` at **`0x2ccd41a–0x2ccd466`**. Native neighboring-stack spacing uses their second local component (`0x2c4cf22–0x2c4cff8`).

**Inferred:** for fixed-orientation ordinary cases, space adjacent centres by half the previous dimension plus half the next dimension along the chosen stacking axis. Rotate that axis with the backpack/helper transform. Volume units are packing keys, not metres; custom models, pivots and native packing rotations need separate treatment.

### Minimal record-free acquisition

**Inferred — proposed sequence, not executed:**

```cpp
item = readOnlyLookup(transmittedIdentifier); // table scan above
if (!item || !acceptedCase(item))
    return substitute_or_skip;

// Initial-native approximation when the remote record flag is unavailable.
bool variant = read_u8(item + 0x3a) == 1;

manager = read_ptr(base + 0x7bf4968);
wrapper = selectCaseModel(manager, item, variant); // RVA 0x2c5acc0
loaded  = guarded_read_ptr(wrapper + 0x30);
appearance = selectCaseAppearance(manager, item, variant); // RVA 0x2c541d0

// After validating resource readiness and lifetime:
parameters.model      = loaded;     // +00
parameters.appearance = appearance; // +08; direct pointer, null permitted
// Keep the established visual-only transform, retention and collision settings.
mesh = meshFactory(&parameters);    // RVA 0x2cd4660
// Follow the existing MsgInit, placement/update and release sequence.
```

**Established:** `selectCaseModel` reads resources and returns a wrapper; it does not load or retain it (`0x2c5acc0–0x2c5afbb`). Appearance selection returns a resource pointer, not proof of readiness.

**Inferred — remaining limits:** use both selectors with identical item/variant inputs on the established game-thread boundary. Preserve the existing residency, initialization, collision and release contracts. Resource lifetime across unload, exact remote variant, per-record damage/effect changes, custom-model dimensions, and the final colours/labels remain **unknown**. The proposed acquisition creates no cargo record and requires no slot insertion.

**Established — validation:** executable hash matched; focused disassembly corroborated the cited instructions; **38 read-only file assertions passed** for instruction bytes, lookup-signature uniqueness, metadata offsets/types, special-case jump targets and dimension constants. No runtime or visual validation ran.

**Live (2026-11-09):** on the Episode 3 save the carried records' `+0x204` read `0x321` (bit 5 set) on every item; with the variant the selector returned the same model objects as without it (config entries 1/4 and 2/5 point to the same loaded objects). One item had an appearance override. The porter's own cases looked darker than the drawn ones; the cause (per-record shader data such as the `+60` identifiers or wear) is not established.

## Likes for the partner

**Evidence:** Static, recipe.

**Established:** All addresses below are RVAs for the pinned executable, image base `0x140000000`.

**Established — script entry points:** Registration at `0x2e23801–0x2e23883` associates these names and function pointers:

| Binding | Entry RVA | Implementation RVA |
|---|---:|---:|
| `DSLikeCommand_sReceiveLike` | `0x2e4d770` | `0x2e4eeb0` |
| `DSLikeCommand_sReceiveLikeFromMajorMember` | `0x2e4d750` | `0x2e4ef60` |
| `DSLikeCommand_sReceiveLikeWithOption` | `0x2e4d760` | `0x2e4f060` |

**Established — simplest offline-capable award:** `0x2e4eeb0` accepts an integer amount in ECX, an optional person/resource argument in RDX, and a 16-bit reason in R8W. Its null-RDX branch loads the local likes state from global `0x7bf83b0` and calls `0x2e138e0`:

```asm
RVA 2e4eec0: test rdx,rdx
RVA 2e4eec3: je   2e4ef17
RVA 2e4ef17: mov  rcx,[global 7bf83b0]
RVA 2e4ef25: mov  dword ptr [rsp+68],ffffffff
RVA 2e4ef31: mov  r9b,7
RVA 2e4ef39: movzx r8d,di          ; supplied reason
RVA 2e4ef41: mov  edx,ebx          ; supplied amount
RVA 2e4ef43: call 2e138e0
```

**Established:** The reason enum table at `0x3e05ba0`, stride `0x28`, assigns `Other=17`, `FromBB=6`, `FromPorter=7`, `FromBridges=9`, `FromPreppers=10`, `BuildingUsed=14`, `ContributeToConstruction=15`, and `FromOnlineUser=16`. These are enum values, not their order in the string inventory.

**Established:** For `Other=17`, the classifier at `0x2e1f150` returns false, and `0x2e13990` takes the branch without a resident/person connection object. At `0x2e13acc–0x2e13ad1`, it calls `0x2e07580` with the signed amount and classification false.

**Inferred — minimal game-thread experiment:**

```cpp
// Microsoft x64 ABI. Resolve and validate the pinned code before calling.
using ReceiveLike = void (*)(int32_t amount, void* person, uint16_t reason);

ReceiveLike receive_like = /* image_base + 0x2e4d770 */;
receive_like(N, nullptr, 17); // Other
```

**Inferred:** Require ordinary loaded gameplay, initialized likes/settings/HUD objects, a bounded positive N, and exactly-once handling of the partner’s award event. This is a candidate native invocation, not a proven runtime contract.

**Established — counter fields:** In the object referenced by global `0x7bf83b0`, `0x2e07580` updates clamped signed 64-bit counters:

| Offset | Established operation / inferred meaning |
|---|---|
| `+0x18` | Updated for classification false; inferred local/NPC bucket. |
| `+0x20` | Updated for classification true; inferred online bucket. |
| `+0x28` | Increased for positive classification-false awards; inferred cumulative positive local likes. |
| `+0x60` | Increased for positive classification-true awards; inferred cumulative positive online likes. |
| `+0x10d0 + 8*reason` | Per-reason counter, updated by the receiving path. |
| `+0x1160 + 8*reason` | Second per-reason counter, also updated and serialized. |

**Established:** The stores include `mov [rdi+18],rcx` at `0x2e07667`, `mov [rdi+20],rdx` at `0x2e075e7`, `mov [rdi+28],rax` at `0x2e076ab`, and `mov [rdi+60],rax` at `0x2e07624`. Limits come from the settings object at likes-state `+0x1480`, bounds `+0x28/+0x30`.

**Established — the on-screen counter notification:** Internal flag bit 1 enables the HUD notification:

```asm
RVA 2e07709: test byte ptr [rsp+a0],2
RVA 2e07711: je   2e077b3
...
RVA 2e077a1: call 3088d60
RVA 2e077ae: call 3092810
```

**Established:** `0x3092810` copies a `0x20`-byte notification record into a queue with capacity 32, count at queue `+0x420`. `DSUILikeCounterHUDLogic`’s update at `0x3093b50` consumes that queue; its initialization at `0x308aa70` binds the counter elements. The script wrapper supplies flags `7`, so the minimal call requests this normal animated counter notification.

**Established:** The positive, no-person `Other` path does not itself supply a sender name or enqueue the named InfoLog message used by the online-user path. The counter animation and the named “received likes” message are separate operations.

**Established — named attribution:** Internal receiver `0x2e12d40`, continuing into `0x2e12de0`, takes a native user identity. It:

- Records an amount against that identity through `0x2e2cfb0` at `0x2e12eb5`.
- Calls the total-counter updater at `0x2e12ee9`.
- Resolves the sender name through `0x34ad870` at `0x2e12fe1`.
- Converts that name to UI text and calls InfoLog insertion `0x30929f0` at `0x2e13184`, using a caller-supplied message-format hash.

**Established:** Its text-message branch additionally requires internal flag bit 0 and a format hash other than `0xffffffff` (`0x2e12fac–0x2e12fc6`). Thus an award can update totals/show the counter without producing the named message.

**Inferred:** A partner nickname is not interchangeable with the native user-identity argument. Arbitrary offline attribution should use separately formatted UI text; a single native call accepting `(N, custom_name)` was not established. Fresh online-name resolution while offline is also unproven.

**Established — progression and persistence side effects:**

- **Saving:** Writer `0x2e1e5b0` serializes `+0x18/+0x20/+0x28/+0x60`, both reason arrays, and identity-associated records. Corresponding reads appear at `0x2e11e7b–0x2e11ef2`. These awards change saveable state. An immediate autosave trigger was not established.
- **Porter evaluation:** `0x2f237c0` obtains reason totals via `0x2e0b6d0`, maps reasons through `0x2e1f020`, multiplies them by settings coefficients (`0x2f23841–0x2f238a0`), and accumulates evaluation values. `Other=17` maps to bucket 2. Its coefficient is reflected as `TakeLikeReason_Other`, settings `+0xcc`; the loaded value is unknown.
- **Connection level:** Person/resident routes reach `0x2f40a80`/`0x2f40e80`, which update connection-associated data at returned record `+8`. For example, `0x2f40b62–0x2f40b7f` adds the amount and clamps using the person’s thresholds. The null-person `Other` branch avoids this identified connection update.
- **Achievements:** `0x2e093a0` compares the combined total against settings thresholds `+0xa8/+0xac` and invokes `0x3632a50` with trophy resources. Achievement consequences cannot be treated as absent merely because the game service is blocked.
- **Online bookkeeping:** Identity-associated receiving updates a per-user map. It can also reach `0x2e07eb0`; that helper’s full effects were not traced. The simple `Other` route avoids those identified calls, but absence of every downstream online queue effect has not been proven.

**Inferred — risks:** Use small awards initially. Totals, reason statistics, evaluation and achievements can persist; counter saturation can make the actual increment smaller than N; a full HUD queue can discard the notification after state changes. The minimal recipe gives the stock counter popup, but does not establish a custom named partner popup.

## A name label over the partner

**Evidence:** Static, recipe.

**Established — relevant HUD:** The stock owner-name presentation is implemented in `DSUIMarkerHUDLogic`, reflection descriptor `0x4cf0810`, runtime vtable `0x3e53b50`. Its constructor at `0x307f430` creates 256 marker slots and 16 detail slots:

```asm
RVA 307f465: lea  rbx,[rdi+80]
RVA 307f473: call 3081470
RVA 307f478: add  rbx,130
...
RVA 307f48a: lea  rsi,[rdi+13080]
RVA 307f497: call 3081000
RVA 307f49c: add  rsi,490
```

**Established:** Let `L` be an initialized instance of that HUD logic. Initialization `0x308b1f0` stores:

| Field | Established use |
|---|---|
| `L+0x18` | Menu context passed to projection and element lookup. |
| `L+0x1a348` | Parent HUD element used when creating marker/detail subtrees. |
| `L+0x1a368` | `DSUIMarkerHUDLogicMarkerDetailResource` pointer. |
| `L+0x13080 + 0x490*i` | Detail record, `i=0..15`. |

**Established — name elements:** For detail record D and resource R, initialization at `0x308bb35–0x308bb89` resolves:

| Resource field | Detail field | Reflected name |
|---|---|---|
| `R+0x138` | `D+0x118` | `NameRootElement` |
| `R+0x140` | `D+0x120` | `NameTextElement` |
| `R+0x148` | `D+0x128` | `OnlineNameTextElement` |

**Established:** These lookups occur under the Bridges ID subtree at `D+0x38`. Resource `R+0x58` identifies that subtree’s root. Its adjacent fields include the rank/badge presentation.

**Established — owner identity rather than an embedded name:** The HUD copies a native user handle into `D+0x390` via `0x34ac430` (`0x309813d–0x3098144`). Name update `0x308fc40` passes that handle to resolver `0x328f000`:

```asm
RVA 308fddf: lea rcx,[r15+1a500]   ; resolver owned by HUD logic
RVA 308fde6: lea r9,[rsi+178]      ; resolution state
RVA 308fded: lea r8,[rsi+390]      ; native owner identity
RVA 308fdf9: call 328f000
```

**Established:** `0x328f000` calls `0x34ad870` for the display name and supplies resolving/error substitutes for certain states. The HUD selects ordinary versus online text at `0x308fe88–0x308fecb` and applies the resolved string with `0x3646c40` at `0x308fed7`.

**Inferred:** The online owner label is backed by native identity/name-resolution state, rather than a freely replaceable UTF-8 owner-name field on every entity. An arbitrary partner body should not be inserted into this path by inventing an online identity.

**Established — world anchoring:** The marker HUD processes `0x40`-byte input records through `L+0x1a3d0`. At `0x3096dc0–0x3096e14`, it passes the beginning of each record, containing a float-vector world position, to:

```cpp
// Inferred source-level signature; register assignments are established.
Project(screen_out, menu_context, world_float4); // RVA 0x329dd60
```

**Established:** The projector reads x/y/z floats, transforms them through the active view, performs perspective division and returns a screen-space float vector (`0x329de0f–0x329dfeb`). The HUD copies the projected position to `D+0x450` at `0x3098114`; this is screen space, not the original world position.

**Established:** The same projection-to-element pattern is directly visible in the hologram-name HUD at `0x307cd31–0x307cd4c`: call `0x329dd60`, then call element-position setter `0x3701e40`. That setter writes element `+0xf0` and invokes its layout-update virtual method.

**Inferred — minimal independent label recipe:** Create a separate UI subtree and update its position from the partner pose. This avoids native online-name resolution and the HUD’s 16 managed detail slots.

1. **Inferred:** Acquire and validate the active L, its menu, parent and resource pointers. The vtable/resource layout is established; a reliable runtime instance-acquisition method was not established here.
2. **Established primitive; inferred use:** Create a new Bridges ID/name subtree using `0x36fb8b0(parent, *(R+0x58))`. This wrapper invokes factory `0x364f400`; that factory creates the runtime element, attaches it to the parent (`0x364f584–0x364f587`) and recursively creates resource children (`0x364f5c0–0x364f5ce`). Native detail construction uses the same factory at `0x308b942`.
3. **Established primitive; inferred use:** Find the new subtree’s name children with `0x36fec70(new_root, child_resource)`, using `R+0x138/+0x140/+0x148`. This lookup compares resource identity at element `+0x28` and recursively searches children.
4. **Established primitive; inferred use:** Build a native UTF-16 UI string with `0x191ca20(&string_handle, name_utf16)`, then call `0x3646c40(text_element, &string_handle)`. Release the temporary string with `0x191cad0`. Show the chosen name element and root; hide the alternative online text. Visibility routine `0x37028c0(element, visible, duration)` is used by the stock HUD.
5. **Inferred:** Each eligible game-thread tick, project the partner’s world position plus a head-height offset with `0x329dd60`, then position the new root with `0x3701e40`. The UI needs no entity argument: the mod supplies the position. Apply distance, camera/front-facing and gameplay visibility gates.
6. **Established primitive; inferred use:** Remove the subtree through `0x3700750(parent, child_index)`, after locating its current index by pointer identity in parent `+0x48`, count `+0x40`. This routine unregisters descendants, clears the child’s parent, removes the array entry and releases its temporary reference (`0x370075f–0x370080c`). Match any additional references held by the mod.

**Established — encoding trap:** Do not pass UTF-8 directly to narrow UI-string constructor `0x191c9e0`. Its helper `0x191d260` widens individual bytes and recognizes a special `0x01` escape (`0x191d2e7–0x191d310`); it is not a normal UTF-8 decoder. The UTF-16 constructor copies 16-bit code units through `0x191d390`.

**Inferred:** Decode validated UTF-8 to UTF-16 in the mod first. Bound the displayed name and handle UI markup/control characters deliberately.

**Inferred — icon and removal limits:** The cloned Bridges ID subtree provides the stock name/badge presentation. Selecting the exact bike/truck glyph, and presenting a meaningful partner rank, remain UNVERIFIED. Hiding the subtree is sufficient for temporary suppression; permanent removal should use the native removal routine.

**Inferred — risks:** Menu lifetime, clone visibility defaults, inherited anchors, glyph availability and mutation timing relative to UI jobs need validation. Resource-based cloning also participates in menu resource lookup, so interference with stock lookups must be checked. Clear stale handles across menu destruction/reload; never free native UI objects with the mod’s allocator. No single native “attach custom nameplate to arbitrary entity” API was established—the proposed recipe supplies world anchoring explicitly.

**Live (2026-11-09):** `0x2e4eeb0(1, nullptr, 17)` on the game thread raised `+18`/`+28` by one and the reason-17 counters by one, with the stock like counter popup ("+1").

## Finding the marker HUD and a custom label

**Evidence:** Static, follow-up.

**Established — scope:** Static inspection of build 13300582, executable SHA-256 `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. Addresses below are RVAs; add the loaded image base. Disassembly used `x86_64-w64-mingw32-objdump -d -M intel`. Runtime population, display and mutation safety were not tested.

**Established — descriptor correction:** The marker logic’s type descriptor begins at **`0x4cf0800`**. `0x4cf0810` is inside its construction metadata. Its runtime vtable remains `0x3e53b50`.

```asm
307a180: lea rax,[image+4cf0800]
307a187: ret

; Construction metadata:
[image+4cf0820] = image+307c700

307c700: test rdx,rdx
307c703: je   307c70d
307c705: mov  rcx,rdx
307c708: jmp  307f430

307f455: lea rax,[image+3e53b50]
307f462: mov [rdi],rax
```

**Established — construction and ownership:** The menu’s logic factory at `0x36ffb50` obtains each logic type from its resource, constructs it through reflection, initializes it with the resource and menu, and appends it to the menu’s logic array.

```asm
36ffb90: mov  rsi,[r15]             ; logic resource
36ffb96: mov  rax,[rsi]
36ffb99: call qword ptr [rax+68]    ; runtime logic descriptor
36ffb9c: mov  rcx,rax
36ffb9f: call 19f4830              ; reflected allocation/construction
36ffba4: mov  rbx,rax              ; new logic
36ffba7: mov  r8,rdi               ; menu
36ffbaa: mov  rdx,rsi              ; resource
36ffbad: mov  rcx,rbx
36ffbb3: call qword ptr [rax+10]    ; base initialization

36ffbbc: mov  rcx,[rdi+1b0]        ; logic pointer array
...
36ffc20: movsxd rdx,dword ptr [rdi+1a8]
36ffc27: lea  r8,[rcx+rdx*8]
36ffc30: mov  [r8],rbx             ; retain constructed logic
36ffc3c: lea  eax,[rdx+1]
36ffc3f: mov  [rdi+1a8],eax
```

**Established:** For the marker resource, vtable `0x3e4eb20`, slot `+0x68` selects `0x307a180`, completing the route to the constructor above. Reflection allocator `0x19f4830` allocates at `0x19f48f4`, invokes the construction function at `0x19f494c`, and returns the allocated instance at `0x19f4962`.

**Established:** Base initialization `0x36ff800` writes the resource and menu. These fields are already present when marker-specific initialization `0x308b1f0` runs.

```asm
36ff819: mov [rcx+08],rdx           ; logic resource
36ff81d: mov [rcx+18],r8            ; owning menu
```

**Established — global-to-HUD chain:** The player-manager global is `0x7bc7568`. Native UI code obtains player number zero, then follows player `+0xd0` to its view and view `+0x610` to its HUD menu:

```asm
30064c5: mov  rcx,[image+7bc7568]
30064cc: xor  edx,edx
30064d8: call 23c60b0               ; player number zero
30064e4: mov  rdx,[rax+d0]          ; player view
30064eb: mov  rax,[rdx+610]         ; HUD menu
30064f2: mov  rbx,[rax+190]         ; menu resource
```

**Established:** `0x23c60b0` implements the player-number lookup by walking the manager’s pointer array:

```asm
23c60b0: mov    rax,[rcx+40]        ; player array
23c60b4: movsxd rcx,dword ptr [rcx+38]
23c60b8: lea    r8,[rax+rcx*8]
...
23c60c1: mov    rcx,[rax]
23c60c4: cmp    [rcx+88],edx        ; requested player number
23c60ca: je     23c60d8
...
23c60d8: mov    rax,rcx
23c60db: ret
```

**Established — this is the HUD menu:** View initialization `0x3618c10` destroys the previous menu at view `+0x610`, constructs its replacement using menu constructor `0x36fa020`, and stores it back there:

```asm
3618c52: lea  rbx,[rsi+610]
3618c59: mov  rdi,[rbx]
...
3618c64: call 36fb0c0               ; destroy old menu
3618c71: call 1951c70               ; release its allocation
3618c76: mov  [rbx],r12             ; clear slot
3618c79: mov  rax,[image+7bc7df8]
3618c80: mov  rcx,[rax+110]         ; GameViewResource
3618c87: mov  rbp,[rcx+70]          ; HUD resource
...
3618cc3: call 36fa020
3618cc8: mov  rdi,rax
...
3618cfa: mov  [rbx],rdi
```

**Established:** `GameViewResource` descriptor `0x4e634c0` identifies its member table at `0x4e62080`; member record `0x4e62400` names offset `+0x70` **`HUD`**.

**Inferred — concrete acquisition procedure:** Read the following chain with bounded counts, readable-pointer checks and a final chain recheck:

```text
M = *(base + 0x7bc7568)
P = player in *(M+0x40)[0 .. i32(M+0x38))
    whose u32(P+0x88) == 0

V = *(P + 0xd0)
H = *(V + 0x610)

L = unique pointer in *(H+0x1b0)[0 .. i32(H+0x1a8))
    whose first pointer == base + 0x3e53b50
    and whose *(L+0x18) == H
```

**Inferred:** Select the marker logic belonging to this player-zero HUD menu. A process-wide vtable scan could find another view’s instance or an object undergoing destruction. If the selected HUD contains zero or multiple matching initialized logics, refuse acquisition rather than selecting the first match. Actual instance counts remain unknown.

**Established — initialization validation:** Marker initialization supplies useful consistency checks:

```asm
308b234: mov rdx,[rdi+08]
308b238: mov rcx,[rdi+18]
308b23c: mov [rdi+1a350],rdx

308b243: mov rax,[rdx+78]
308b247: mov [rdi+1a358],rax
308b24e: mov rax,[rdx+80]
308b255: mov [rdi+1a360],rax
308b25c: mov rax,[rdx+88]
308b263: mov [rdi+1a368],rax         ; detail resource

308b2f6: mov rdx,[rdx+e0]
308b2fd: call 36fedc0               ; menu element lookup
308b302: mov [rdi+1a348],rax         ; marker parent element
```

**Inferred:** Accept only an initialized L with a nonnull parent and detail resource, `*(L+0x1a350)==*(L+8)`, and `*(L+0x1a368)==*(*(L+8)+0x88)`. Validate expected resource/element identities as well as readability. Reacquire across view/menu replacement; cached addresses alone do not establish object lifetime.

**Established — update dispatch uses jobs:** The view’s HUD update calls `0x3702e40`:

```asm
361b19a: mov  rax,[rbx+610]
361b1a5: mov  [rax+1e50],cl
361b1ab: mov  rcx,[rbx+610]
361b1b2: call 3702e40
```

**Established:** That routine constructs `MsgHUDUpdate`, descriptor `0x4ea8d80`, vtable `0x3f31788`, and dispatches it through `0x37016a0`:

```asm
3702fa0: lea  rax,[image+3f31788]
3702fac: lea  rdx,[rsp+28]
3702fb1: mov  [rsp+28],rax
3702fb6: mov  rcx,rdi               ; menu
3702fb9: vmovss [rsp+38],xmm7       ; delta time
3702fbf: call 37016a0
```

**Established:** For this message, `0x37016a0` builds two task payloads using menu collections at `+0x1e88/+0x1ec8`, installs task callback `0x37042e0`, submits both, then waits for their completion.

```asm
3701752: lea  r15,[r13+1ec8]
3701759: lea  r12,[r13+1e88]
3701763: lea  rbx,[image+37042e0]
...
3701783: mov  [rsi-08],r12
3701787: mov  [rsi],r15
370178a: mov  [rsi+08],r14           ; message
370179d: mov  [rax+08],rbx          ; task callback
37017a1: mov  [rax+10],rbp          ; payload
37017bd: call 1a06140               ; submit
...
3701836: lea  r8d,[r9+1]            ; one task handle
370183a: call 1a08770               ; wait
3701869: jne  3701800               ; both handles
```

**Established:** Wait routine `0x1a08770` removes completed task handles at `0x1a08938–0x1a08964` and loops while handles remain at `0x1a0897d–0x1a08988`. Task callback `0x37042e0` dispatches through `0x237c430`.

**Established:** The inherited HUD handler connects that dispatch to the marker update. Descriptor `0x4cd1240` (`DSUIHUDLogicBase`) maps `MsgHUDUpdate` to thunk `0x3055690`, which jumps to `0x303dad0`. The handler calls virtual `+0x50` for active HUD entries at `0x303db75`. Marker vtable `+0x50` selects:

```asm
2362e00: mov rax,[rcx]
2362e03: jmp qword ptr [rax+58]
```

**Established:** Marker vtable `+0x58` is `0x3096960`.

**Inferred — thread conclusion:** The marker update is scheduled as a HUD task. It is **not established as confined to the mod’s game thread**; a task might execute on a worker or through scheduler assistance. An observed game-thread callback does not by itself permit concurrent mutation of the menu graph.

**Inferred — mutation point:** Queue label intentions from the existing game-thread callback. The strongest local rendezvous identified here is **`0x3702fc4`**, immediately after the joined HUD dispatch returns, conditional on the current menu being H. Another candidate is `0x361b1b7`, after the whole HUD-menu update returns. Drain creation, text, position, visibility and removal operations together at the chosen UI phase. These are candidate integration points, not proven global renderer barriers; render overlap and surrounding scheduling still need validation.

**Established — simpler alternative: hologram-name records:** The hologram-name HUD has three presentation slots, initialized at `0x307c853–0x307c886` and processed by update `0x307cab0`. It consumes records from:

```text
Q = *(*(base + 0x7c00128) + 0xf0)
record count = i32(Q+0x30)
record array = *(Q+0x38)
```

**Established:** Hologram initialization stores Q at logic `+0x88` (`0x307c825–0x307c83c`). Its update copies each selected record’s world vector into a presentation slot (`0x307cc25–0x307cc3b`), then projects and positions it:

```asm
307cd31: mov  rdx,[rbp+18]          ; menu
307cd35: lea  r8,[rbx+18]           ; saved world position
307cd39: lea  rcx,[rsp+30]
307cd3e: call 329dd60
307cd43: mov  rcx,[rbx-58]          ; label root
307cd47: lea  rdx,[rsp+30]
307cd4c: call 3701e40
```

**Established — record creation/removal:** Constructor **`0x307e170(record)`** registers a `0x30`-byte record with Q. It initializes the native string at `+0x10`, assigns a provider-generated ID at `+0x1c`, and appends the record pointer under Q’s lock (`0x307e1bc–0x307e1ef`). Destructor **`0x3081db0(record)`** removes entries matching that ID under the same lock (`0x3081de4–0x3081e67`) and releases the string through `0x191cad0` (`0x3081e72–0x3081e7c`).

**Established:** A native caller demonstrates the complete data contract:

```asm
2d87973: lea  ecx,[rbx+30]
2d87976: call 1a0d9d0               ; allocate 0x30 bytes
...
2d8799c: call 307e170               ; construct/register
...
2d879c8: add  rcx,10
2d879cc: call 191caf0               ; assign native string
...
2d879e6: mov  [rbp+18],al           ; presentation mode
...
2d87a24: vaddps xmm0,xmm3,[rsi+30] ; world position + offset
2d87a29: vmovups [rbx],xmm0
...
2d87a3e: call 3081db0               ; unregister/destruct
2d87a43: mov  edx,30
2d87a4b: call 1951c70               ; release native allocation
```

**Established:** Presentation entry `0x3085d00` applies record `+0x10` to its text elements through `0x3646c40` at `0x3085e31–0x3085e47`.

**Inferred:** This is a simpler candidate than cloning the marker detail: construct/register one record, assign a bounded native string, and update its world float vector. The stock HUD supplies projection, positioning and presentation. It is not a discovered single-call `(world_position,string)` API.

**Established — alternative limits:** The provider sorts records using squared distance (`0x3093340–0x309335a`), while the presentation loop examines three entries (`0x307cc51–0x307cc5f`). Text assignment occurs on presentation entry.

**Inferred:** A custom record competes with stock hologram names; display is not guaranteed when more than three records exist. Changing the record string might require presentation re-entry. No independent record visibility flag was established: `+0x18` selects presentation mode. Unregister/reconstruct is the justified candidate for hide/show. The provider’s container lock does not establish safety for changing or freeing a record after a consumer has obtained its pointer.

**Inferred — other alternatives:** No simpler arbitrary-text creation/removal contract was established for porter tags or the user-marker path in this pass. The hologram record path is the strongest alternative found, but its shared pool makes an independent subtree more controllable.

**Inferred — minimal independent-label recipe:** Perform the following at the proposed serialized UI phase, using intentions queued by the mod’s game-thread callback:

1. **Acquire:** Resolve H and its unique initialized L through the global chain above. Read `parent=*(L+0x1a348)` and `R=*(L+0x1a368)`. Associate cached handles with this exact menu generation.
2. **Create once:** Call `0x36fb8b0(parent, *(R+0x58))` for a separate name subtree. Its established wrapper forwards the parent’s menu and parent to factory `0x364f400`. Resolve the clone’s name root, ordinary text and online text through `0x36fec70`, using `R+0x138/+0x140/+0x148`. Stock lookup evidence is `0x308bb35–0x308bb89`.
3. **Set text once or when changed:** Decode bounded UTF-8 into terminated UTF-16. Construct a temporary native string with `0x191ca20`, call `0x3646c40(text,&handle)`, then release the temporary with `0x191cad0`. Show the name ancestors and chosen text; hide the alternative text through `0x37028c0(element,visible,0.0f)`.
4. **Each eligible tick:** Convert to game coordinates and add the head-height offset to **game Z**. Pass an initialized float4 to `0x329dd60(&screen,H,&world)`, then call `0x3701e40(root,&screen)`. The established projector returns its output pointer, not a visibility boolean.
5. **Hide:** Call `0x37028c0(root,false,0.0f)` for stale partner data, gameplay suppression or rejected camera/distance tests. Define those tests separately; projection alone does not establish front-facing visibility.
6. **Remove:** While the parent/menu generation is still valid, locate the root by pointer identity in parent `+0x48`, bounded by count `+0x40`, then call `0x3700750(parent,index)`. Native removal detaches/unregisters the child and releases its temporary reference (`0x370075f–0x370080c`). Balance any extra retained references. After menu replacement, discard stale handles without calling through them.

**Inferred — risks:** This remains an untested candidate. Principal risks are UI/render scheduling outside the reviewed join, menu destruction, inherited subtree anchors/visibility, duplicate resource identities affecting lookups, unsupported glyphs/markup, and reference ownership. Do not alter the stock 16 detail records or invent an online identity. The global chain establishes where to look; it does not make a cached instance permanently live or certify UI mutation from the existing callback.

**Live (2026-11-09):** the hologram-record route works: a 0x30-byte, 16-aligned record the mod allocates, zeroed, then `0x307e170(record)`, its string set from UTF-16 with `0x191ca20`/`0x191caf0`/`0x191cad0` at `+0x10`, mode byte `+0x18` left 0, and its float4 point (game axes) at `+0x00` 2.1 m above the body: the game drew the name with its hologram-name label over the partner body. `0x3081db0(record)` removed it.

## Death, BTs and voidouts for the partner

**Evidence:** Static, recipe.

**Established — scope:** Inspected the pinned executable read-only with narrow `x86_64-w64-mingw32-objdump -d -M intel` windows. SHA-256 matched `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b` before and after inspection. All addresses below are RVAs relative to `0x140000000`. “Established” means static machine-code or metadata evidence; none of these new state interpretations was tested live.

### Read-only local detection

**Established — native animation predicates:** `0x2717c40(entity, enum)` reads byte:

```text
b = *(uint8_t *)(entity + 0x4dc8 + 12*enum)

if (b & 2) return true;
if (b & 4) return (b & 0x10) != 0;
return (b & 8) != 0;
```

Evidence: `0x2717c40–0x2717c65`. Reading only bit 4 would miss the other native true cases.

**Established — relevant registered controls:**

| Name | Native bool enum | Registration evidence |
|---|---:|---|
| `Is_Dead` | `0x0c` | `0x1883c36–0x1883c4e` |
| `Is_Drag` | `0x12` | `0x1883cc7–0x1883cdf` |
| `Drag_Is_Catch_Ground` | `0x13` | `0x1883ce4–0x1883cfc` |
| `Is_Crouch` | `0x15` | `0x1883d3b–0x1883d53` |
| `Int_Is_GazerCatch` | `0x25` | `0x1883d92–0x1883daa` |
| `Int_Is_GazerCut` | `0x26` | `0x1883daf–0x1883dc7` |

**Inferred — grabbed/dragged presentation:** These provide useful candidate observations for the porter's animation state. `Is_Drag` together with the two named Gazer controls is stronger evidence than movement speed alone, but the exact relationship to physical capture, escape and dragging was not established. Do not classify every `Is_Drag` interval as a proven BT capture.

**Established — generic entity death:** `Entity_ExportedIsDead`, `0x2362c80`, returns bit 7 of entity `+0x88`:

```asm
2362c85  mov rax,[rcx+88]
2362c8c  shr al,7
2362c8f  and al,1
```

**Established — invalid-object caveat:** That export returns **true for null**, at `0x2362c92`. A reader must report an unavailable porter as **unknown**, rather than dead.

**Inferred — porter death:** Combine the generic death flag with native `Is_Dead` and the global phase observations below. Neither flag alone establishes “currently in the Seam” or “repatriating.”

**Established — global phase storage:** `DSGameState_sExportedGetGameState2` is registered to `0x2dd36c0` at `0x2dba487–0x2dba4af`. It returns:

```text
G = *(base + 0x7bf6e88)
currentState = *(uint64_t *)(G + 8)
```

Its constructor installs vtable `base+0x3dfedb0` and publishes that global at `0x2dbd79a–0x2dbd7ce`. State requests also occupy `G+0x10`; these are distinct from the getter's current-state word.

**Established — named sound-state evidence:**

- `0x376a24–0x376a81` extracts **bit 9** from a game-state callback result and publishes `DSSdKnotSpaceState`.
- `0x376a9d–0x376ad8` extracts **bit 17** and publishes `DSSdAnnihilationStateGameState`.
- `0x376af4–0x376b2f` extracts **bit 13** and publishes `DSSdGameOverState`.

**Inferred — phase meanings:** Bit 9 is the Seam/KnotSpace candidate, bit 17 the annihilation candidate, and bit 13 the game-over candidate. The sound callback's runtime import binding was not independently resolved to `0x2dd36c0`, so this semantic correspondence still needs validation.

**Established — repatriation-related fields are insufficient:** `OverrideReturnFromKnotSpaceSequence`, `0x26e6e20`, stores its arguments at `*(base+0x7be7980)+0x20518/+0x2051c`. These are sequence overrides, not an established current repatriation phase. `DebugPlaySequenceOfReturningFromKnotSpace` is registered to the empty stub `0x18e9b10` at `0x266bca5–0x266bccd`.

**Inferred/unknown — repatriation detection:** No independently identified “repatriating now” predicate was established. A falling Seam bit followed by restored porter animation is a possible transition heuristic, not a proven phase detector.

**Established — Odradek pointer chains:** The native arm/body exports give:

```text
P    = *(porter + 0x54c8)
arm  = tracked_pointer_at(P + 0x4c88) - 0x20
body = tracked_pointer_at(P + 0x4ca0) - 0x20
```

Null tracked pointers remain null. Evidence: arm getter `0x26e6ac0–0x26e6ae8`; body getter `0x26e6af0–0x26e6b18`.

**Established — raw Odradek state lead:** The common Odradek update selects a byte at Odradek entity `+0x34a`; examples include stores at `0x295e148`, `0x295e15f`, `0x295e66e`, `0x295e6ae`, `0x295e6bf` and `0x295e711`. Its distance selector, `0x29601a0–0x2960225`, follows Odradek `+0x3f0` and selects parameter fields `+0x4508`, or the minimum of `+0x450c/+0x4500`, under several flags.

**Inferred/unknown — BT alert level:** Neither `+0x34a` nor those distance fields has an established mapping to the requested Odradek alert levels. They must not be exposed as such yet. The sound name `ASdGSOdradekTentionLevel` exists at `0x3f5b12c`, but its native producer/storage was not resolved.

**Inferred — minimal conservative per-tick recipe:**

1. Reuse the existing validated local-porter selection.
2. Read entity `+0x88` and apply the native bool predicate above for enums `0x0c`, `0x12`, `0x13`, `0x25`, `0x26`.
3. Read the validated game-state global and current word; retain the three candidate phase bits separately.
4. Optionally record raw Odradek state through the arm/body chain; leave the interpreted alert level unknown.
5. Re-read roots after sampling. Reject changed identities, unreadable spans or unloaded objects. Do not carry cached entity/component pointers across reloads.

### Showing the state on the owned partner body

**Established — setters:** The existing APIs support these named bool controls through per-manager handles:

- Init bool: `0x2397050`.
- Set bool: `0x23971e0`.
- Init float: `0x23970b0`.
- Set float: `0x2397220`.
- Trigger bool: `0x2397310`.

At `0x23971e5–0x2397209` and `0x2397225–0x2397251`, the setters address `manager+0x58 + 0x30*handle`, store the value at record `+0x20`, then dispatch the bound control ID from record `+8`.

**Established — crouch control:** `Crouch_Rate` is registered as float enum `0x77` at `0x18857b5–0x18857cd`.

**Inferred — candidate presentation recipe:**

| Presentation | Candidate controls |
|---|---|
| Dragged/struggling | Mirror `Is_Drag`, `Drag_Is_Catch_Ground`, `Int_Is_GazerCatch`, `Int_Is_GazerCut` |
| Crouched sneaking | `Is_Crouch`; mirror `Crouch_Rate` |
| Dead/collapsed | Mirror `Is_Dead`; suppress normal locomotion inputs while held |

**Inferred/unknown — pose limits:** Registration proves the controls exist. It does not prove that `Is_Dead` alone produces a collapsed pose, that the Gazer controls reproduce the complete struggle, or that any requires an entry pulse. Ragdoll setup, root motion and required companion controls remain unresolved.

**Established — pulse limit:** `0x2397319–0x239732b` clamps duration against `base+0x7bc6810`, then submits bool true through `0x238a2f0`. A finite pulse is therefore not a substitute for holding a persistent state.

**Inferred — binding requirement:** Resolve and validate each name against the body's active player graph. Native enum numbers above are **not** AnimationManager handles. Reuse the existing active-definition binding checks before testing these controls.

### Detecting and reproducing a voidout

**Established — catcher crater storage:** Let:

```text
C = *(base + 0x7bee060)

active count     = int32(C + 0x280)
active records   = pointer(C + 0x288)
pending count    = int32(C + 0x290)
pending records  = pointer(C + 0x298)
record stride    = 0x60
```

The global is constructed through `0x29f12c0` and published at `0x2e0dacf`. Its constructor installs vtable `base+0x3daf258`.

**Established — record fields:**

| Offset | Static interpretation |
|---|---|
| `+0x18/+0x20/+0x28` | Three float64 world-position coordinates |
| `+0x30` | Float32 radius |
| `+0x3c` | Activation byte |
| `+0x44` | Countdown before activation |
| `+0x48` | Incrementing record identifier |
| `+0x4c` | Progress counter |
| `+0x50` | Area discriminator |
| `+0x58` | Flags |

Evidence: record construction/copy at `0x2a004bc–0x2a0051f` and `0x2a008d9–0x2a00960`; active-table update at `0x2a74fed–0x2a75211`.

**Established — independent position/radius corroboration:** `catcher::sIsInAnnihilationArea` is registered to `0x2a92560`. It reads the active table, filters area and activation, and compares the supplied position with record position/radius at `0x2a92598–0x2a9261f`. The distance test uses the horizontal components.

**Inferred — event detection:** Observe newly queued identifiers and their stored positions, then distinguish “queued” from activation-byte transitions. An existing active record is not evidence of a new voidout. Cache invalidation is necessary when the manager/world changes.

**Established — native enqueue function:** `0x2a003d0(C, catcherIdentifier)` searches `C+0x88/+0x90`, using `0x110`-byte catcher records and identifier `+0x20` (`0x2a00422–0x2a00473`). It prepares a crater record and appends it to the pending table (`0x2a00870–0x2a00960`).

**Established — no arbitrary-position contract here:** The enqueue function derives position from catcher data and resource-dependent calculations. Its second argument is an identifier, not a position pointer.

**Established — crater materialization:** `0x2a014e0(C, record)`:

- Requires the cached `CraterEntityResource` at `C+0x2a0`; resource `+0x80` is cached there at `0x2a1cdd1–0x2a1cdff`.
- Checks world availability through `0x1ddd0f0`.
- Calls resource virtual `+0x88` at `0x2a0154d`.
- Applies the record transform through `0x22dff80` at `0x2a015f7`.
- Sets entity radius-related fields `+0x35c/+0x360`.
- Registers the entity at `0x2a01658–0x2a01674`.
- Registers a world influence through `0x2e59bc0` at `0x2a0168d–0x2a016a5`.

**Established — progress export is not a creator:** `catcher::sAnnihilationProgress`, `0x2a91050`, conditionally adds its integer argument to `C+0x2b0`. The update consumes it into record progress at `0x2a75131–0x2a7515a`.

**Established — persistence:** The environment serialization path calls `0x2a90d80(C, writer)` at `0x2e1e2db–0x2e1e2ea`. That writer serializes active record positions, radius and additional fields at `0x2a90e1a–0x2a90ef4`.

**Inferred — save risk:** Crater records can persist. This does not establish that enqueueing immediately writes a save to disk.

**Established — area side effects:** First activation calls `0x2a1c710(C, position, radius)` at `0x2a75091–0x2a750a1`. That routine performs an area query, processes its results through `0x2d80630`, and calls two additional radius-based handlers, `0x2bdd2b0` and `0x2afff60`.

**Established — local-player/game-flow coupling:** The enclosing catcher annihilation path enqueues the crater at `0x2a57c3f`, selects damage type `0x12e` at `0x2a57c74–0x2a57c7d`, and submits it against the local porter at `0x2a57d44–0x2a57d65`. Metadata names `0x12e` `CatcherAnnihilationAttack`. An alternate branch submits a game-flow request through `0x341f840` at `0x2a57d78–0x2a57dab`.

**Inferred/unknown — remaining side effects:** Exact cargo destruction, structure removal, Chiral-network changes, terrain deformation/collision and the alternate branch's precise game-over behavior were not fully traced. None is established absent. Calling the enclosing annihilation path on receipt of a partner packet risks affecting the local porter and persistent world.

### Separate visual effects and remaining risks

**Established — separate crater-effect component:** `DSCraterEffectComponent` descriptor `0x4c0ba70` names a `0x128`-byte component. Its message table connects initialization to `0x2aba0f0` and updating to `0x2ac59a0`.

**Established — particle creation primitive:** Initialization creates particle instances through `0x1bc7fe0`, using the owning entity's position and particle resources:

```text
0x2aba1d8–0x2aba227   resource +0x20
0x2aba2be–0x2aba313   resource +0x28
0x2aba448–0x2aba496   resource +0x30
0x2aba5c8–0x2aba616   resource +0x38
```

The update positions/restarts an instance through `0x1e0b020` and `0x1bc1e30` at `0x2ac5aff–0x2ac5b5a`.

**Established — annihilation particle resource leads:** Reflected fields named `AnnihilationEffectParticleSystem` occur at member records `0x4bf4828` and `0x4c077a8`.

**Inferred/unknown — visual-only voidout:** Separate particle machinery exists, but this pass did **not** establish a standalone, safe, complete visual voidout explosion. The crater-effect component may supply continuing crater ambience rather than the initial explosion. Resource acquisition, lifetime, complete initialization side effects and teardown remain unresolved.

**Inferred — integration boundary:** The conservative next implementation is read-only telemetry with explicit unknown states, followed by isolated animation experiments. A gameplay voidout or crater call should not yet be wired to received partner events.

---

Changed files: none. Ten pinned instruction assertions passed; executable hash remained unchanged; Git remained clean at the supplied start commit. No orchestrator refinements appeared in the inbox. No live checks, builds or test suite ran.

**Status (2026-11-12):** the read-only detection is wired (`mod/vitals.h`: the dead bit, `Is_Dead`, `Is_Drag`, `Int_Is_GazerCatch`, and `Is_Crouch` as a check). Live: the control bytes are at the porter entity the mod already uses (`Is_Crouch` followed the stance key), and an alive porter read not dead and not caught; a real death or catch has not been observed. Resting, tried and dropped (2026-11-12). Read from the porter's animation manager slots: sitting down (the stance key
held, or by himself after about a minute idle) shows `Is_TakeABreak` 1, `TakeABreak_State` 1.0, `Is_Crouch` 1,
`Crouch_Rate` 1, `Is_Actions` 1, `Is_BasicAction` 0, `Temporary_Bool5` 1, `Temporary_Float8` 1; asleep adds
`Temporary_Float3` 4. Set by name on the partner body (the bool as a replayed action, the three values with it), the
body stood upright for as long as the state was reported, and no longer crouched either; with only the crouch flag it
crouched as before (pictures with the body in view, the stand-in partner's `--flag`). So the break state is entered
but its pose does not play on the body; what else it needs is unknown. A resting partner is shown crouched, as before
(a sitting porter reports crouch). The porter registers 295 animation controls at `0x1883600..0x1886600`.

A way to cause a death in a test, tried and dropped (2026-11-12): `Entity_ExportedKill` (registered as `Kill`, thunk `0x2361bf0` to `0x234c610`: entity, a second pointer, a hit record that may be null) called on the local porter from the game thread, with the second pointer null and then the porter itself. Both times a job thread faulted reading `0x60` at `0x243b139` (called from the player's code at `0x27326c7`, which takes a pointer from `+0x5a0` of an object or falls back to a null register) and the main thread hung; the copy had to be stopped. No real death has been read yet.

Tried and dropped the same day, each checked on screen with the body in view: (1) the bool controls `Is_Dead` and `Is_Drag` set on the partner body's animation manager by name, like `Crouch_Rate`; (2) the entity's own control request table, written the way the game's setter `0x273f7f0(entity, control, value)` does (bit 2 = set, bit 4 = the value; `0x2741c80` forces a control true with bit 1; 0x8c controls of 12 bytes). The body stayed standing with both. (A first read-back of the body's table after (1) proved nothing: that table is the request side, which the named setter does not write.) The mod now lays the body's transform on its back instead (`puppet.h`). Earlier status (2026-11-09): nothing of this is wired. Crouching already reaches the partner body (`Crouch_Rate` from the presence crouch flag); the struggle and death poses, alert levels and voidouts stay parked (a gameplay crater must not be driven by partner events).

## Info log: the message feed, and a custom line in it

**Evidence:** 2026-11-10.

Static, pinned executable, RVAs relative to `0x140000000`; table and queue contents read live (read-only).

**Established — the node-graph binding:** `DSUINodeGraphBindings_sShowInfoLog` is registered at `0x30159a2` to
`0x30550e0` (a jump to `0x3056110`). With a table item it formats the item's localized text with up to three string
arguments (`0x3092d10`); without one it hashes a symbol name and looks the item up (`0x30929a0` -> `0x30929f0`;
an unknown name shows "Not found info log table item"). Both end in the same add.

**Established — the HUD object:** `0x307a4f0` returns `*(owner + 0x48)`, where `owner = *(base + 0x7c00128)` is
the UI owner global that `0x30125a0` returns (the hologram-name list hangs off the same owner at `+0xf0`). Live,
that object's vtable is `base + 0x3e53850` (`DSUIInfoLogHUDLogic`). Its fields: `+0x20` the item table (count at
table `+0x20`, item pointers at table `+0x28`; 572 items live), `+0x28` the queue, `+0xfd0` a slim reader/writer
lock (the imports at `0x3b3a518/528/538` are `TryAcquire/Acquire/ReleaseSRWLockExclusive`) taken around an add
(`0x3092bae`..`0x3092cf4`).

**Established — a table item:** `+0x20` id (hash of its symbol), `+0x28` localized text resource, `+0x30` icon,
`+0x31` colour, `+0x32` sound, `+0x34` a float added to the UI clock for the entry's time (0 on every item read
live), `+0x38..+0x47` one byte per HUD state the item may show in, `+0x48/+0x49` flag bytes. Live examples:
"20 minutes have passed." (icon 0, sound 3, states `0x8200`), "Cargo damaged." (icon 0, `0xa010`),
"{1} Like(s) received from {0}." (id `0x7a15e274`, icon 3, `0x1200`), "Like(s) awarded to {0}." (icon 0, none).

**Established — the add:** `0x3084d10(queue, UI string*, id, icon, colour, sound, float time, flags, uint32* states)`
(the call at `0x3092cda`: `rcx = hud + 0x28`, `rdx` the formatted text, `r8d` the item id, `r9b` the icon, then on
the stack colour, sound, `float(UI clock) + item +0x34`, `8` if item `+0x48` | `0x20` if `+0x49`, and a pointer to
the state mask: bit i for item `+0x38+i`, bit 0 always). The queue is 100 entries of `0x28` bytes (text handle,
id `+8`, order `+0xc`, icon/colour/sound `+0x14..+0x16`, time `+0x18`, flags `+0x20`, states `+0x24`) with its
count at `+0xfa0`; the add keeps them in time order and copies the text (`0x191caf0`). It needs nothing else: no
item, no record. The UI clock is the double at `*(base + 0x7be6318) + 0xd0`. The text is the native UI string
(`0x191ca20` from UTF-16, `0x191cad0` release), the same type the hologram name uses.

**Used by the mod (`notice.h`):** one add per notice with a finished text, id `0x434f4f50`, icon 0, colour 0, sound 3,
states `0x8201`, flags 0, time = the UI clock, under the lock; the HUD object is re-read and checked by its vtable on
every call. Live result: see STATUS.md.

## Other projects checked against this build, and a private-server trial

**Evidence:** 2026-11-11.

Pinned build 13300582 (`ds.exe` SHA-256 as above). Three public projects were read and tested against the
executable. Their code is not used here: two carry no license and one is GPL-3.0, so anything taken from them
has to be re-derived on this build. All addresses are RVAs.

### A private server exists and its client hooks fit this build

[Skippeh/parcel-thief](https://github.com/Skippeh/parcel-thief) (commit `01f7cbc`, no license file, last pushed
2024-11) is a server for the Director's Cut's online layer: built objects and vehicles ("Qpid objects"), lost
cargo and shared lockers ("missions"), player paths ("roads"), highway resources, likes and wasted baggage. Its
client is a DLL that does three things in the game process.

Observed (static, file scan of `ds.exe`, each pattern exactly one match):

| What its client uses | RVA here | Note |
|---|---:|---|
| String constructor from a C string | `0x190aa00` | builds the engine's counted string (ref count, CRC, length before the bytes) |
| String destructor | `0x190ad20` | |
| "Read incoming data" (mode, in string, out string) | `0x19da0e0` | the client replaces it: mode must be 2 |
| "Write outgoing data" (mode, in string, out string) | `0x19da6a0` | the client replaces it: mode must be 2 |
| Auth address pointer (its hard-coded Steam offset) | `0x4dfa130` | holds `0x144dfa108`, a string object whose text is `https://prod-pc-15.wws-gs2.com/auth/ds` |

- The same project documents the transport: JSON bodies; in its replacement the body is AES-256-GCM with a
  12-byte random nonce in front and the 16-byte tag at the end, under that project's own fixed key, and vectors
  are integers scaled by 100000. The server answers the auth request with a gateway address for everything else.
- The executable names three more hosts: `clientconfig.api.wwsga.me` and `ds15xs.api.wwsga.me` (with `.dev.`
  twins) next to the strings `TelemetryClientConfig` and `/clientConfig`.

Observed (live, one test copy, enforce network policy, 2026-11-11):

- That project's Linux server build (release `build/replace_pg-embed_dep/2024-07-18_2`, zip SHA-256
  `8ab02795...a15610`) starts on loopback with a placeholder Steam web API key and serves its frontend.
- Its client DLL (same release, zip SHA-256 `e1ea91f1...a3749f`) injected about 100 ms after process start: the
  DLL's initialisation failed and the game exited before the mod started. No error line was written, cause
  unknown.
- Injected into the same copy once it was in gameplay: "Successfully injected", so the four patterns matched in
  memory and its three hooks were installed next to this project's proxy and mod. The copy kept running.
- In that run the game made exactly one outbound attempt of its own, `WinHttpConnect clientconfig.api.wwsga.me`,
  refused by the policy. It never tried the auth address, before or after the injection, so the local server
  received no request from the game.
- Second trial the same day, with a real Steam web API key on the server and an Episode 3 save: the client DLL
  injected about 2.5 s after process start (once this project's mod had started) loaded without a crash, so the
  auth address was replaced before the title screen. The game loaded into gameplay and again made only the one
  refused `clientconfig.api.wwsga.me` attempt; the server received no request.
- The real saves were unchanged after all runs.

Derived:
- A private server can sit behind the existing network policy with no change to it: loopback and listed partner
  addresses already pass, and the publisher's hosts stay refused.
- The game does not attempt to sign in while its configuration request is refused, with either an Episode 1 or
  an Episode 3 save. That the refused request is the cause is a guess; nothing here shows it.

Unknown:
- What makes the game start the sign-in (the title screen's online step, the result of the `clientConfig`
  request, a profile setting), and whether a local answer to `clientConfig` is needed.
- Whether sign-in succeeds: the server checks the Steam session ticket with a real Steam web API key, which
  this trial did not have.
- Two copies under one Steam account would be one player to the server. Whether the server can tell them apart
  is untested.
- Why injection in the first 100 ms fails.

Static leads for the sign-in gate (2026-11-11, nothing called): no code references the auth pointer `0x4dfa130`
directly. A pointer table at `0x4dfa1f0` lists it first, next to three environment names (`prod-pc`,
`prod-qa-pc`, `dev-stable-pc`) and the reflected enum `EOTGCAuthProvider` (`OTGC` is the prefix of the online
request types). Code at `0x348ccdc` and `0x348ccef` reads that table and `0x348cb3d` reads the neighbouring
string pointer `0x4dfa178`; the enum's descriptor `0x4dfa0b8` is referenced from `0x346fd8d`, `0x34709a4`,
`0x3470cc4`, `0x3470f2a` and `0x34afb49`. The function around `0x348cb3d..0x348ccef` is therefore the likely
builder of the sign-in request, and its callers are where to look for what decides to sign in. `/clientConfig`
is referenced from `0x2afe15d`.

Next step for an integration of our own: set the auth address from `mod.json` in the mod itself (the pointer
above), and replace the two data functions with our own AES-GCM (Windows CNG has it), instead of a second
injected DLL. Then find the sign-in trigger.

### Function signatures from a music-player mod: all 31 match

[HamzaEzzRa/Walking-Man](https://github.com/HamzaEzzRa/Walking-Man) (commit `13669fb`, GPL-3.0) locates 31 game
functions by byte pattern. Each pattern matches exactly once in this build's file. The ones relevant here:

| Its name | RVA here | Relation to our notes |
|---|---:|---|
| `GetBooleanFact` (fact resource, fact resource) -> bool | `0x1b09ba0` | reads the fact database global `0x5794720` (the one in "Story progress" above) and calls `0x1afcc10` |
| `GetNotificationPool` | `0x307a4f0` | new here |
| `DrawNotificationText` | `0x3084d10` | new here |
| `CreateRuntimeUITextFromString` | `0x191c9e0` | 0x40 before our UTF-16 builder `0x191ca20` |
| `TryFreeRuntimeUIText` / `AssignRuntimeUIText` | `0x191cad0` / `0x191caf0` | |
| `UpdateRuntimeUIText` | `0x3646c40` | the same function as our "set text element" primitive |
| `InGameUIDrawElement` / `InGameUIUpdateElement` | `0x3049850` / `0x30354a0` | |
| `RenderTask` | `0x197f330` | |
| `GamePreLoad` / `GamePreExit` | `0x1d1f090` / `0x1a12a20` | |
| `ProcessControllerInput` | `0x2dc6440` | |
| `InGameFlagUpdate` / `InGameAreaUpdate` | `0x36adb4` / `0x2bf11d0` | |
| `PostMenuExit` | `0x2694a70` | |
| `PlayUISound` | `0x303e8e0` | |

Two of them land on functions this file had found independently, which supports the rest. None was called or
hooked here; argument meanings beyond the table are that project's and UNVERIFIED.

### A 2022 type dump: names carry over, offsets often do not

[Nukem9/HZDCoreEditor](https://github.com/Nukem9/HZDCoreEditor) (commit `af45dd8`, no license file) contains a
dump of the original release's reflected types: 4470 classes with member offsets, including the online ones
(`DSNetOnlineObject*`, `DSNetSync*`, `DSQpid*`, `DSOnline*Mission*`, `OTGC*` requests) and a save-state reader.

Method: this build keeps a member descriptor of 0x38 bytes per reflected field in `.data` (type pointer at +0,
member offset in the low 16 bits at +8, name pointer at +0x10), in contiguous runs per class; the known
`CurrentEpisodeHashFact` descriptor at `0x4dc3cf0` has this shape. A scan found 30635 descriptors in 6555 runs.
Each dumped class was matched to the run sharing most of its member names (at least 60 %).

Result: 2448 classes have every dumped offset unchanged, 641 only gained members, 686 have at least one member
at a different offset, 695 found no run. Of 90 online, cargo and road classes: 39 unchanged, 18 gained members,
19 moved, 14 unmatched. Example: `DSMissionGoalsResource.CurrentEpisodeHashFact` is `+0x68` in both, while
`CurrentEpisodeIndexFact` (`+0xa0` here) is absent from the dump.

Derived: use the dump for names and structure, and read every offset from this build's own descriptors. The
run matching is a heuristic (adjacent small classes can share a run), so the counts are approximate.

## Sign-in and the online protocol

**Evidence:** 2026-11-11.

Pinned build 13300582; all addresses are RVAs. This replaces the open questions of the trial above: the game signs in
to a server of our own, with no code from other projects.

### Why the game never signed in

Observed (static, then live in one test copy):

- The online manager is the global at `0x7c192f0` (size 0xb0, constructor `0x348c550`). Its bytes `+0x59..+0x5b` start
  as 1, 1, 0; `+0x98` holds the value of the command-line option `-otgc_s`. `0x4dfa138` points at the global.
- The login task (`DSNetLoginManager`) is the global at `0x7c16740` (`0x4df8d78` points at it). Its update `0x346f760`
  runs only while the task state at `+8` is 2 and switches on a step byte at `+0x38` (table `0x346fae0`): 0 start,
  2 waiting for the Steam ticket, 5 waiting for the sign-in answer, 6 waiting for the version answer, 7 signed in,
  8 failed.
- Step 0 (`0x346f440`) gives up before any request when the manager's `+0x5b` is set (error 0xcc4e), when the service
  map at `0x7c1ea48` has no `net.param` entry (0xea61), or when that entry's byte `+0x20` is 1 (0xcc4d) or 2 (0xcc4e).
- The task is started by `0x346f690(task, force)`. Its callers are the title menu's message handler `OnLogin`
  (`0x322f830`, in the handler table at `0x4d55288`) and a lazy path for single online objects (`0x349d860`).
- Live, with the network policy on `enforce`: `+0x5b` was 0 and `net.param` `+0x20` was 0, but the task state stayed
  0 through the title screen, Continue (pressed by scripted key) and loading. Nothing asked for a sign-in.

Derived: the refused configuration request is not the gate. The `OnLogin` message does not arrive in a modded copy;
what sends it in a normal game is unknown.

### What the mod does (`mod/online.h`)

- The sign-in address is the engine string object at `0x4dfa130` (a pointer to the characters; the header in front is
  reference count, hash or 0xffffffff for "not computed", length, capacity). The request builder `0x348cb10` reads it
  through the table at `0x4dfa1f0` on every sign-in, so replacing the pointer with a mod-owned string is enough.
- Every gateway body passes `0x19da0e0` (incoming) and `0x19da6a0` (outgoing): one caller each (`0x19d8d4b`,
  `0x19d9187`), always mode 2, which is base64 of an authenticated cipher (12-byte nonce, 16-byte tag) under a 32-byte
  key string at `0x4593388`. Both are replaced by a pass-through that assigns the input string to the output
  (`0x190adf0`) and returns true.
- `0x346f690(task, 0)` is called on the game thread while the task is idle.

Observed (live, loopback): with these three, the game sent the sign-in request, accepted the answer, asked the
gateway for its version and reached step 7.

**Signed out by another game's ticket (2026-11-21, static read after live logs).** Every two-copy group run on one PC
logged `ONLINE login task state 3 step 3` in the copy launched first, minutes after `state 3 step 7 (signed in)`, at
about the time the second copy signed in; the second copy never did. Step 7 sets the task state to 3 (done,
`0x141b95bc0`). The task's Steam ticket listener `0x34714a0` (its `this` is task `+0x338`) checks only the answer's
result (`+4` == 1), writes the task's own ticket as hex into `+0x348`, sets **step 3** and calls the request builder
`0x348cb10`; it checks neither the task state nor the ticket handle. A ticket answer of the other process (same Steam
account) therefore knocks a done task to step 3, where nothing moves it: the update `0x346f760` runs its steps only at
state 2, and the mod's five later asks through `0x346f690` changed nothing (it only starts the parent task
`*(0x7c141e0)` when that is at state 0 or 6). `0x346f680` (step == 7) is false from then on; the mission manager copies
it into `M+0x46c` each update (`0x347feff`) and skips its whole timer and send block (`0x3480120`) while it is 0, so no
`findMissions`, `addMissions` or `setMissionProgress` leaves that game (live: the copy launched first was handed nothing
and read `M+0x46c` 0). When `M+0x46c` turns 1 again the manager zeroes its find timers (`+0x448`, `+0x44c`) and asks at
once. The mod writes step 7 back while the task is at state 3 step 3 after it was signed in (`online.h` `Resumer`);
nothing was sent in between (the update did not run), so the session stays valid. A lone game is not affected (its own
ticket answer arrives while the task runs at state 2).

### The protocol

Observed (live, against a logging server and then `world/`):

1. `GET <address>?provider=steam&display_name=&code=<hex of the Steam session ticket>` with a fixed `Authorization:
   Basic` header, `x-game-id: ds`, `User-Agent: Guerrilla`. The answer is `OTGCAuthResponse` as JSON: `user`
   (`provider`, `providerId`, `id`, `entity`, `displayName`, `display_name`) and `session` (`zone`, `token`,
   `gateway`, `properties`, `roles`).
2. `GET <gateway>/e/getVersion` with `Authorization: Bearer <token>`. The answer must carry `major` 0 and `minor` 12
   (compared at `0x346f83a`; anything else fails the login with 0xcb23).
3. Then `POST <gateway>/e/<name>` calls. With plain bodies the request body is `{"data":"<JSON>"}` with the inner
   quotes not escaped (the game puts what used to be base64 text between the quotes), and a plain JSON answer is
   accepted. Seen with an Episode 3 save right after loading: `getRankingSchedules`, `getOrderedMissions`,
   `getWastedBaggages`, `findMissions`, `lookup`, `findQpidObjects`, `getHighwayResources`, `reverseLookup` (the Steam
   friends list), `getLikeHistory`.
4. The ticket's bytes 12..19 are the 64-bit Steam id (little-endian).

The executable names 45 gateway calls (`strings`, prefix `otgc://gateway/`).

### Message layouts from the reflection data

Method: a reflected class has a descriptor whose first qword ends in `ffffffff` with kind 4 in byte 4, the number of
bases in byte 6 and the number of members in byte 7; the size is the dword at `+0x14`, the name pointer at `+0x40`,
the bases at `+0x60` and the members at `+0x68` (0x38 bytes each: type, offset, name). A second block that names the
class points (at name `+8`) to the JSON keys: 0x30-byte records of member name and key. Enum descriptors (kind 3) have
the value count at `+0xc`, the name at `+0x10` and 0x28-byte value records (value, name) at `+0x18`.

Result: 129 classes named `OTGC…` with 470 members, 23 of them without a JSON key. The ones used so far:

| Class | Members (JSON key: type) |
|---|---|
| `OTGCAuthResponseUser` | `provider`, `providerId`: WString; `id`: String; `entity`: map; `displayName`: WString; `display_name`: String |
| `OTGCAuthResponseSession` | `zone`, `token`, `gateway`: WString; `properties`: map; `roles`: array |
| `OTGCGetVersionResponse` | `version`: WString; `major`, `minor`: int32 |
| `OTGCCreateObjectPost` | `x`, `y`, `m`, `px`, `py`, `pz`, `rx`, `ry`, `rz`: int; `t`, `st`: String; `exp`, `q`, `p`, `lp`: int32; `c` comment, `ri` rope, `si` stone, `bi` bridge, `pi` parking, `vi` vehicle, `ei` extra, `ci` customize; `tags`; `mt`, `rmt` materials |
| `OTGCObjectResponse` | `id`, `c`, `t`, `st`: String; `m`, `l`, `r`: int arrays; `exp`, `lp`, `q`: int32; `ut`: int64; `mt`, `rmt`, `bgs`, `cm`, the same info blocks, `tags` |
| `OTGCFindQpidObjectsBody` | `q`, `aid`: int32; `u`: strings; `ro` road, `m` missions, `o` (`ct`: map of type to count) |
| `OTGCFindQpidObjectsResponseSet` | `ro` roads, `m` missions, `oa`, `ob`, `od`, `oe`, `op`: object arrays |

Object types on the wire are the value names of the enum `OTGCCommonObjectType` (`0x4d82c30`), in value order:
`m z c p a r l s w b t v k n h e u i o x g j d`.

Observed (static): the function that fills an upload's query (`OTGCCreateObjectQuery`: grid `x`, `y`, `m` and type `t`;
the switch at `0x2caebe6` on the construction type byte at `+0x34`, tables `0x2cafe64` and `0x2cafe28`) picks the
letter from the structure's `EDSConstructionPointType` (the type number of the construction table, "Structures"
above; enum descriptor `0x4c33550`, 49 names):

| Construction type | Letter |
|---|---|
| 3 `PlayerSafetyHouse` | `s` |
| 6 `PlayerPost`, 7 `NetPost` | `p` |
| 9 `PlayerWatchTower` | `w` |
| 12 (unnamed, `_#1`) | `a` |
| 15 `PlayerCharger` | `c` |
| 18 `PlayerRainShelter` | `n` |
| 25 `PlayerLadder` | `l` |
| 28 `PlayerFieldRope` | `r` |
| 36 `RoadRebuilder` | `h` |
| 22 `PlayerZipline`, 31 and 34 (bridges), 41, 44 (unnamed) | own code blocks with extra data; letters not read yet (`b`, `g` and `j` are set in that function) |

Every other construction type takes the default path (no upload query). The game's own list of online object kinds is
the enum `EDSNetSyncObjectType` (`0x4dfaba0`, 24 names: Post, Zipline, Charger, Catapult, SafetyHouse, WatchTower,
Bridge, RainShelter, FieldRope, Ladder, VehicleBike, VehicleTruck, Signboard, NationalRoute, PileStone, Road,
PersonalBaggage, DeliveryBaggage, SupplyMission, Mushroom, ChiralBridge, JumpStand, SpeedCar, CatapultShell).

Observed (live): with an Episode 3 save at Lake Knot the game asked `findQpidObjects` for area `q` 226 (`aid` 22123)
with the counts `t` 33, `x` 3, `b` 2, `v` 4, `n` 1, `h` 5, `e` 5: an area asks only for some kinds. A ladder made by
calling `CreateConstruction` (the mod's test command) was not uploaded within four minutes.

### What the game shows of a structure's builder

**Evidence:** Live, one test copy, Episode 3 save (2026-11-17).

A ladder the porter built while signed in to `coop-world` (on a server holding it for him alone) carried the game's
own hologram above it: the ladder's icon, a like count (0) and the builder's name, which was the display name the
server's `lookup` answer gave for his account ("Porter"). So the name the game shows over a structure is whatever the
server answers for that account id; the server decides it (world/README "Builder names").

### What the game does with a served object

**Evidence:** Live, one test copy, Episode 3 save (2026-11-11).

Method: a logging server on loopback answered `findQpidObjects` for area 226 with hand-made `OTGCObjectResponse`
objects of type `n`; state was read from the process (the construction table, and the lists below).

Observed:

- The online object manager is the global at `0x7c1abf0`. At `+0x1e8` it has a map from area id to three lists
  (24-byte entries, area id at `+8`, value at `+0x10`; lists at value `+8/+0x10`, `+0x18/+0x20`, `+0x28/+0x30`). A list
  element has the object id string at `+8`, its `EDSNetSyncObjectType` at `+0x10` and its state at `+0x11`
  (`EDSNetSyncObjectState`, descriptor `0x4dfa2f0`: 0 Downloaded, 1 Activating, 2 Activated, 3 Zombie, 4 Fail,
  5 AlwaysFail, 6 Removed). The set-state function is `0x349a040` (lists, id, state, area); states from 4 up move the
  element to the third list. With the save alone, area 226 had 89 elements in state 2 in the first list; their ids
  are the type letter and 12 characters (some `o` and 22).
- Served objects of type `n` arrive as type 7 (RainShelter): `n` is the rain shelter.
- The position is `l[i] / 10^exp` in the game's x, y, z (static: `0x3482500`, three divisions by `pow(10, exp)`;
  an `exp` of zero or less counts as 2). `exp` is a decimal exponent, not a time. An object whose `l` does not have
  exactly three numbers is set to AlwaysFail (`0x34824ea`). Live: with `exp` 2 and `l` in centimetres a construction
  record of type 19 (`NetRainShelter`) appeared at exactly the served position.
- An area asks for a number per kind (`ct`); with `n` 1 only the first of five served shelters was tried, the other
  four went to Fail.
- Before that, an object with at least `net.param +0xf0` (3 when absent) tags equal to one fixed string is set to
  Fail (`0x3482150`).
- The created construction record (state 0) was gone again within about three seconds and the element went to state
  6 (Removed), at each of four outdoor positions. The removal method is the manager's virtual at `0x3487d70`
  (state 6, or 3 when its flag is set).
- All five arrays of the answer (`oa`, `ob`, `od`, `oe`, `op`) are read; an object in any of them is kept. After the
  objects arrive the game sends `lookup` with their creators' ids.

- The short-lived shelter record, watched every 50 ms: created, flag bytes `+0x92` 0x20 to 0x60 and `+0x93` 4 to 5,
  `+0x97` 4 to 0 about a second later, gone after about two seconds; the same with material data (`mt`) supplied.
  Positions far from every existing structure gave AlwaysFail and no record.
- Five cairns (`t` `e`, `si` `{"r":1}`, the same positions): two went to the first list as Activated (state 2) and
  stayed; three went to Fail. Then the same through `world/`: two cairns another player had built on `coop-world`
  were Activated in the game and stayed, and one built for another area id never appeared.
- Letters, from the 150 online objects the save holds (id letter against the element's type): `p` Post, `c` Charger,
  `s` SafetyHouse, `w` WatchTower, `b` Bridge, `n` RainShelter, `r` FieldRope, `l` Ladder, `v` VehicleBike,
  `e` PileStone (cairn), `o` Road (23-character ids), `x` Mushroom, `g` ChiralBridge, `j` JumpStand. Ids starting
  with a capital (`B`, `L`) are in the second list.

- Uploads. The third argument of `CreateConstruction` (the bool at request `+640`) is the upload flag: with it set,
  a `PlayerLadder` built outdoors was uploaded at once with
  `{"x":9,"y":7,"m":22123,"t":"l","px":…,"py":…,"pz":…,"rx":…,"ry":…,"rz":…,"exp":5,"q":226,"st":"0","p":0,"lp":0}`:
  positions and angles (degrees) times 10^5 with `exp` 5, `m` the area's `aid`, `x`/`y` a grid cell. Without the
  flag nothing is uploaded.
- The game reads an object's kind from the first letter of the id the server answers with. An id not starting with
  the type letter gave type 24 (none) in the builder's list, state Removed, and a `deleteObject` two seconds after
  the upload. With ids of the game's own shape (the letter and 12 characters) the ladder stayed: state 2 in the
  first list, no delete.
- A kind the area's request did not ask for is refused: a second copy of the same save asked for no ladders (the
  area holds its full number), and a ladder served anyway went to Fail in each of the five arrays.
- A `PlayerRainShelter` built the same way was uploaded (`"t":"n"`, only `rz` set, `"st":""`); a second copy as
  another player received it, made a `NetRainShelter` record at its place and removed it after about three seconds
  (state Removed), like the hand-made ones. The builder's own shelter was in construction state 0.

- Two copies (2026-11-12). A `PlayerBridge30m` built with the upload flag was uploaded as
  `"t":"b","st":"30","bi":{"a":0}` (only `rz` set). A second copy of the same save, signed in as another player,
  asked for bridges (`b` 2), got it, listed it in its first list as type 6 (Bridge), state 2, and made a
  `NetBridge30m` construction record at the builder's position to the decimetre; both were still there 30 s later and
  the builder's game was not given its own bridge back. Both records (the builder's and the net copy) were in
  construction state 0, as heavy structures made through `CreateConstruction` are until the next load ("Structures");
  on screen neither copy drew the bridge with its porter standing next to it (screenshots in both): a structure in
  state 0 is not drawn. The pause menu's System page has a "Log In" item, greyed out while signed in: the title
  menu's `OnLogin` is not the only place the game offers a sign-in. Resting outdoors for six minutes and getting up produced no cairn upload.
- Why it stays pending (2026-11-12, the request queue at manager `+0x56a278` sampled from outside while a copy
  loaded: count, capacity, pointer; 0x6c8-byte requests). The requests for the save's own built net bridges carry
  flag bytes `+0x63d`, `+0x63e`, `+0x641`, `+0x644`, `+0x647` = 1 (most built structures of the save: `+0x641`,
  `+0x643`, `+0x644`, `+0x647`); the game's request for the downloaded bridge has none of those and instead
  `+0x62d` and `+0x639` = 1. `CreateConstruction` sets only `+0x640` (its bool) and `+0x645`. The downloaded bridge's
  request was the same with full material data (`mt`) on the server, and its record stayed in state 0. Other
  producers of requests: `0x2c47b2c`, `0x2c482f0` (clears `+0x647`), `0x2c60312`, `0x2c823c2`, `0x2c8877d` (sets
  `+0x64a`), `0x2c9b86f` (sets `+0x644`); which one the build menu uses, and what the flags mean, is unknown.
  (Offsets here are into the request; `CreateConstruction`'s bool is request `+0x620` and its constant 1 is `+0x645`:
  the "+640" and "+665" of the Structures section above are stack offsets of that function.)
- The flags are not the cause: requests built by the mod (the research command `request`, same steps as
  `CreateConstruction`) with the built set, the save's extra two and the bytes common to both, for a bridge, a rain
  shelter and a postbox outdoors, all gave records in state 0, not drawn. Ladders reach state 2 at once. Solved
  later the same day: request `+0x645` is the wait ("Structures", "What completes a structure"). The game's own
  request for a downloaded object does not set it (live: the received Net bridge's flag bytes at object `+0xa8` are
  `22 c0 20 04 2c 00 01 04 00 00`, no `+0xab & 0x40`, durability 360000, level 1, against `21 c0 10 04 2c 12 00 24 20 00`
  and level 2 for the save's built Net bridges), so something else holds it in state 0, with the receiver's porter
  far away and next to it alike. It is not marked for removal (`0x2c8822a`: `+0xaa |= 0x40`, `+0xab |= 1`, what a failed
  placement check `0x2c3ecb0` does, the likely end of received rain shelters). Candidates: the range test of
  `0x2c35fb0` for objects without `+0xaa & 0x10` (from `0x2c36121`), the globals at `[0x7bf6e88]+0xf/+0x17`, or the
  object not being in the pending list. The builder's side is solved: a request with the upload flag and no wait is
  built at once and uploaded.
- Likes. `OTGCGetLikeHistoryOneResponse` (missed by the first dump): `t` int64, `oid`, `lp`, `lp2` int, `uid` (from),
  `sc` int32 (summarised count), `lt` (like type). The game asks `getLikeHistory` once, about a minute after signing
  in, with `{"uid":"","since":0}`. Live: after another player's `sendLike` for a ladder this game had uploaded in an
  earlier run, the next run's request was answered with that entry and the game kept running; whether it showed or
  counted the like was not observed (that ladder was not in the save the second run loaded).
- Many of one kind (2026-11-16, live, one real game, Episode 3 save, area 226, objects served by `world/`). The game
  asked for a count per kind as before (`t` 33, `x` 3, `b` 2, `v` 4, `n` 1, `h` 5, `e` 5); a kind it does not list,
  like ladders (`l`) in area 226, it does not ask for at all. With 40 cairns on the server, on a 4 m grid in that
  area, the server sent the first 5 by id: the game activated 1 and set the other 4 to Fail. Which of the game's
  placement rules failed them is unknown; how close they stood is the candidate. After the server deleted the
  activated cairn, the game kept it for at least 90 s: it asks for an area only when the area loads, and nothing
  tells it of a removal. What the server makes of this: `world/README.md`, "Which objects a game is handed".
- How far apart (2026-11-17, live, one real game, Episode 3 save, area 226, the game asks `e` 5). Method: `coop-world`
  on loopback, a second player serving cairns on a grid, the game's own lists of online objects read from the process
  (the manager at `0x7c1abf0`, above). 40 cairns on a 4 m grid with the server's `spread` 8: 5 handed, 1 Activated, 4 Fail (as on 2026-11-16).
  3 cairns on a 4 m grid: the server's spread handed only 1. 5 cairns 20 m apart: 5 handed, 4 Activated, 1 Fail.
  5 cairns 40 m apart: 4 Activated, 1 Fail. Derived: the game fails cairns closer to each other than somewhere
  between 8 and 20 m; the server's `spread` is now 20 m. Unknown: why one of five failed at 20 m and at 40 m alike
  (the ground, or the save's own cairns nearby, are candidates), and whether other kinds keep the same distance.

Derived: a served object does persist, and the game uploads what is built with the flag; ladders and cairns work
both ways. Rain shelters are taken down by the receiving game after it has made them, with genuine upload data too;
the cause is unknown (the builder's shelter being unfinished is a candidate).

Unknown: why received shelters are removed; the letters of the remaining kinds (zipline, catapult, truck,
signboard, highway); what distinguishes the five arrays and the second list; the grid cell `x`/`y`; the key names of
the `lookup` answer; and whether a build through the game's own menu sets the same flag (assumed, not seen).
(2026-11-17, static: the second list, the remaining letters, the shelter's removal and the bridge's waiting are read
from the executable in the three sections below; each still needs its live probe.)

### The player's own strand: what in memory is his

**Evidence:** Static (2026-11-17).

Read from the pinned executable only; nothing here was read from a running game. Confidence: **high** for the loads,
stores and branches named (they were read instruction by instruction), **medium** where a meaning is put on them, as
marked. All addresses are RVAs. The mod's reader is `mod/own_strand.h` (game-free; only its structure reader is used
in the mod, by `build_received`).

**Users are small numbers.** The user manager is the global at `0x7c1d780`. It maps a creator string to a user id, a
u32 (`0x34b0100(manager, out id, creator string)`, find-or-add `0x34ada50`; a table at manager `+8`, 24-byte entries:
`+0` hash, 0 = free, `+8` the user id, `+0x10` a 0x30-byte user record). A creator string equal to one of the
manager's two own strings (`+0x20`, `+0x28`) gets the fixed id **1** (the key at `0x3edff4c` is 1); `0x34adf30` is
"id == 1" and `0x34adf40` "id != 0", and both are called all over the online and construction code. The ids are
saved as plain u32s (the save loaders below read them as ints and wrap them with `0x34abdb0`), so 1 is the
signed-in player in every save. Id 0 means nobody known.

**Construction records.** In the construction object (record `- 0x18`; "Structures" above) the record init
`0x2c32760` copies from the build request:

| Object | From request | Meaning |
|---|---|---|
| `+0x30` | `+0x48` | record id |
| `+0x34`, `+0x35` | `+0` | type (`EDSConstructionPointType`), category (`0x2ccf0f0`) |
| `+0xb2` | (type) | owner, `0x2ccf1d0(type)`: 0 the game's own (Stage variant, delivery bases, road rebuilder 36), 1 every Player variant, 2 every Net variant (live 2026-11-07 matched: owner 1 = built by this porter) |
| `+0xb4` | `+0x50` | creator user id (u32, as above) |
| `+0xb8` | `+0x68` | online id (engine string: a pointer to the characters, the length as u32 8 bytes in front) |
| `+0x84` | `+0x4c` | level |
| `+0x3a0` | `+0x608` | build time (record `+0x388`) |

- The request constructor `0x277fde0` sets the creator to 0 and the online id to empty; `CreateConstruction` and,
  inferred, the game's own build leave them so. A structure the porter builds is therefore owner 1, creator 0, no
  online id. When its upload is answered (`0x2cce670`) the object gets the server's id at `+0xb8`; only a road
  rebuilder (type 36) also gets creator 1 there, because the player paved it, while it stays owner 0 (the game's).
- The save keeps both: the save loader `0x2c9a6a3` reads a 0x1c8-byte block per structure (type `+0`, id `+0x48`,
  level `+0x4c`, creator `+0x50` as an int) and the online id as a string, into a request.
- Served objects. The request builder for `findQpidObjects` answers (`0x2c5f880`, one request per accepted object)
  compares the object's `c` with the string at online manager (`0x7c192f0`) `+0x28`; equal means the player's own
  object and the builder picks the **Player** variant, otherwise the Net variant (post `p` 6/7, zipline `z` 22/23,
  charger `c` 15/16, catapult `a` 12/13, safe house `s` 3/4, watchtower `w` 9/10, bridge `b` 31/32 when `st` is "30"
  and 34/35 otherwise, rain shelter `n` 18/19, climbing rope `r` 28/29, ladder `l` 25/26, chiral bridge `g` 41/42,
  jump stand `j` 44/45; every other letter makes no construction here). It sets the request's creator from `c`
  (`0x34b0100`, so 1 for the player's own) and its online id from `id`. An object the game already has (by online id,
  a map at the builder's `+0x1a0`) is not made twice. Own objects must also fit the area's bandwidth: their
  `QpidCost` (config `+0x9c`) is added up against the area's capacity (`0x2c58640`) and the rest are dropped. Objects
  of other players count against `LimitOfNetCreation` (config `+0x94`; `+0x8c`/`+0x90` for the game's own and the
  player's, indexed by the owner byte) and all against 3140 records.
- Derived (medium): "built by this player" in a construction record is **owner byte `+0xb2` == 1**, not the creator.
  The creator is 1 only for what a server handed back as his own, and 0 for most of what he built in the save.
- The own id string at online manager `+0x28` is made at sign-in (`0x347052a`) from two strings of the sign-in
  answer joined by `_` (a `:` in the second becomes `_`; the code also tests the first against "identity"). Which
  answer fields they are is not settled statically: the provider and its id are the candidates. Our server's `c` is
  its player id (`zygo_…`), so whether the game would take an object we hand back as its own is **unknown** (probe 2).

**Online objects.** The manager at `0x7c1abf0` (`+0x1e8`: table pointer, `+0x1f0` count, `+0x1f4` capacity;
24-byte entries: `+0` hash, `+8` area id, `+0x10` the area's lists) keeps per area a value with three lists (count
u32 and pointer at `+8`/`+0x10`, `+0x18`/`+0x20`, `+0x28`/`+0x30`). An element is 0x28 bytes (freed with that size):
`+0` reference count, `+8` id string, `+0x10` `EDSNetSyncObjectType`, `+0x11` state, `+0x14` creator user id,
`+0x18` flags (bit 3 set from a test on the id string), `+0x20` a pointer (not followed).

- The add function `0x3498de0(manager, id, type, area, creator)` puts an element whose creator is 1 in the **second
  list** and every other in the first (`0x34adf30` at `0x3498e29`); `0x349a040` moves states 4 and up to the third.
  The save loader for elements (`0x3498996`) does the same with the creator id read from the save (u32), and starts
  every loaded element in state 3 (Zombie). Answered objects are added on arrival (`0x34844f0`, creator from `c`).
- So the second list is the player's own online objects. The live record above (an own ladder in the builder's first
  list) fits: that element came from the upload path (`0x3485531`, creator from the uploader object), with the
  creator the structure had, 0. Medium: the capital-letter ids seen in the second list (`B…`, `L…`) are the save's own
  uploads in a form the publisher's server gave them.
- When an area's answer is checked (`0x3481f00..0x3482809`), an object whose creator is 1 **skips the per-kind count**
  (`0x34823df`): own objects are never Failed for lack of room in `ct` (they pass two other checks instead, the
  answer handler's virtual `+0xd8` and `0x34912b0` on the global `0x7c19940`). Others need room in the count. Every
  object must not be from a user in the list at `0x7c1c4d0` (a block or relation list, not settled), needs exactly
  three `l` numbers, and must lie in the area it was asked for (`0x3497b40` on the position, else AlwaysFail); the
  arrival code (`0x3484470`) already drops objects with fewer than three `l` or `r` numbers.
- Letters of the remaining kinds (the letter map `0x3487ca0`, read backwards): `z` Zipline, `a` Catapult, `t`
  Signboard, `h` NationalRoute, `e` PileStone, `x` Mushroom, `g` ChiralBridge, `j` JumpStand, `d` SpeedCar, `v` and
  `k` VehicleBike or VehicleTruck by the subtype's hash; `u`, `i`, `o` and `m` map to no sync type here (roads `o`
  have their own path).

**Likes.** The answer's `lp` (`OTGCObjectResponse +0x6c`) is not copied into the build request or the element, and
no field of the construction object was found to hold a like count. Where the game keeps the likes it shows over a
structure is **unknown**; the like history (`OTGCGetLikeHistoryOneResponse`: `oid`, `lp`, `sc`) is the candidate
source. A reader takes likes from the server by online id until then.

**Recipe for a live reader** (all reads; `own_strand.h` does exactly this):

1. Structures: `m = [base+0x7bf4960]`; records as in "Structures" (table ending at `m+0x5699c8`, 0x710 apart, class
   pointer at `+0`, the same `+0x10` at `+0x10`); for each, object = record `- 0x18`: owner `[obj+0xb2]` (u8),
   creator `[obj+0xb4]` (u32), online id `[obj+0xb8]` (string), type `[obj+0x34]`, state record `+0x1e`, position
   record `+0x28` (3 f64), level record `+0x6c`. The player's own: owner 1 and state not 0.
2. Online objects: `o = [base+0x7c1abf0]`; for each used entry of the table at `o+0x1e8` (capacity at `o+0x1f4`): the
   area id and the value; the value's second list holds the player's own (creator `[el+0x14]` == 1); state
   `[el+0x11]` below 4 means the game kept it.
3. Join the two by online id: the area of an own structure is its element's area; an own element with no structure
   (a cairn, a sign, a road) has no position here.

**Live (2026-11-17, one real game, Episode 3 save, signed in to `coop-world` on loopback; read from outside the process).**

- After sign-in, the string at online manager `+0x28` and the user manager's `+0x20` are the server's player id for
  this game (`zygo_` and 28 characters, as `world/` makes it); the user manager's `+0x28` is the provider and the
  provider's account id joined by `_`. So an object the server hands with `c` equal to the player's id is his own to
  the game.
- The save's structures: 225 construction records, 30 with owner 1 and 45 with owner 2 (Net). Every owner-1 record
  had **creator 1**, not 0 as read statically above (the save keeps the creator, and the porter's builds of earlier
  sessions carry 1); about half had an online id from the original online service, the rest none. So "built by this
  player" is owner 1, and creator 1 agrees.
- Configs read (`DSConstructionPointConfig`, metres: `+0x270` / `+0x284` / `+0x288`, `+0x94`): rain shelter 10 / 20 /
  200, both bridges 10 / 20 / 100 (unrealize 1030), ladder 0 / 5 / 5, post 10 / 20 / 100, watchtower 11 / 20 / 250;
  `LimitOfNetCreation` 9999 for each. The byte `[[[base+0x7be6a48]+0x300]+0x39]` was 0.
- Own objects served back (a server built to hand a player his own objects; a cairn, a 30 m bridge and a rain
  shelter uploaded as the same player before the game started): the game added the three elements with creator 1,
  and set all three to Fail (state 4, third list) with no construction record. The game does not rebuild an own
  object its save lacks; `world/` never hands a player his own objects, which stays right.

**Live probe still needed:** (1) a save with structures of the porter: every owner-1 record, its creator (expected 0,
or 1 for a road rebuilder he paved) and online id; the second list's ids against those online ids. (2) After sign-in:
the strings at `[[base+0x7c192f0]]+0x28` and `[[base+0x7c1d780]]+0x20/+0x28` against the server's player id and the
sign-in answer; then serve the player one of his own objects with `c` set to that string and check that the game
makes a Player variant (owner 1, creator 1) and puts the element in the second list. (3) After a like for his ladder:
which bytes of its object change.

### Why a served rain shelter is taken down and a served bridge is not drawn

**Evidence:** Static (2026-11-17).

Read from the executable only. Confidence as above; the conclusions marked "inferred" wait for the probes.

**The path a received structure takes.** The request builder (`0x2c5f880`, previous section) sets, for every
object it makes from an answer, request `+0x625` = 1 (object `+0xa9` bit 7: may be realised), `+0x62d` = 1
(object `+0xaa` bit 5, 0x20: still needs the online placement check) and request `+0x629`/`+0x63d` from a byte at
answer `+0x110` (object `+0xaf` bit 7, and `+0xaa` bit 4, 0x10: skip the range test). The answer check that would set
that byte (`0x34828dd..0x3482921`) shuffles the accepted list and then cuts it to length 0 before the loop that sets
it, so for downloaded objects the byte stays 0; the live flags of the received bridge (`+0xaa` 0x20 without 0x10)
agree. The pending-list walker `0x2c87f20` then, for each pending object:

1. skips it unless its world index (`+0x38`) is the current one;
2. asks `0x2c35fb0(object, 0, …)`, which refuses while any of these holds: `+0xaa` & 0x04 or 0x08; `+0xa9` bit 7
   clear; `+0xb0` & 1 or 8; `+0xaf` bit 7; durability `+0xd8` at or below 0 while the config's rain durability for its
   level (config `+0xa0 + 4*(level-1)`) is above 0; `+0xab` & 0x40 (the build wait) or & 1; `+0xae` & 2 or 0x10;
   `+0xad` & 8; the game-state object `[0x7bf6e88]` `+0xf` or `+0x17` bit 0; a Net safe house (type 4) also needs
   `0x2c35cc0` above 1 unless a fact holds; and then, **unless `+0xaa` & 0x10**, a range test:
   the object must lie outside the walker's exclusion boxes and its distance from the player (`+0x460`, the same value
   the realise/unrealise code compares with the config's `DistanceToUnrealize`) must be at least a threshold:
   20 m for category 15 (catapult shell), 50 m for any non-Net structure, and for Net structures 1000 m for
   categories 1 (safe house), 12 and 13 (the two bridges) and 17 (jump stand), 50 m for the rest. During a load or fade (the game-state bits at `+8`, the byte
   `0x6cdeae9`, or manager `+0x5720a8` > 0) the test is instead "not in view" (`0x283ec70`, `0x193fbe0`);
3. if `+0xaa` & 0x20 (and not `+0x36` == 3, `+0xab` & 2, `+0xaa` & 0x40, `+0xab` & 1): first, if the byte
   `[[0x7be6a48]+0x260+0xa0][0x39]` is set, marks it for removal at once; otherwise runs the placement check
   `0x2c3ecb0(manager, category, position, reasons, …)`. Failing it, `0x2c8822a` sets `+0xaa |= 0x40`, `+0xab |= 1`
   (marked for removal: exactly the flag changes watched on the received shelter, record `+0x92` 0x20 to 0x60 and
   `+0x93` 4 to 5). Passing it clears 0x20 (and for a Net object sets `+0xad |= 1`, clears `+0xaf` & 4). At most one
   placement check runs per walk;
4. asks `0x2c35fb0(object, 1, 0)` again (now also refusing while 0x20 is set) and on success builds it (`0x2c6acf0`,
   state 1).

**(a) The rain shelter** (category 7, Net, threshold 50 m) passes the range test whenever the porter is 50 m or
more away, reaches the placement check and fails it. The check `0x2c3ecb0` records why in a reason block (bytes
`+0x08`, `+0x16`, `+0x1d`, `+0x1e`, `+0x1f`, `+0x21`); its parts, in order, are `0x2c66150` (not read; false fails
with no reason, a set byte gives `+0x21`), `0x2caa420` (the spacing to every existing structure, through
`0x2c65700`: reason `+0x08`), `0x2c63760` (`+0x16`) and `0x2c33a10` (codes 1, 2, 3: `+0x1e`, `+0x1f`, `+0x1d`).
The spacing loop (`0x2c65700`, at `0x2c65b81..0x2c65c21`) holds a Net candidate to the config's
`OnlineAvailableNearestAnothers` (DSConstructionPointConfig `+0x284`, from `BuildBox`) against every structure, and
to `OnlineAvailableNearestSameCategory` (`+0x288`) against one of its own category (the two bridges count as one),
taking the larger of the two configs' values; a Player candidate only to `AvailableNearestAnothers` (`+0x270`).
Inferred (medium): the received shelter fails on that spacing, which is stricter for Net structures than for the
builder's own build, so the builder's real place fails in the receiver's world too. Not excluded: the other parts,
and the flag byte 0x39. Nothing in the served object can change this: no field of `OTGCObjectResponse` reaches
these checks except the position and type. It is a game-side rule; what the server can do is serve positions that
keep that distance, which it cannot know for the receiver's world. A mod-side way is to clear `+0xaa` & 0x20 on a
fresh Net record that came from our server (the check is then skipped, at the risk of overlapping structures).

**(b) The bridge** (category 13, Net, threshold 1000 m) is refused by the range test as long as the porter is within
1000 m of it, so it stays pending in state 0, never reaches the placement check (its `+0xaa` keeps 0x20, as seen
live) and is not drawn. It would be built during the next load out of view (which is what "standing after the next
load" was), or once the porter is 1 km away, and then still has to pass the placement check. Inferred (high for the
branch, medium that nothing else holds it). Game-side rule again; no answer field sets `+0xaa` & 0x10. Mod-side
options: set `+0xaa |= 0x10` on such a record (skips the range test, then the placement check runs), or both that
and clearing 0x20.

**Live probes still needed:**

- Shelter: read the configs: `c = [[base+0x7bf4960]+0x70]`, config of category k = `[c+0x40+8k]` (k 7 rain shelter,
  12 45 m bridge, 13 30 m bridge, 10 ladder), floats `+0x270`, `+0x284`, `+0x288`, and `+0x94` (u32). Serve a
  shelter (`n`) in area 226 at a place inside the area and farther than the largest of those from every record of the
  construction table; expected: it stands (state 1 or 2). Then one at less than `+0x288` from the save's own
  shelter: expected Removed. Read the byte `[[[base+0x7be6a48]+0x300]+0x39]` once (expected 0).
- Bridge: with a received Net bridge pending (state 0, `+0xaa` 0x20), read `[obj+0x460]` while the porter stands by
  it (expected under 1000); teleport him more than 1 km away: expected state 1 within a second or two, then 2 when
  he comes back. Separately, set `[obj+0xaa] |= 0x10` near it: expected built at once if the placement check passes.

### Received structures built

**Evidence:** Live (2026-11-17).

One test copy, an Episode 3 save, signed in to `coop-world` on loopback, which served a 30 m bridge and rain shelters
of another player near the porter. A reader outside the game read the construction records (object = record
`- 0x18`, as above) and, in the last probe, wrote one byte. Flag bytes are quoted from object `+0xa8`.

Observed:

- A record the game made from the server's answer is a Net variant (owner `+0xb2` = 2) with the online id at `+0xb8`.
  It starts in record state 0 with `+0xaa` 0x20 set (still needs the online placement check) and 0x10 clear (the range
  test is not skipped), as the static reading above has it.
- Probe 1: the served 30 m bridge stayed in state 0 with the porter 9 m from it, with him 1378 m from it for 40 s,
  and after he came back. (The static reading expected it to be built once he was 1 km away; what else held it is
  not known.)
- Probe 2: setting only `+0xaa |= 0x10` on that record made the walker run the placement check at once. It failed
  (`+0xaa` 0x20 to 0x70, `+0xab` 04 to 05) and the record was removed.
- Probe 3: the outside reader set `+0xaa = (+0xaa | 0x10) & ~0x20` as soon as a served bridge record appeared (state
  0). The record went to state 2 (built) at once, and its flag bytes then matched those of the save's own received
  bridges from the publisher's service: `21 c0 10 04 2c 00 00 04 20 00` from `+0xa8`.
- Probe 4: served rain shelters were made and removed within about 1 to 3 s (`+0xaa` 0x20 to 0x60), too fast for the
  outside reader to change them first.
- Records the save loads for other players' structures carry `+0xaa` 0x10 already (`20 c0 10 ...` in state 1,
  `21 c0 10 ...` in state 2).

Derived: owner 2, record state 0, `+0xaa` 0x20 set with 0x10 and 0x40 clear, `+0xab` bit 0 clear and a non-empty
online id pick out the records freshly made from a server's answer; the save's records of other players and the
records the game has already refused fall outside, and so do the Net copies the mod makes of a partner's structures
(`CreateConstruction`, no online id). The mod's option `build_received` (`mod/received.h`) writes that one byte for
such records on the game thread. Not yet run with the mod: whether its tick (up to 20 times a second, at the message
pump between frames) sees a served rain shelter before the walker refuses it; whether a structure built this way
stays after a load; what the game does with one that overlaps another structure.

Later the same day, live with the mod: the tick caught a served 30 m bridge in state 0 and wrote the byte; it was
built at once (state 2), unloaded at 1.3 km and built again on the way back. A served rain shelter, 200 m from any
other shelter, was never seen by the tick nor by a reader outside the game polling every 50 ms: it was made and
removed before either looked. The next section is why, and what the mod does about it.

### Received structures kept from their first frame

**Evidence:** Static (2026-11-17).

Read from the executable only (instruction by instruction; confidence high for the loads, stores and branches named).

**Why no tick can get in first.** The construction manager's update (around `0x2cbac30`) calls, back to back,
`0x2c88270`, the queue processor `0x2c85ce0` and the pending-list walker `0x2c87f20`. The queue processor makes a
record from each queued request and right away (`0x2c8652e..0x2c86555`) asks `0x2c35fb0(object, 1, 0)`; when that
passes it builds the record there (`0x2c6acf0(manager, object, 1, 0)`, state 1), otherwise the record goes to the
pending list and the walker takes it in the same frame. So a received rain shelter (range threshold 50 m) is made,
walked, refused by the placement check and marked for removal inside one frame whenever the porter is 50 m or more
from it. A bridge survives to the next frame only because its range test (1000 m) holds it back, which is why the
tick could catch the bridge and never the shelter.

**Where the flags come from.** The builder of requests for a `findQpidObjects` answer is `0x2c5f850` (called through
the slot at `0x3e094d8` of a vtable that also holds the upload answer handler `0x2cce670`; one request per accepted
object; the request is at `rbp-0x70`). It starts from the request constructor `0x277fde0`, whose defaults
include `+0x625` = 1, `+0x629` = 0, `+0x62d` = 0 and `+0x63d` = 1, and then, at `0x2c601c0`:

| Address | Bytes | Does |
|---|---|---|
| `0x2c601c0` | `c6 85 b3 05 00 00 00` | request `+0x623` = 0 |
| `0x2c601c7` | `c6 85 b5 05 00 00 01` | request `+0x625` = 1 |
| `0x2c601ce` | `c6 85 bd 05 00 00 01` | request `+0x62d` = 1 |
| `0x2c601d5` | `0f b6 81 10 01 00 00` | `eax` = the answer's byte `+0x110` (0 for a download) |
| `0x2c601dc` | `88 85 b9 05 00 00` | request `+0x629` = that byte |
| `0x2c601e2` | `88 85 cd 05 00 00` | request `+0x63d` = that byte |

Nothing after these, in the builder or in `0x2c32410` and the queue push `0x2c2acf0`, writes those request bytes. The
record init `0x2c32760` turns them into object bits: `+0x625` into `+0xa9` bit 7 (`0x2c3295a`), `+0x63d` into `+0xaa`
0x10 (`0x2c32996`), `+0x629` into `+0xaf` bit 7 (`0x2c329af`), `+0x62d` into `+0xaa` 0x20 (`0x2c32a7e`; cleared again
for owner 0). `0x2c35fb0` refuses while `+0xaf` bit 7 is set (`cmp byte [rcx+0xaf],0; jl`, `0x2c36019`). The only
place found in the construction code (`0x2c20000..0x2d40000`) that clears it is `0x2c2a130`, the slot at `0x3e09550`
of the same vtable as the answer builder, which also adds the record's creator user id (`+0xb4`) to a list at
`+0x410` / `+0x418` of its object; when the online layer calls it was not read. The save loader (`0x2c9a149`)
sets request `+0x63d` to 1 for the save's structures except one case, which is where the save's received structures
get their 0x10.

**What the three candidates would do.**

- (a) Change the request: the two stores of the builder decide it, so two bytes of its code do it (below). Setting
  the answer's byte `+0x110` instead (the answer check `0x34828dd..0x3482921` never does) would set `+0x629` with
  `+0x63d`: the record would get `+0xaf` bit 7 and stay unbuilt until `0x2c2a130` clears it (when, unknown).
- (b) Make the placement check `0x2c3ecb0` pass for Net records: it is shared with every placement (the walker for
  all owners, and the build checks), so it needs new code to tell a server's record apart. Not taken.
- (c) Run the mod's scan between the queue processor and the walker: a call-site hook at `0x2cbac43` (`call
  0x2c87f20`) with a trampoline within 2 GB of the image, and mod code in the game's frame. The mod has no such hook;
  it also comes too late for a record the queue processor builds or refuses itself. Not taken.

**The change (mod option `build_received`, `mod/received.h`).** Two bytes, nothing else:

- `0x2c601d4`: `01` -> `00`. Request `+0x62d` = 0: no `+0xaa` 0x20, no online placement check.
- `0x2c601e4`: `cd` -> `b9`. The answer's byte is stored to `+0x629` a second time instead of to `+0x63d`, which keeps
  the constructor's 1: `+0xaa` 0x10, no range test. `+0x629` keeps the answer's byte (0).

The record is then made with `+0xaa` 0x10 set and 0x20 clear (the flags the live probe wrote from outside and the
mod's scan writes), passes `0x2c35fb0(object, 1, 0)` in the queue processor on everything these bytes reach, and is
built in the frame it is made, as the game builds the save's records of other players. The same request defaults
are those of `CreateConstruction`, whose Net post, rain shelter, watchtower, zipline and 30 m bridge were built at
once with `+0x645` clear ("What completes a structure"); the builder does not set `+0x645`. What else it affects:
every request built from a `findQpidObjects` answer, and only those, so also a Player variant if a server ever handed
the player his own object (live, the game failed those before making a record, and `world/` never hands them). Not
affected: the porter's builds, `CreateConstruction` (the mod's copies of a partner's structures), the save's records,
roads. Skipped for received structures, as for the save's: the spacing and the other placement rules, the walker's
exclusion boxes and the "not in view" wait during a load; the walker's `+0xad |= 1`, `+0xaf &= ~4` for a Net record
that passed the check does not happen, which leaves the bytes the save's received bridges have. Still applied: the
answer check (counts, area, block list), the record limits, and the other conditions of `0x2c35fb0` (durability,
`+0xae`, `+0xad`, the game-state bits, the Net safe house rule).

Each byte is a single write, and either one alone gives a state the game makes itself (`+0x62d` 0 alone: no placement
check, the range test waits; `+0x63d` 1 alone: the range test skipped, the placement check runs). The mod checks the
builder's first nine bytes and the 0x28 bytes from `0x2c601c0` (unique in the executable) before it writes, reads them
back after, and puts back what it wrote if a write fails. It writes them once, right after it points the sign-in
address at the server and before it asks the game to sign in, so no answer is processed while they change.

**Live probe still needed:** with the option, serve a 30 m bridge and a rain shelter near the porter: both records in
state 2 within a second of the answer, `+0xaa` 0x10 without 0x20, `+0xaf` bit 7 clear, the elements Activated (state 2)
in the area's first list, the log line `RECEIVED answer requests changed`, no `RECEIVED building` lines (the scan finds
nothing to do), and the bytes at `0x2c601d4`/`0x2c601e4` read `00`/`b9`. Then out of range and back, and after a load.
(Live later that day: the bridge as expected, the shelter still removed. The first of the two bytes changed since; the
next section.)

### Why received rain shelters are removed

**Evidence:** Static (2026-11-17).

Live (2026-11-17, after this section was written): with the change below, a served 30 m bridge's record had `+0xaf`
0x24 like the save's received structures, and a served rain shelter placed on the ground (height read from the
porter's position there) was Activated, built (state 2) and still standing minutes later. The shelters served before
had all been about 40 m under the ground at their places (heights taken from cairns elsewhere), so the floor check
alone accounts for their removal; whether the area check would also have removed a shelter on the ground was not
tried.

Read from the pinned executable only, instruction by instruction; nothing here was run. Confidence: **high** for the
loads, stores and branches named, **medium** where marked. All addresses are RVAs. The question: with the request
change above, a served 30 m bridge was built straight from the answer, and a served rain shelter (more than 200 m from
any other shelter) was still removed, its element in state 6 (Removed) and no record left.

**Ruled out.**

- Durability (high). The queue processor calls the new record's slot `0x10` (`0x2c612e0`, at `0x2c863fd`) before it
  asks `0x2c35fb0(object, 1, 0)` (`0x2c8653b`). With no early return, that function sets durability `+0xd8` to the
  config's `RainDurabilitySec` for the level (`DSConstructionPointConfig +0xa0 + 4*(level-1)`, `0x2c6196c..0x2c619b4`)
  whenever `+0xd8` is zero. A received record starts at zero (request `+0x7c`: the request constructor `0x277fde0` zeroes
  it, and the answer builder never writes it; `ut` and `mt` are not read for it), so by the check its durability is the
  config's and the condition "durability at or below 0 while the config's is above 0" cannot hold. This is where the
  received Net bridge's 360000 came from (2026-11-12). Nothing a server sends changes it.
- The byte `[[base+0x7be6a48]+0x300]+0x39` (high): in the construction code only the walker's placement branch reads it,
  and that branch no longer runs on a received record; live it was 0.
- Per-kind counts (high). The answer check (`0x3481f00..0x3482809`) settles counts, the block list, the area and the
  kind's availability before any record is made, and an object it refuses goes to Fail (4) or AlwaysFail (5) with no
  record. Received shelters got a record (2026-11-11/12) and ended in Removed (6). In the construction code state 6
  comes only from a record's teardown: slot `0x20` (`0x2c45760`, the same in every construction class) calls the
  uploader's slot `0x30` (`0x3487d70`, at `0x2c4585c`) for a Player or Net record, which sets the element to 6 (3 when
  object `+0xad` bit 7 is set) through `0x349a040`. (The other setters of 6, `0x349c1a0` for the save's timed list and
  `0x349f9c0`, are not construction.)
- The range test and the placement check: skipped by the request change, live.

**What removes it: a floor recheck, then two checks the bridges never get.**

1. A record made from an answer starts with object `+0xaf` 0x04 (live: every received record read so far, `... 04 ..`
   at `+0xaf`): bit 2 is request `+0x63b` (constructor 1, record init `0x2c32c8c`), "floor checked"; 0x20 is request
   `+0x63e` (constructor 0, `0x2c32ca5`), "area checked", clear.
2. The record handles the message `MsgRecheckFloor` (descriptor `0x4c6ab10`, vtable `0x3d7cc18`; its handler table
   entry `0x4c39ff0` gives `0x2cdf170`, which jumps to `0x2c716a0`). For a message whose `+0x10` is 0x13 and whose
   `+0x90` is not 2, it clears `+0xaf` bit 2 (`0x2c7184a`) unless the record is the game's own (owner 0), of category 1
   (safe house), 9, 12 or 13 (the two bridges; mask `0x3202`) or of type 25, 28 or 37 (mask `0x2012000000`). The other
   place that clears the bit is the walker when a Net record passes the placement check (`0x2c8812c`), the game's normal
   path for other players' structures. Live 2026-11-12: the served shelter's `+0xaf` went from 4 to 0 about a second
   after it was made, after its failed placement check, so it is this message. Which sender sends 0x13: not read.
3. The next update of the record (the base update `0x2cb8790`, at `0x2cba416`; the same block is in `0x2c73db0`, at
   `0x2c7400b`) runs, while bit 2 is clear (or `+0xb0` bit 7 set), the config's unrealize box is valid, the porter is
   within `DistanceToRealize` plus a margin (or the record is built) and `0x2c64a60` agrees: it sets bit 2 and calls
   - the record's slot `0x60`, the floor check (`0x2c346d0` for the rain shelter and most kinds; the bridge class
     overrides it with `0x2d1f5a0`): shape queries built from the config's `HeightShouldBeGround` (`+0x400`) and
     `HeightShouldBeNothing` (`+0x410`); when none finds a floor, or one finds something where nothing should be, it sets
     `+0xaa |= 0x40`, `+0xab |= 1` (`0x2c34d60`); a floor at another height makes the structure again there;
   - then `0x2c43590`, the area check, for a Net record (owner 2) only and only while `+0xaf` 0x20 is clear (it sets the
     bit after its one query), when the config has an `UnrealizeCollisionResource` (`+0x40`): `0x2c65200` overlaps the
     structure's box with the physics world, and a hit on a `DSUnconstructableArea` (`0x4c59590`) or a
     `DSConstructionOfflineArea` (`0x4c59710`) fails it (safe houses and bridges also go through a
     `DSConstructableWhitelistArea`, `0x4c59650`); a failure sets `+0xaa |= 0x40`, `+0xab |= 1` (`0x2c436d9`).
4. The per-record update `0x2c98620` lists a marked record, `0x2c94350` (first in the manager's update) sets it to
   state 3 (`0x2c6acf0`), and its teardown sets the element to Removed (6).

Why the bridge stands: bridges are never sent to step 3 (excluded in step 2, and with the request change they skip the
placement check whose pass would send them), and they have their own floor check. Why the save's received shelters
stand: their `+0xaf` is 0x24 (live), the area check done (the save keeps the bit; the save loader reads it at
`0x2c9a176`, and an older save version counts it as done), and the publisher's players built them on the ground.

Which of the two checks takes the served shelter down is not settled without the world's data. Inferred (medium): the
area check. A `DSConstructionOfflineArea` is by its name where other players' structures are not shown, the check runs
for Net records only (the builder's own shelter, a Player record, never meets it, which fits genuine upload data being
removed in the receiver's same world), and the places served in area 226 were near Lake Knot City. The floor check
(low): genuine upload data is the builder's own place on the same ground.

**What would keep them.** Request `+0x63e` = 1, so the record is made with `+0xaf` 0x24 like the save's received
structures and the area check never runs. Nothing in a server's answer reaches it: the answer builder takes request
`+0x620` from the answer's byte `+0x111`, `+0x648` from `+0x112` and `+0x629`/`+0x63d` from `+0x110`, and those bytes lie
past the reflected members of `OTGCObjectResponse` (size 0x118, `tags` at `+0x100`), so no JSON field sets them. So it is
the mod's: the request change's first byte becomes `0x2c601d0` `bd` -> `ce`, which sends the builder's store of 1 at
`0x2c601ce` to `[rbp+0x5ce]` (request `+0x63e`) instead of `[rbp+0x5bd]` (`+0x62d`); `+0x62d` keeps the constructor's
0 (no placement check) as before, and nothing after the builder writes `+0x63e` (the queue copy `0x28abf70` copies it).
It replaces `0x2c601d4` `01` -> `00`; the second byte (`0x2c601e4` `cd` -> `b9`) is unchanged (`mod/received.h`). The
floor check is not skipped: a shelter served where there is no floor is still taken down, or moved onto the floor
found. What else it affects: every record made from an answer gets `+0xaf` 0x20; the bridges never reached the area
check anyway. Risk: another player's structure may now stand in a place the game keeps free of them (an offline or
unconstructable area), as the save's received structures already may.

**Live probe still needed:** with the option, serve a rain shelter (and a 30 m bridge) near the porter: the log line
`RECEIVED answer requests changed: ... range, placement and area checks`, the code bytes at `0x2c601d0`/`0x2c601e4`
reading `ce`/`b9`, the shelter's record in state 1 or 2 within a second with `+0xaf` 0x24 (flags from `+0xa8` like
`2? c0 10 04 2c .. .. 24`), its element Activated, and both still there after several minutes. If the shelter is still
removed: watch `+0xaf` (0x24 to 0x20 is the floor recheck) and the record's height against the ground there, which
would make it the floor check.

### How an area's per-kind counts (`ct`) are made

**Evidence:** Static (2026-11-17).

The count the game asks for, per kind and area, is `0x3497c50(manager 0x7c1abf0, area, kind, flag)` (the find
builder and the answer check both use it; the check loops over the 23 `EDSNetSyncObjectType` values). It is:

- a limit from the game's data: `0x34ab290` on the limit object of `0x34aafe0(global 0x7c1cb10, …)` for the kind, at
  a level from `0x3498100` (an index into an int array of a resource the manager at `0x7c1cb10` holds, chosen by a
  value from `0x2f2be50` on the global `0x7bfd960`) and with the area's delivery-point level (`0x7bfdff0`,
  `0x2f48830`). The reflected types fit: `DSNetSyncConfig` has `LimitGroups` (`DSNetSyncLimitGroup`: `Ids` of areas,
  `Limits` of `DSNetSyncLimit` with an `Available` fact and `SyncCounts`, whose `Levels` is an int per level),
  `DSQpidAreaContainerResource` a `DefaultSyncLimit` (`DSNetSyncObjectCountResource.Counts`, a u16 per kind);
- minus the objects of that kind the area already lists in its **first** list (others' objects; with the flag, those
  still in state 0 are not counted); the player's own (second list) do not count;
- and, for an area in a limit group, the smallest of that and the group's limit minus what the group's other areas
  list.

Vehicles (`VehicleBike`, `VehicleTruck`) and `SpeedCar` take a separate path (`0x34b55d0`, global `0x7c1ddc0`).

Derived: the counts are a fixed table per kind and level in the game's data (not in the executable), gated by facts,
less what the save already holds from other players in that area. That explains a second copy of the same save
asking for no ladders in area 226, and the same counts in both runs of one save. Unknown: which value picks the
level (the area's connection level or the player's), and the table itself (a live read of `0x3497c50`'s inputs, or of
the resources, would give it).

### Offering the player's existing strand

**Evidence:** Static (2026-11-17).

Read from the pinned executable only, nothing called. Question: can the structures already in a save (owner 1, see
"The player's own strand") be put on our server, so other players get them? Confidence as before: **high** for loads,
stores and branches read instruction by instruction, **medium** where a meaning is put on them. The game-free helper
is `mod/offer_strand.h`; the mod's option `offer_strand` uses it (`mod/README.md`, "Offering your existing strand").

**Who uploads.** The uploader `O` (`[base+0x7c18670]`, the global the pointer at `0x4df9df0` points at; vtable
`0x3edecc8`; a 0x3b8-byte object made by `0x34892f0`, constructor `0x3481420`, stored at `0x2e0d26e`) keeps per object
kind a handler, in a map at `O+0x38`
keyed by a type descriptor (`O` slot `0x18` registers, slot `0x20` looks up). The construction handler (0x420 bytes,
made at `0x2e04630`, vtable `0x3e09460`, key `0x4c363b0`) holds three requests (`+0x8` create, `+0x90` re-create,
`+0x118` delete) and three more for materials and tags. Its slots, all `(handler, object, ...)` (high):

| Slot | Function | What |
|---|---|---|
| `+0x00`, `+0x08`, `+0x18` | `0x2c5d240`, `0x2c5c590`, `0x2c5c970` | position `obj+0x40`, online id `obj+0xb8`, creator `obj+0xb4` |
| `+0x20` | `0x2c634c0` | `obj+0xaa` bit 1: registered as online (request `+0x628`) |
| `+0x38` | `0x2cac820` | send `createObject` |
| `+0x40` | `0x2cada10` | send `createObject` with `id` (the game's "re_create_object", body `OTGCReCreateObjectPost` = the create body plus `id`) |
| `+0x48` | `0x2cce670` | create answer: `obj+0xb8` = the answer's `id` (and creator 1 for a road rebuilder) |
| `+0x50` | `0x2cce700` | re-create answer: done or not; the id is **not** taken from the answer |
| `+0xc0` | `0x2cacbf0` | send `deleteObject` with `obj+0xb8` |
| `+0xd0` | `0x2caeb50` | fill the query and the body (below) |

Request getters (`otgc://gateway/e/NAME`): `createObject` `0x32aa4e0`, `createObject` with id `0x32b0210`,
`deleteObject` `0x32aac60`, `updateObject` `0x32b4b80`, `setConstructionMaterials` `0x32ab120`, `setRecycleMaterials`
`0x32b4920`, `updateObjectsTag` `0x32b4cb0`.

**The queue.** `O` slot `0x28` = `0x3485040(O, obj)` queues an upload: it does nothing when the handler's online id
is not empty or the object is already queued (list `O+0x58/+0x60`, lock `O+0xa0`). `O` slot `0x68` = `0x3484f80(O,
obj)` queues a re-create, only when the id is **not** empty (list `O+0x78/+0x80`). `O`'s update `0x3488030` runs the
queues only while the login task's step is 7, signed in (`0x346f680` on `[0x4df8d78]`); `0x3488730` then, unless
`[[0x7be6318]+0x20] > 0` or `O+0x331..+0x333` is set, takes the first object of the create queue and calls the
handler's slot `0x38` with `(handler, obj, &cell, m = O+0x90, &position, q = 0x3497b40(O, position, obj+0x38), p, aq)`
(`p` and `aq` from `0x3497aa0`, a region list of `0x7c1cb10`: `p` 1 inside a region, `aq` its alternative area);
the same for the re-create queue with slot `0x40`. One request at a time (`O+0x318` state 1 or 2 until the answer;
`O+0x68`/`+0x88` hold the bare object pointer meanwhile). `0x2cac820` and `0x2cada10` refuse an object with
`obj+0xab` bit 7 (request `+0x62e`; set by the request builder `0x2c38200` from a flag of its caller, meaning not
read): it is dropped from the queue. On the create answer (`0x3489120`): `obj+0xb8` = the new id, an element is added
for it (`0x3498de0`, type from the id's first letter, creator `obj+0xb4`: 1 for a save's own record, so the second
list), then `0x34858f0` sets it Activated. Nothing else in the record changes; the save writes `obj+0xb8` with the
record at the next save (loader `0x2c9a6a3`).

**The game already retries (high for the branches).** The base update of every construction object `0x2cb8790(obj,
dt)` ends, on every path, with: owner `+0xb2` 1, category (`0x2ccf0f0`) not 10, 11 or 15 (ladder, rope, types 37-39),
distance to the porter `obj+0x460` below 15 m (`0x3bcbf54`), online id empty: count `obj+0x518` down by `dt`; at 0
call `0x2c9ed40(obj)` = `O` slot `0x28` and `obj+0x518` = 120 s. The timer starts at 0 (`0x2c22797`). The queue
processor queues the same call at once when it makes an own record from a request with `+0x645` set (`0x2c86400`;
`CreateConstruction` always sets it), and sets `obj+0xa8` bit 1 (request `+0x620`, "the upload flag") on every own
record it makes (`0x2c86521`); what that bit does besides the area-capacity tests (`0x2c562f9`, `0x2c58d68`) is not
read, and only ladders were tried live without it. Ladders and ropes (update `0x2d5ec30`) have the same retry behind
`obj+0x5f6`, which their own code sets when the placement ends (`0x2d5edc6`, `0x2d5f18d`; whether a loaded ladder has
it is unknown). Derived: a signed-in game uploads every own structure of its save that has no online id when the
porter passes within 15 m of it, one every 120 s at most per structure.

**Correction (2026-11-17, static, read again).** `O` is not the object at `[base+0x7c1abf0]`, as this section first
said: that global is stored at `0x2e0d25b` from `0x349c970`, which makes a 0x248-byte object: the
online objects' manager with the per-area lists ("The player's own strand"). The uploader is stored through
`[0x4df9df0]` (= `0x7c18670`) at `0x2e0d26e` from `0x34892f0` (0x3b8 bytes, vtable `0x3edecc8`), and that is the object
`0x2c9ed40` calls. Its vtable: `+0x00` `0x3481cb0`, `+0x08` `0x3488030` (update), `+0x28` `0x3485040` (queue an
upload), `+0x48` `0x3485110`, `+0x68` `0x3484f80` (queue a re-create). Both queue functions find the handler from the
object's own type (its vtable `+0`) and the handler's online id (handler slot `+0x08`), lock `O+0xa0`, and append the
object unless it is in the list or in flight: create list count (i32) `O+0x58`, pointers `+0x60`, in flight `+0x68`;
re-create `+0x78`, `+0x80`, `+0x88`. The processor `0x3488730` sets the in-flight pointer when it sends
(`0x3488910`, `0x3488a74`); after an answer it is cleared (`0x34892b2` for the create, `0x3488216` for the re-create
unless the handler's slot `+0x50` returns -1). Ladders' own retry (`0x2d5ede1`) calls `0x2c9ed40` too. The code of
`0x2c9ed40` (44 bytes) and the first 40 bytes of `0x3484f80` are each unique in the image.

**Live (2026-11-17, one real game, Episode 3 save, signed in to `coop-world` on loopback).** The save had 30 own
records (owner 1, creator 1), about half with an online id of the original service and the rest none. With the porter
teleported within 15 m of an own 30 m bridge record with no online id, the game sent `createObject` by itself within
40 s, with `{"x":9,"y":7,"m":22123,"t":"b","px":106404184,"py":32080970,"pz":14673077,"rx":0,"ry":0,"rz":-11963270,
"exp":5,"q":226,"st":"30","p":0,"bi":{"a":-111525},"lp":0,"tags":["ps4"],"mt":[{"c":"","t":0,"mat":[0,0,1000,0,0,0],
"rmat":[0,0,0,0,0,0]}]}`; the server stored it and the record's `obj+0xb8` then held the server's id. So the retry
works as read: `0x2c9ed40` queues an upload for an own record with an empty id, and the game sends the body above
(`tags` "ps4" from `obj+0xb1`; `mt` with the builder's own entry only on this record). Probe (1) below is done; the
mod calling it (probe 2) is not.

**What the body holds (`0x2caeb50`, high).** Query (`OTGCCreateObjectQuery`): `x`, `y` the cell, `m` = `O+0x90` (the
map id, `0x262a8c0([0x7be6318])`, a u16; 22123 is the one seen, the same number the area query sends as `aid`), `t`,
`uc` = `obj+0xa8` bit 7; the body copies `t`, `x`, `y`, `m` (the query goes into the URL only when the online
manager's `+0x5a` is 0; it starts as 1). Body (`OTGCCreateObjectPost`):

- `px`, `py`, `pz`: `(int)((float)pos[i] * 100000.0f)`, `pos` = `obj+0x40` (3 f64); `exp` 5.
- `rx`, `ry`, `rz`: Euler angles of the 3x3 rows at `obj+0x58` (right, forward, up) by `0x19c1270`: `ry =
  asin(clamp(-m02))`; if `cos(ry)` > 1.9e-6, `rx = atan2(m12, m22)` and `rz = atan2(m01, m00)`, else `rx` 0 and `rz =
  atan2(-m10, m11)`; each `(int)((57.29578f * a) * 100000.0f)`. A yaw-only structure has only `rz` (the live shelter).
- `q` = the area (`0x3497b40`: `0x2f493d0` on `[0x7bfdff0]` with the world index `obj+0x38`, then the first sub-area
  that holds the point), `p` 0 or 1, `ei` `{"aq":…}` only with an alternative area, `lp` (below).
- Per type (the switch on `obj+0x34`, table `0x2cafe64`): 3 `s`; 6, 7 `p`; 9 `w`; 12 `a`; 15 `c`; 18 `n`; 22 `z`;
  36 `h`; 25 `l` with `st` = the level `obj+0x84` in decimal ("0"); 28 `r` with `st` the same and `ri` `{p, h, l}`
  (pitch and heading of a vector, degrees x 10^5, and length x 10^5, from a request the object fills through its
  virtual `+0x48`; not readable without a call); 31 `b` with `st` "30" and 34 `b` with `st` empty, both `bi` `{"a":
  (int)(100000 * (57.29578f * obj+0x528))}`; 41 `g` with `bi.a` from `obj+0x590`; 44 `j` from `obj+0x580`. Every
  other type sends `t` "unknown".
- `ci` `{"cp": obj+0x1fc}` for a customised structure (`0x2c633d0`, `obj+0xae` bit 6), `col` for some classes.
- `tags`: "coop" when `obj+0xac` bit 0 (and not a Net structure at its top level), "ps4" when `obj+0xb1` bit 0
  (request `+0x643`).
- `mt`: when any of the porter's own six material counts (`obj+0x210`, record `+0x1f8`) or six repair counts
  (`obj+0x260`) is not 0, one entry `{c, t 0, mat, rmat}` with `c` empty when the creator is 1 and otherwise the own
  id string (user manager `+0x20`); then one entry per contributor of `obj+0x228` (0x38 bytes: user id, materials at
  `+0x10`, time at `+0x28`; `c` the contributor's id string from the user manager `0x34ad380`). `rmt` the same from
  `0x2c5d7b0` and `obj+0x298`.
- `lp` (`+0xa8`): when `obj+0x3c` is not 0, entry `+0x10` of the 0x70-byte record keyed by `obj+0x3c` in the table of
  `[0x7bf83b0]` (`0x2e0beb0`), else 0. Medium: this is where the game keeps a structure's likes (the open question
  of "The player's own strand").

**The grid cell (high for the arithmetic).** `0x3482e50(&out, &position)`: the component of type `0x4a76b00` on
`[0x7ae90d8]` (cached at its `+0x30`), `g = [component+0x20]`, `W = g+0x58`, `H = g+0x5c`, tile size `T =
component+0x144` (ints); `tx = floor(x / T)`, `ty = floor(y / T)`; `cx = clamp(tx + W/2, 0, W-1) / 2`, `cy = clamp(ty +
H/2, 0, H-1) / 2` (integer division). `O+0x94`/`+0x98` hold the cell counts `(W+1)/2`, `(H+1)/2`. W, H and T are game
data: unknown statically.

**An own record that already has an online id (high for the branches).** The game never re-uploads it by itself: the
retry needs an empty id; at load the record is registered by id (`O` slot `0x48` = `0x3485110`, for objects with
`obj+0xaa` bit 1) with no request. There is a re-upload: `O` slot `0x68` queues it, and the handler sends the same
body plus `"id"` (the old id) to `createObject`; the answer's id is ignored, so the game keeps the old one. The game
itself queues it only from the handler's update (`0x2cbb170`): when `setConstructionMaterials` for an object of
creator 1 (sent by `0x2cb5bc0` after a material delivery, `0x2cf9c27`, `0x2d32dcb`) is answered with status 404
(`handler+0x294` == 0x194), `0x2cbb46a` calls `O` slot `0x68`. `updateObject` (queue `O+0x378`) carries only `id`,
`si`, `pi`, `vi`, `ci`, `ei` (cairn rest count, parking, vehicle, customize, extra): no position, no re-upload.

**What a receiver gets that differs from a fresh build.** No level (only ladders and ropes send `st`, always "0"),
no durability, no build time (the server's), the like count of the original service in `lp` (medium), the "ps4" and
"coop" tags, and in `mt` the materials delivered over the save's life, with contributor ids of the original service's
accounts as strings. Whether a receiver's level follows `mt` is unknown (a received bridge with full `mt` stayed
level 1 on 2026-11-12).

**Recipe for the mod** (game thread, signed in, the owner's option on; built as `offer_strand`, steps 1 to 3, with
step 3 through the server keeping the id; not run live):

1. Read the own records (`own_strand::readStructures`, owner 1, state 1 or 2) and skip `obj+0xab` bit 7 and the types
   without a letter (`offer_strand::plan`).
2. Empty online id: call `0x2c9ed40(obj)` (or `O` slot `0x28`). The game sends its own body; one at a time; each
   answered upload sets `obj+0xb8`. Ladders and ropes too (the call bypasses their `+0x5f6`).
3. An id of the original service: call `O` slot `0x68(O, obj)`; the game sends its body with `"id"`. `world/` has to
   keep that id (today it makes a new one, so the game and the server would disagree, and a later
   `setConstructionMaterials` 404 would re-create it again). Or, without a server change: write an empty string to
   `obj+0xb8` first and use step 2 (the old element stays in `O`'s second list until the next load).
4. Fallback when calling is not wanted: `offer_strand::body` builds the same body from memory (not ropes), with the
   cell, `m`, `q`, `p` and `aq` from the game's own functions above.
5. Server: strip or keep `lp`, `tags` and the contributor strings of `mt` (the server's choice; they come from the
   original service).

**Live probes still needed.** (1) Done (above). (2) Call `0x2c9ed40` for a far own record (the mod's `offer_strand`):
expected the same, without walking. (3) Read W, H, T (the
component `c` of type `0x4a76b00` on `[base+0x7ae90d8]`: `[c+0x20]+0x58`, `+0x5c`, `c+0x144`) and compare the computed
cell with the uploaded `x`/`y` (9, 7 at Lake Knot). (4) Compare `offer_strand::body` with the game's body for a
ladder, a shelter and a 30 m bridge (angles may differ by a unit from the game's own atan2). (5) Call `O` slot `0x68`
for a record with an old id: expected a `createObject` with `"id"`. (6) Read `[0x7bf83b0]`'s like table for an own
record with likes, and whether a loaded ladder has `obj+0x5f6`.

### Roads, signs and lost cargo through the server

**Evidence:** Static (2026-11-17).

Read from the pinned executable only (build 13300582), nothing called and no game run. Confidence: **high** for the
message shapes (the reflection data and its JSON key blocks) and for loads, stores and branches read instruction by
instruction; **medium** where a meaning is put on them; **low** where only names say it. All addresses are RVAs. Live
fact this starts from: every signed-in run logged `getHighwayResources` as unhandled.

**The calls (high).** The request descriptors follow their `otgc://gateway/e/NAME` string objects and type tables; each
getter returns its descriptor, and the senders below are the only callers outside the request registry
(`0x2dd0000..0x2df0000`).

| Call | Getter | Sender | Body | Answer |
|---|---:|---:|---|---|
| `getHighwayResources` | `0x32af500` | `0x3474180` | `{"cds":[{"cid":int32,"lgd":int64}],"rids":[int]}` | `{"pr":[{"id":str,"cid":int32,"rid":int32,"n":int64,"un":int64}],"cs":[{"cid":int32,"cs":[{"u":str,"l":int64}]}],"ul":int64}` |
| `devoteHighwayResources` | `0x32af630` | `0x3476bd0` | `{"ph":[{"ci":int32,"ri":int32,"n":int32}]}` | `{"e":int}` |
| `sendHighwayLikes` | `0x32af760` | `0x3476e00` | `{"hls":[{"u":str,"l":int64}]}` | (none read) |
| `deleteHighwayResources` | `0x32af3d0` | none | `{"ci":int32,"ris":[int]}` | |
| `addMissions` | `0x32aa120` | `0x347e400` | `{"ms":[OTGCAddMissionOrderBody]}` | |
| `findMissions` | `0x32ae300` | `0x347f010` | `{"areaId","qids","limit","targetIds","targetRate","lpb","mlpp","plpp"}` | `{"missions":[OTGCMission]}` |
| `getOrderedMissions` | `0x32aea50` | `0x347f700` | | `{"missions":[OTGCMission]}` |
| `setMissionProgress` | `0x32b46c0` | `0x347f8e0` | `{"cr","id","pr","bgs","did","ddi","csi","qid"}` | |
| `deleteMissions` | `0x32aab30` | `0x347ec10` | `{"missions":[{"cr","id"}]}` | |
| `getMissionsInProgress`, `addMissionOrder`, `refreshRoad` | `0x32ae920`, `0x32a9ff0`, `0x32b4300` | none | | |
| `getRoadData`, `deleteRoads` | `0x32af170`, `0x32aad90` | `0x34a3852`, `0x34a3ca3` | `getRoadData` `{"id"}`; `deleteRoads` not read | `getRoadData` `{"data"}` |

The answer of `getHighwayResources` (`OTGCHighwayGetResourcesResponse`, descriptor `0x4d96220`) has no key block under
its own name: its keys `pr`, `cs`, `ul` are in the block named `OTGCHighwayGetResources` (`0x4d91ae0`, keys at
`0x4d966a0`), which the lab's class dump does not find by name. `OTGCRoadResponse` (also missed by the dump, keys at
`0x4d9fac0`): `id`, `sid`, `eid`, `aid`, `ver`, `uid`, `url`, `cr`, `lp`, `sq`, `eq`. `OTGCMission` and its parts:
`id`, `mid`, `qid`, `mt`, `omt`, `aid`, `sid`, `dsi`, `eid`, `dei`, `rt`, `et`, `cr`, `wkr`, `pr`, `did`, `ddi`, `b`
(`OTGCMissionBaggage`: `nm` name hash, `ui` user index, `x`, `y`, `z`, `a` amount, `am` ammo, `ret` returned), `an`,
`si`, `dmi`, `csi`, `rels`.

#### Roads: the highway ledger (pavers)

**The manager (high).** `H = [[0x7c173b0]]` (`0x7c173b0` holds an 8-byte holder made by `0x3471c00` at `0x2e0d283`,
whose first qword is `H`; three request objects at `H+0x18` (devote), `H+0xa0` (get, vtable `0x3ede798`, answer type `0x3472a90`: the answer class for a status
200..299, else the common error), `H+0x128` (likes)). Its update `0x3475020` runs while the login task is signed in
(`0x346f680`): on sign-in it sets the get timer `H+0x240` and the devote timer `H+0x244` to 5000 ms; the get is sent when
its timer runs out, then every 300 s (`0x493e0`, or `[0x34ba180()+0xc4]` s when that is set), the devote on the same
timer but only while something is queued, the likes when `H+0x248` is due.

**What the game asks (high).** `0x3474a30` fills `H+0x268`: the pavers come from the construction manager's category 14
(`0x2c57e50(manager, 0xe, list)`), those of the current map (`obj+0x38`), passing `0x2cf6ed0(obj)`, with an area
(`obj+0x370` not -1) whose state is at least 2 (`0x2f46840(areas, obj+0x370, 2)`; medium: the area is connected). Each
entry is `{cid: obj+0x30, lgd: obj+0x458}`. Normally ten at a time from a rotating cursor (`H+0x250`; while `H+0x25d`
is set, as after sign-in, a round ends at the end of the list instead of going on from its start); when `H+0x254` names
an area, every paver of that area. `rids` is always `[0,2,3]`
(chiral crystals, metals, ceramics: the resources roads take, as in "Roads: auto-pavers"). `0x3474140(H, apply, area)`
asks for one area at once (`H+0x240` = 0, `H+0x254` = area, `H+0x25e` = apply); its one caller `0x2f4b87c` runs when an
area's state goes from below 2 to 2 or more (medium: when an area is connected, its pavers are asked for at once).

**What the game does with the answer (high for the arithmetic).** `0x3475a70`, when the get request is done
(`H+0xd0`) without error (`H+0xe8` 0), with the answer at `H+0x120`:

1. `ul` goes to `H+0x238` (the player's own highway likes, shown with his own contributor entry).
2. For each `pr` entry: the paver by `cid` (`0x2c57350`); the key text `"%d_%d"` (format at `0x3ede7c0`) of the
   paver's construction id and `rid`, hashed; in the map `H+0x310` (entry: `+0x18` time, `+0x20` taken, `+0x28` last
   `n`) the last `n` seen is replaced by this `n`, and `prev = min(last n, n)` (0 when the key is new). Into a per-paver
   sum of six i32: `+= n - prev` (at most 0xffffffff). So `n` is a running total: the game takes what grew since the
   last answer, and a smaller `n` only lowers the baseline (nothing is taken back). `un` is summed per paver into a
   separate map; what that sum is used for was not followed (medium: the player's own share). `id` is not read.
3. For each `cs` entry: the road system's record for `cid` (`0x2e79860` on `[0x7bfa148]`) and the contributor list
   in `H+0x2e8` keyed by `cid`, with `u` and `l`.
4. Each paver's sum goes to `0x34724c0(H, paver, int mats[6])`: nothing when the paver named by its `H+0x300` entry
   (`+0xc`, a paver that must be finished first) is below level 2. Else per resource with a need: `cap = need *
   factor` (the float at the `H+0x300` entry `+0x14`, from game data, unknown), `have` from the paver's virtual
   `+0x120`; nothing when `have >= cap`, else at most `cap - have` (also bounded by the key's last `n`); the taken
   amount is added to `+0x20` of the key's entry. Then `0x2cf5390(paver, now, mats, contributor)`: `paver+0x524..+0x538`
   (online materials not yet counted) `+= mats`, `paver+0x458` = now (the `lgd` of the next ask), `paver+0x5c0` the
   first contributor not on the block list `0x7c1c4d0`, `paver+0x5d8` the contributors' ids. With `H+0x25e`,
   `0x2d01460(paver)` counts them at once (the routine the mod's `share_roads` calls, `0x2c321a0`, is behind it).

Derived (high): the server answers per paver and resource a total `n` of what the **other** players put in that only
grows; the asker's own deliveries must not be in it, because his game already holds them as his own (`+0x210`). An
asker's game takes from the others at most `factor` of each requirement (medium: the factor is below 1, so other
players alone cannot finish a road; unknown until read). `lgd` needs no answer.

**What the game sends (high).** The paver deliveries (`0x2cf98e0`, `0x2d32aa0`) call `0x3473f10(H, cid, cargo list)`:
for each cargo item the material id (item `+0x48` of `0x343ba30(record+0x28)`, u16) and its amount, and
`0x3473fa0(H, cid, 0, crystals)` for chiral crystals. `0x3473fb0` adds the amount to the queue entry of the same paver
and resource (`H+0x2a8` count, `+0x2b0`, 0x18-byte entries: `+8` cid, `+0xc` resource, `+0x10` amount) or appends one,
and sets `H+0x244` = 0 (sent on the next tick). `0x34753b0` then updates the local contributor list `H+0x2e8`
(medium: with the player's own entry); the queue is sent as `ph` and cleared. So `devoteHighwayResources` carries
deltas, per paver and resource. What the game does with a non-zero `e` was not read.

**Likes.** `sendHighwayLikes` sends `{u, l}` pairs (medium: likes for the contributors of roads the player uses;
config names `HighwaysTotalLike`, `HighwaysSendLikeProcessInterval`, `HighwayMaxLike`). The game shows a contributor's
`l` and its own `ul`.

**The road paths `o` (medium).** Separate from the ledger. The road manager (around `0x349f000..0x34a4000`) sends its
own `findQpidObjects` with only `ro` (`0x34a0420`: `qe` end locations from `0x349fa30`, `rlid` the location, `ver` 4,
`ct` the count from `0x3497d10` for sync kind 15, Road, at most 10); the object manager's bodies have only `o`
(`0x348635e`..`0x3486bd9` refer to `OTGCFindQpidWorldObjects`, never to the road part). The answer's `ro` holds
`OTGCRoadResponse` with `url` and `uid`; the data is fetched by `getRoadData {id} -> {data}` or the `url`
(`otgc://road_download`), and uploaded through another base, `otgc://gateway_reserve_upload/(e/)reserveRoadUpload` and
`.../createRoad` (`OTGCReserveRoadUploadPost`, `OTGCCreateRoadBody`: `sid`, `eid`, `aid`, `ver`, `len`, `hdif`, `sq`,
`eq`, `vq`, `data`). Medium: these are the paths porters walked between two locations, and the save's `o` elements with
23-character ids are their ids. How the reserve-upload base maps to an address was not read.

#### Signs (`t`, Signboard)

**Upload (high).** The signboard handler (vtable `0x3e091c8`, create `0x34698e0`) sends an ordinary `createObject`:
`t` from `OTGCCommonObjectType` value 10 (`t`), the cell `x`, `y`, `m`, position and angles times 10^5 with `exp` 5,
`q`, `p`, and:

- `st`: the sign's kind as the name of `EDSSignboardType` (`0x4c478e8`, 112 names `Type1001`..`TypeCheckpointYellow`)
  of the byte at sign `+0x80`;
- `c`: one `OTGCComment` (`p` phrases: a u16 from `[[sign+0x60]+8]+0x40`, then the u16 at `+0x2a` of each item of
  `[sign+0x60]+0x10/+0x18`; `r` the string at `[sign+0x60]+0x20`; `pi` -1; `d` false; `wr` "");
- `ei` `{"aq"}` with an alternative area, `lp` from `0x34666f0(sign)`.

**Serve.** An `OTGCObjectResponse` has the comments as `cm` (an array) and the creator as `c`; `world/` already answers
an upload's `c` as `cm` and keeps `st`. The game asks for signs per area like any kind (live: `t` 33 in area 226), and
the letter map gives `t` sync type 12. The request builder for constructions makes nothing for `t` (previous sections),
so another consumer makes the sign; which, and whether a served sign is placed, is **unknown** (live check 3 below).

#### Signs at once

**Evidence:** Static (2026-11-20).

Read from the pinned executable only, nothing called and no game run; confidence as above (**high** for loads, stores,
branches and call arguments read instruction by instruction, **medium** for meanings). Used by `groupsigns.h`.

**Which consumer makes a served sign (high).** The sign service `DSNetSignboard` (0xf8 bytes, vtable `0x3e091d0`, made at
`0x2e0d2ce` and registered with the online object manager `[[0x4df9df0]]` under the type descriptor `0x4df75e0`; its slot 7
`0x34698e0` is the upload of the section above) has slot 15, `0x3468f00(service, Array<OTGCObjectResponse*>*)`: for each
answer object whose `t` parses (enum `0x4d82c30`) to 10, with exactly three `m`, `l` and `r` numbers and comments whose
phrases are all in the game's tables, it fills a sign record and asks the sign manager for the sign. So a served sign is
placed by the game itself (whether it is drawn: live check 4 above). `this` is not used (only passed on as an unused
first argument).

**The sign record and a sign (high).** Both are `DSNetSignboard` objects (0x88 bytes; the record's vtable `0x3edcf50`,
slot 0 `0x34668f0` returns the descriptor): `+8` a world transform (position 3 f64, rotation 3x3 f32 at `+0x20`), `+0x48`
the builder's user id (u32; `0x34b0100` from the creator string, `0x34ac430` assign, `0x34abff0` release), `+0x4c` the
area (`m[2]`, the upload's `m`), `+0x50` the online id (engine string), `+0x58` the comments (count, capacity, pointer;
0x38 bytes each), `+0x68` a serial, `+0x74` 0 the player's own / 1 another player's / 2 (not followed), `+0x80` the kind
(`EDSSignboardType` value: `Type1001`..`TypeCheckpointYellow` are 0..112, 106 unused; descriptor `0x4c478e8`, 112 entries
of 0x28 bytes at `0x3de18c0`), `+0x82` a word (0xffff in the record; the world word of `0x262a860` in a sign), `+0x84`
flags (0x40 in the record; 0x8 from answer `+0x110`), `+0x85` flags (0x2 from answer `+0x112`: may replace a nearby Net
sign; also set by `0x34685a0` for signs of blocked users). The consumer fills the place from `l / 10^exp` (an exp of
zero or less counts as 2) and the rotation from `r` (degrees x 10^5), the kind from `st` by `0x19f24b0(0x4c478e8,
&string, &byte)` (a name it does not know: refused), `+0x74` from `0x34adf30` (user id 1 is the player).

**The sign manager (high).** `M = [0x7c12f10]`: `+0x18/+0x20` a pool of free sign objects, `+0x28` count and `+0x30` the
signs in the world, `+0x38` the player's own (at most 100: the oldest goes), `+0x3c` other players' (at most 150: the
oldest goes), `+0x44` the serial, `+0x48`/`+0x58` the phrase tables (`0x3466590(M, &ref, id)` base phrases,
`0x3466790` option phrases; a null ref: unknown id; `0x19f5e50` releases a ref), `+0x68` an SRW lock, `+0x80` 350 entity
slots of 0x30 bytes keyed by the serial.

- Create `0x34651e0(M, record, Array* made)`: another player's sign is refused within 10 m of a sign of the same kind,
  5 m of another kind, 15 m when both kinds are in one set (a 128-bit mask made by `0x3464ae0`), unless the record has
  `+0x85` 0x2 and the near sign is a Net sign without it (then that one goes); past 150 Net signs the first Net sign goes;
  then `0x3465bb0(M, &transform, kind, 0, &id)` must agree (the area restrictions, `DSNetSignboardRestrictionResource`
  onsen locators, are its likely subject: medium). Under the lock it copies the record into a pool object, gives it the
  next serial, the time (`0x1920bf0`) and the world word, appends it, counts it, and spawns it (`0x3466b00`, `0x3465fe0`,
  `0x3468700`, `0x34687a0`). Returns the sign or 0. A sign of the player's own (user 1) instead removes Net signs near it.
- Comments: `0x34650e0(sign+0x58)` adds an empty entry and returns its index; `0x3468c50(_, sign, index, whole,
  Ref<OTGCComment>*)` fills it: with `whole`, the base phrase (`p[0]`) and the options (`p[1..]`, int32 elements read
  as u16) as phrase refs, the writer's user (`wr` "" is the sign's builder), the parent (`pi`), the reference (`r`);
  always the deleted flag (`d`) and the likes: `0x2e157a0([0x7bf83b0], entry+0x30, lp)` sets the shown count of a like
  target (a registry of 0x70-byte entries; the difference to the last count is added). So a sign's likes are its
  comments' `lp`; answer `+0x6c` (the object's `lp`) is not read for signs.
- The consumer then calls the online object manager's slot 9 (`0x3485110`) with the made signs; for a sign the service's
  slot 4 is `0x1920dc0` (false), so that call only matches ids the manager is waiting for (its own uploads) and adds no
  element for a served sign: the element came with the answer (`0x34844f0`).
- Remove `0x34675b0(M, index)`: under the lock, counts down, frees the entity slot, takes it out of the list, tells the
  online object manager (slot 6, `0x3487d70`, the element's removal) unless `+0x74` is 2 or `+0x84` has 0x4, and gives
  the object back to the pool. The record's destructor is `0x3464da0`.

What the mod does with this (`groupsigns.h`): the consumer's steps for one sign without an answer object (phrases checked
first, the record filled as above, create, each comment through `0x3468c50`, the record destroyed), removal by index
after checking the list again, and `0x3468c50` with `whole` false for new likes. Not done, as the game does for a served
sign: the construction overlap check (`0x2c656d0` on the construction manager) and the online element. Unknown until a
live run: whether a sign made this way draws, shows its text and likes, stays after a load, and can be liked (whether
the game's like needs the element).

#### Lost cargo (missions)

**Shapes (high), meaning (medium to low).** `addMissions` sends `OTGCAddMissionOrderBody` items with `mt` the name of
`EDSMissionType` (`0x4dca278`: Delivery, Collect, LostObject, Supply, Special, Free) and `omt` the name of
`EDSOnlineMissionType` (`0x4df9650`: Unknown_Online_Type, Online_Supply, Private, Dynamic, Static,
Shared_Last_Stranding), both converted at `0x347e712`/`0x347e73c`. `setMissionProgress` sends `pr` as the name of
`EDSMissionState` (`0x4dca7b0`: Invalid, Available, Ready, Progress, Failed, Success, Cancel, NotAvailable, Returned,
Used, Missing, Consign, CompleteAutomation; `0x347fbca`). The five senders are run by one dispatcher (`0x3480140`).
`EDSMissionCategoryDetail` names `OnlineLostMission` and `DynamicOfflineLostMission`, and the mission system keeps
dynamic orders (lost cargo) at `S+0x110` and online ones at `S+0x118` ("Orders: the mission system"). Medium: another
player's lost cargo is an online mission (`omt` Dynamic or Static by the kind of order it was lost from, `mt`
LostObject), found with `findMissions` per area (`areaId`, `qids`), taken and delivered with `setMissionProgress`
(`wkr` the porter, `pr` Progress then Success, `did` the location, `b[].ret`), and its owner learns it with
`getOrderedMissions`. Which of these the game sends in which order was not read.

#### Lost cargo: the mission calls read further

**Evidence:** Static (2026-11-20).

Read from the pinned executable only (build 13300582, a copy whose SHA-256 matches the pinned one), nothing called and
no game run. Confidence as above: **high** for loads, stores, branches and tables read instruction by instruction,
**medium** where a meaning is put on them.

- **The manager (high for the code, medium for the name).** The mission system's create step (`0x33ab3d9`) makes an
  8-byte holder with `0x3479610` and keeps it at `S+0x58` (`S = *(image+0x7c0aff8)`): `M = [[S+0x58]]`, 0x4a0 bytes,
  constructor `0x3479690`. Its request objects, each with an answer-type function at vtable `+0x18` (the class for a
  status 200..299, else the common error `0x4d87a70`/`0x4d879b0`): `M+0x180` vtable `0x3ede930` answers
  `OTGCMissions` (`{"ms":[...]}`, `0x347b9d0`), `M+0x210` and `M+0x2a0` vtable `0x3ede958` answer `OTGCMissionArray`
  (`{"missions":[...]}`, `0x347ba20`), `M+0x330` vtable `0x3ede980` answers one `OTGCMission` (`0x347ba70`), `M+0x3c0`
  vtable `0x3e09348`. The dispatcher `0x3480120(M, all)` runs `findMissions` (`0x347f010`, slot `M+0x298`, request
  `+0x2a0`), `getOrderedMissions` (`0x347f700`, `M+0x208`/`+0x210`), `addMissions` (`0x347e400`, `M+0x178`/`+0x180`),
  `setMissionProgress` (`0x347f8e0`, `M+0x328`/`+0x330`) and `deleteMissions` (`0x347ec10`, `M+0x3b8`/`+0x3c0`); with
  `all` 0 and certain game-state bits (`0x18420041441932` of `[0x7bf6e88]+8`) the first two are skipped. So:
  `addMissions` is answered `{"ms":[...]}`, `findMissions` and `getOrderedMissions` `{"missions":[...]}`, and
  `setMissionProgress` one mission.
- **Enum values (high).** `EDSMissionType` Delivery 0, Collect 1, LostObject 2, Supply 3, Special 4, Free 5;
  `EDSOnlineMissionType` Unknown_Online_Type 0, Online_Supply 1, Private 2, Dynamic 3, Static 4, Shared_Last_Stranding 5;
  `EDSMissionState` bits: Invalid 0, Available 1, Ready 2, Progress 4, Failed 8, Success 16, Cancel 32, NotAvailable
  64, Returned 128, Used 256, Missing 512, Consign 1024, CompleteAutomation 2048.
- **The game's mission entry (high).** What `addMissions` sends (`0x347e670..`) and what an answer fills (`0x347af50`)
  are one record: `+0x00` `mid`, `+0x08` `mt` (u16), `+0x0a` `omt` (u8; sent and read only while the online manager's
  `+0x5a` is set), `+0x0c` `pr` (u16; an answer without `pr` reads as 2), `+0x0e` the area (from `aid`), `+0x10` `qid`,
  `+0x14` flags (bit 1 sent), `+0x18` `sid`, `+0x1c` `eid`, `+0x20` `did`, `+0x28` `et` and `+0x30` `rt` (divided by
  1000 while `+0x5a` is set: milliseconds on the wire), `+0x38` the id, `+0x40` `cr` as a user index (`0x7c1d780`),
  `+0x48` `b`, `+0x58` `an`, `+0x60` `si`, `+0x68` `dmi` (no JSON keys: never on the wire), `+0x70` `dsi`, `+0x78`
  `dei`, `+0x80` `ddi`, `+0x88` `csi`. `M+0` / `M+8` is the queue of entries to add; the answer's missions are taken in
  order, each with the first queued entry (`0x347af50(M, &mission, entry)`), which is then dropped: the answer must hold
  one mission per entry sent, in the same order. A LostObject answer then goes to `0x347c060`.
- **Which cargo becomes lost cargo (high for the choice, medium for when).** `0x347cbd0(holder, cargo list, area)`
  (from the mission system at `0x33b86ce`, inside `0x33b84f0`, which `0x33b0e90` calls for list entries of kind 4, and
  of kind 2 with bit 61 in the id; `0x33b0e90` is called from five places of one state routine around
  `0x289d000..0x28a1400`, medium: the porter's death or loss of cargo) runs only while `M+0x46c` (signed in, from
  `0x346f680`) is set. Per cargo record: no order (`+0xb0` 0) gives `omt` Private, or Shared_Last_Stranding in area 100
  when that kind has room and `0x347a930` agrees; an order's cargo gives Dynamic when `+0x204` bit 22 is set, else
  Static. `0x347a080` makes the entry: `mt` LostObject, `pr` Available, `sid` -1, `mid` the order's id (0 none), for a
  dynamic order (`mid` bit 61) `eid` its end location and `dmi`; the area from the cargo's `+0xc4`; `qid` from the
  cargo's place (`0x142f493d0`) or the order's end location; per case `nm` the item's own hash (item `+0x34`), `a` the
  cargo's `+0x100`, `ui` the unit (`+0xdc`, 0 without an order), `x`, `y`, `z` the place times `powf(10, 2)` (a delay-loaded import)
  (centimetres). An entry the online layer cannot take goes to a pool instead (`0x347d770`).
- **Caps per kind (high).** `0x347bf50(M, omt)`: a kind may hold Online_Supply 10, Private 120, Dynamic 10, Static 50,
  Shared_Last_Stranding 15 (the count at `M+0x68+16*omt`; the per-kind lists are `M+0x60+16*omt`).
- **Asking (high).** `findMissions` (`0x347f188..`): `areaId` the current area (`M+0x110`), `limit` from
  `0x3480680(M+0x454)`, `targetIds` from `0x34801a0` (players of the block list `0x7c1c4d0` and others, medium: the
  strand contracts), `targetRate`, `mlpp`, `plpp` from the online config (`0x34ba180()+0xc0`, `+0xb8`, `+0xbc`), `lpb`
  by a count of four tiers (`+0x98..+0xb4`), `qids` the pots from the location manager `0x7bfdff0`. The answer is kept
  in `M+0x50` (`0x3478200`); on an area change the list is cleared. Asked again every 600 s (`0x927c0` ms, or the
  config's `+0x74` s).
- **Not read:** what `0x3478200` keeps of another player's mission and how it makes its cargo, what
  `0x347cdc0`/`0x347d050` (from `0x33b886c`, `0x33b8abf`: next to the mission system's success and fail requests)
  send, and what `getOrderedMissions` changes for the owner.

#### What the server does with them (`world/`)

- **Pavers: built** (`world/README.md`, "Roads paved together"). `devoteHighwayResources` adds each entry to what that
  player put into that paver; `getHighwayResources` answers per asked paver and resource `n` (the others', only while
  the policy shares them) and `un` (his own), `cs` (the others who put something into each asked paver, most first,
  with their likes) and `ul`; `sendHighwayLikes` adds likes to a player whose contributions were shared. Contributions
  count for the others exactly while an upload of that player would be shared at once (offer_builds yes, accept_offers
  auto, build allows him), are taken back by a withdrawal of everything and by remove-player, and are kept in the world
  file. Not built: linked servers do not carry them.
- **Road paths: not built.** Today `findQpidObjects` answers `ro` empty, and a body with `ro` and no `o` is answered
  with objects of every kind (a body without `ct`). Plan: answer a road request with no objects; store `createRoad`
  bodies once the reserve-upload address is known; answer `ro` by `rlid`/`qe` and `ct`, and `getRoadData` by id.
- **Signs: served as objects today**, through the same curation (per-kind counts, spread, picks); nothing to build until
  a live run shows a served sign placed or not.
- **Lost cargo: built** (2026-11-20, `world/README.md`, "Lost cargo"): `addMissions` kept per owner with an id of the
  server's and answered in order; `findMissions` with the others' lost cargo of the asked pots that nobody has taken,
  within the game's caps; `setMissionProgress` by `cr` and `id`, one porter at a time; `getOrderedMissions` the asker's
  own; `deleteMissions` by the owner only; under the rule `cargo` and the owner's standing. Not run with a game.
- **Shared lockers: built** (`world/README.md`, "Shared lockers"; "Shared lockers through the server" below): the
  missions that start at a place (a facility's `sid`, a structure's `dsi`) and supplies.

**Live checks to run first** (one signed-in game unless said; the server's `--trace` gives the bodies):

1. A delivery to a paver through its terminal: the `devoteHighwayResources` body (`ci`, `ri`, `n` as read above).
2. Two copies on the server with `share_roads` **off**: one delivers metals to a paver the other has not finished; the
   other's next ask (within 300 s, or at once when the area connects) and its paver's `+0x248`/`+0x524` before and
   after. Then the same after a restart of the second game (is the last `n` per key kept in its save, or does the whole
   `n` come again, bounded by the cap). With `share_roads` on as well, check that the materials are not counted twice.
3. Read `H+0x300`'s factor (`+0x14`) and dependent paver (`+0xc`) for a few pavers.
4. Place a sign while signed in: the `createObject` with `t`, `st` and `c`; then serve it to a second copy and read
   its online objects list (state of the `t` element) and whether the sign shows.
5. Drop cargo and leave it while signed in: whether `addMissions` is sent, with which `mt`, `omt`, `b`; and the
   `findMissions` body of a second copy in that area. (2026-11-20: the server answers both; the uploader is reached
   from the porter's state routine, so dying with cargo, or losing it to a river or a BT, is the likelier trigger than
   leaving it lying: try those too.)
6. Find a `findQpidObjects` with `ro` in a trace, and the reserve-upload address (`otgc://gateway_reserve_upload/...`)
   if a path is uploaded.

### Wasted cargo

**Evidence:** Static, 2026-11-21.

Read from the pinned executable only (build 13300582), nothing called and no game run. The reflected classes, dumped
with the method of "Message layouts from the reflection data" (offsets in the object; JSON key in brackets):

| Class | Members |
|---|---|
| `OTGCWastesPutBody` (0x38) | `QpidId` +0x20 int32 [`qid`]; `WastedBaggages` +0x28 `Array<OTGCWastedBaggageData>` [`wbs`] |
| `OTGCWastedBaggageData` (0x20) | `ItemHash` +0x8 int32 [`h`]; `Broken` +0xc int32 [`b`]; `X`, `Y`, `Z` +0x10, +0x14, +0x18 int32 [`x`, `y`, `z`] |
| `OTGCWastesGetBody` (0x30) | `Qpids` +0x20 `Array<OTGCWastesQpidData>` [`qpids`] |
| `OTGCWastesQpidData` (0x18) | `QpidId` +0x8 int32 [`id`]; `LastLoginDate` +0x10 int64 [`lgd`] |
| `OTGCWastesGetResponse` (0x38) | `Wasteds` +0x20 `Array<Ref<OTGCGetWastesBaggage>>` [`ws`]; `UpdateDate` +0x30 int64 [`ud`] |
| `OTGCGetWastesBaggage` (0x58) | `QpidId` +0x20 int32 [`qid`]; `UserId` +0x28 String [`uid`]; `BaggageId` +0x30 String [`bid`]; `Item` +0x38 `OTGCWastedBaggageData` [`wb`] |
| `OTGCWastesDeleteBody` (0x30) | `DeleteRequests` +0x20 `Array<OTGCWastedDeleteRequest>` [`reqs`] |
| `OTGCWastedDeleteRequest` (0x18) | `UserId` +0x8 String [`uid`]; `BaggageId` +0x10 String [`bid`] |

The gateway names next to them (strings): `otgc://gateway/e/putWastedBaggages`, `.../getWastedBaggages`,
`.../deleteWastedBaggages` (request names `otgc_put_wasted_baggages`, `otgc_get_wasted_baggages`,
`otgc_delete_wasted_baggages`). No put response class exists (the answer is taken as empty). A game parameter
`WastesRealizeNumMaxPerRequest` sits beside the highway parameters. The getters of the classes are at `0x32b1650`
(delete body), `0x32b1960` (baggage data), `0x32b1970` (put body), `0x32b1a70` (get body); the get response descriptor
`0x4da1a10` is returned by `0x34899c0` when `0x32adcb0` of its object's `+0x28` gives 200..299 (what that number is was
not read).

Observed (live, 2026-11-11, an Episode 3 save right after loading): `getWastedBaggages {"qpids":[{"id":102,"lgd":0}]}`.

Derived: the upload side exists. A game puts the cases it calls wasted at one place (`qid`, a qpid: the game's id of a
place such as a facility) with item hash, a broken flag and a position; it asks per place with a date (`lgd`), and is
answered with cases each carrying its owner and an id; it deletes by owner and id. `world/` implements all three
("Wasted cargo" in `world/README.md`).

Unknown: which actions send `putWastedBaggages` (thrown away, left behind, sunk in tar: `CarriedWastedCargoToSwamps`
is a nearby name), the unit of `x`, `y`, `z`, whether `lgd` echoes the last `ud`, how many answered cases the game makes
(`WastesRealizeNumMaxPerRequest`), and whether it deletes a case when its porter picks one up.

### Shared lockers through the server

**Evidence:** Static (2026-11-20).

Read from the pinned executable only (build 13300582), nothing called and no game run. Confidence: **high** for loads,
stores, enum values and message shapes read instruction by instruction; **medium** for which game action reaches which
routine; **low** where only names say it. All addresses are RVAs. The server side is built (`world/lockers.h`,
`world/README.md` "Shared lockers").

**Names (high).** The game calls the shared locker the *share box* (strings `ShareBox`, `UseShareBoxIn`,
`UseShareBoxOut`, `MenuItemTitle_ShareBox_In/Out`, `Dialog_SharedBaggageFull`, `AtSelectShareBox_IfHasOnlineLostBaggage`).
A facility's carrier has the slots (`EDSBaggage2SlotType`, `0x4c31a08`) 19 `Private` (the private locker), 20 `Public`
(the shared locker), 21 `PublicReceived`, 22 `Supply`. `EDSMissionType` (`0x4dca278`): 0 Delivery, 1 Collect, 2
LostObject, 3 Supply, 4 Special, 5 Free. `EDSOnlineMissionType` (`0x4df9650`): 0 Unknown_Online_Type, 1 Online_Supply, 2
Private, 3 Dynamic, 4 Static, 5 Shared_Last_Stranding. `EDSMissionCategoryDetail` (`0x4dca118`) 4 OnlineLostMission, 5
OnlineSupplyMission. `EDSLikeTargetType` (`0x4c74560`) has 22 `Supply` and 23 `TakeShared`; `EDSLikeType` normal, ur,
nr, as; `EDSTakeLikeReason` has `PickUpOnlineBaggages`, `DeliverOnlineUserBaggages`, `DonationUsed`.

**The online mission manager (high).** `M = **(S+0x58)`, `S` the mission system (`*(image+0x7c0aff8)`); its update
`0x347fed0` (through `0x347e3f0`, called from the mission system's update `0x33c4065`) sends, from `0x3480120`:
`findMissions` (request `M+0x298`) and `getOrderedMissions` (`M+0x208`) unless the game-state bits `0x18420041441932`
are set, then `addMissions` (`M+0x178`), `setMissionProgress` (`M+0x328`) and `deleteMissions` (`M+0x3b8`). Queues:
`M+0` count / `M+8` the missions to add, `M+0x10`/`M+0x18` the progress to send (one per request), `M+0x50`/`M+0x58`
the missions the service handed this game. `M+0x46c` is "signed in" (`0x346f680` of the login task). A find runs when
the timer `M+0x448` runs out (600 s, or the online configuration's `MissionsUpdateIntervalMsec` x 1000) and when the
porter arrives at a place (`0x347d110(holder, 1, 0)`, from `0x3350577`; it needs a current place, `0x2f496f0` on
`[0x7bfdff0]`, the game signed in and no find pending at `M+0x298`; it sets the timer to the clock `M+0x450` plus the
interval). Standing at a facility after something is left there, a game is not asked again until the timer runs out or
the porter arrives anew (live 2026-11-21). Nothing is sent while `M+0x46c` is 0 ("Signed out by another game's ticket").

**A mission entry (high).** `+0` mid, `+8` mt (u16), `+0xa` omt (u8; sent and read only while the online manager's
`+0x5a` is set, which it is from the start), `+0xc` state (`EDSMissionState`), `+0xe` area, `+0x10` qid (the place's
qpid id: a construction's `+0x370`), `+0x14` flags (bit 1 sent), `+0x18` sid, `+0x1c` eid, `+0x20` did, `+0x28` rt,
`+0x30` et, `+0x38` id (string), `+0x40` cr and `+0x44` wkr (user handles), `+0x48` b, `+0x58` an, `+0x60` si, `+0x68`
dmi, `+0x70` dsi, `+0x78` dei, `+0x80` ddi, `+0x88` csi, `+0x90` rels.

**What the game sends when cargo is left (medium).**
- Cases: `0x33b84f0(S, records, construction id)` (from `0x33b0e90`, which walks a batch of cargo moves at one facility)
  and `0x33b8720` (one record) end in `0x347cbd0` / `0x347cdc0`, which make one mission per case with `0x347a080`: mt
  **LostObject**, state Available, cr and wkr the player, omt **Private** for a case of no order, **Dynamic** or
  **Static** for an order's case (record `+0x204` bit 22), **Shared_Last_Stranding** in area 100; with a construction
  id `0x347d2b0(M, 0, id, entry)` sets **sid** to that facility's construction id (or **dsi** {id, x, y, z} for a
  player's structure, construction `+0xb2`) and qid to its `+0x370`. A case put in a MULE postbox comes the same way
  (`0x2c69716`, carrier type 9).
- Counted items: `0x33b8a70(S, construction id, item hash, count)` (from the menu code at `0x32334c1`) ->
  `0x347a650`: mt **Supply**, omt **Online_Supply**, state Available, `si` = {ItemHash: item `+0x34`, Num}, qid the
  facility's place, sid -1 and eid the facility (`0x347d2b0` kind 1); then telemetry (`0x3423ae0`). `OTGCMissionSupplyInfo`'s
  two members have **no JSON keys** in this build, so what a supply's `si` carries on the wire is unknown.
- Low: that `0x33b0e90` is the shared locker's "put in" and `0x33b8a70` its "give items" is read from what they pass, not
  from the menus.

**The calls (high).** `addMissions` sends the queue in order and reads `{"ms":[OTGCMission]}` (its request's type list
ends with `OTGCAddMissionsBody` and `OTGCMissions`): each answer, in order, fills the first queued entry
(`0x347af50`) and takes it off the queue, so the answer must have one mission per mission sent. `findMissions` sends
`areaId` (`M+0x110`), `qids` (the current place, or with `M+0x46f` a list from `0x2f49b20`), `limit` (between
`MissionsFindNumMin` and `Max`), `lpb` (by how many cases the player has: 60/40/20, the configuration's
`MissionFindMin/MaxPotLimitNumMax*`), `mlpp` (`MissionFindPotMissionLimit`), `plpp` (`MissionFindPotPrivateLimit`),
`targetRate` (`MissionFindPriorityRate`) and `targetIds` (`0x34801a0`), and reads `{"missions":[...]}` into `M+0x50`
(`0x3478200`). `setMissionProgress` sends one entry: `cr`, `id`, `pr` (state name), `bgs`, `did`, `ddi`, `qid`, `csi`,
and reads one `OTGCMission` back (the top level): for `Progress` it updates the kept entry of that id; a failed call
(status) reaches the mission system as event 4 with the error. The online configuration is `0x34ba180()` (members:
`MissionsFindNumMin +0x6c`, `Max +0x70`, `MissionsUpdateIntervalMsec +0x74`, `MissionsGroundDistributeNum +0x78`,
`MissionsShareBoxDistributeNum +0x7c`, `MissionsPhatomDistributeNum +0x80`, `MissionsShareBoxMaxNum +0x84`, ...,
`MissionFindPotMissionLimit +0xb8`, `PotPrivateLimit +0xbc`, `PriorityRate +0xc0`).

**What the game reads (high).** `0x347af50`: id, mid, qid, mt (by name), omt (by name), aid (the current area when it is
`M+0x110`), sid, eid, did, dsi, dei, ddi, **rt and et in milliseconds** (divided by 1000 while `+0x5a` is set), pr (an
empty one is **Ready**), cr (by name to a user handle), **only the first case of `b`**, an, si, dmi, csi, rels; `wkr` is
not read. A Supply answered without omt gets Online_Supply (`0x3478f65`). The mission system places a handed mission
that has a **sid** in that facility's **Public slot** (`0x334c4ad`..`0x334c536`: construction by sid `0x2c57350`, its
carrier `0x2c5e250`, slot 20, or 74 for construction type `0x27`, `0x2c52010`), unless the slot already holds
`min(MissionsShareBoxMaxNum (default 100), 800)`; then the mission goes back (`0x347e380`). Lost cargo without a sid
goes through the ground distribution (`0x3339140`: LostObject only).

**Likes (low).** The like target `TakeShared` suggests the taker's game sends `sendLike` for a take, with `oid` the
mission id; not followed.

**Live checks to run first** (two signed-in copies on `world/`, `--trace`): (1) put a case in a facility's shared
locker: the `addMissions` body (mt, omt, sid, qid, b); (2) the second copy at that facility: its `findMissions` body and
whether the case shows in its shared locker (`M+0x50` entries, and the locker's list on screen); (3) take it: the
`setMissionProgress` state, and the first copy's next `getOrderedMissions` and what its locker shows; (4) any
`sendLike` with the mission id; (5) give counted items to the shared locker: the Supply mission's `si`.

## Which screen is up: state flags and the open menu page

**Evidence:** Static only (2026-11-14).

Read from the pinned executable only; nothing here has been read from a running game yet. The mod's reader is
`mod/ui.h` (`puppet.ui`, pad `waitui`). The live checklist at the end settles what is marked inferred or unknown.

### The game-state flags

**Established:** `*(image+0x7bf6e88)` is the game-state object (constructor `0x2dc0020`, vtable `image+0x3dfedb0`).
`+0x8` holds 64 state bits for this frame, `+0x10` the bits asked for, `+0x20` a lock. The setter `0x2dce3d0(state, mask)`
takes the lock and ors the mask into `+0x10`; the object's update (`0x2dd0d2c`) compares the two words, reacts to the
changed bits and copies `+0x10` into `+0x8`. The script exports read `+0x8`: `GetGameState2` (`0x2dd36c0`) returns it
whole, `IsPauseMusic` (`0x2dd36e0`) tests mask `0x400000000037`, `IsStoppingGameEvent` (`0x2dd3760`) tests
`0x184f407fec7f7f` on both words and its loose form (`0x2dd3710`) `0x184f407fe47f7f`.

**Established — bits 0..30** have the values of the reflected enum `EDSGameStateForScript` (descriptor `0x4c66648`, 32
entries at `0x3df6e60`, 0x28 bytes each: value, name):

| Bit | Name | Bit | Name | Bit | Name |
|---:|---|---:|---|---:|---|
| 0 | TerminalOperation | 11 | Result | 22 | Loading |
| 1 | TerminalOperationSimple | 12 | FastTravel | 23 | HeartmanRoom |
| 2 | PauseMenu | 13 | GameOver | 24 | Renovation |
| 3 | PrivateRoom | 14 | Faint | 25 | Onsen |
| 4 | BaggageSelect | 15 | BossBattle | 26 | Setup |
| 5 | HandcuffDevice | 16 | AfterBeatBoss | 27 | CallingRadio |
| 6 | Cutscene | 17 | Annihilation | 28 | SystemPause |
| 7 | WeaponSelector | 18 | Movie | 29 | AreaChanging |
| 8 | Subspace | 19 | InGameCutscene | 30 | DirectIntoPrivateRoom |
| 9 | KnotSpace | 20 | InGameActing | | |
| 10 | StrideAreaEvent | 21 | RelocateBaggage | | |

Supporting reads: the pause menu's open handler (`0x32311b0`) sets mask 4; the music-pause mask's low bits `0x37` are
the two terminal states, the pause menu, the cargo selection and the cuff-link device; 49 call sites of the setter pass
one-bit masks covering every bit of the table.

**Inferred (two consistent reads) — bits 31..58** are the second enum `EDSGameStateForScript2` (descriptor `0x4c666c0`,
29 entries at `0x3df7370`) shifted by 31: bit 31 Night, 32 WW1, 33 M650Beach, 34 HiggsFistfight, 35 AllowPathRecord,
36 PathRecordStraightMode, 37 CancelMission, 38 EventsRestricted, 39 StayPrivateRoom, 40 RainSheleterSkipTime,
41 WaitCloseLoadingScreen, 42 PlayerDied, 43 PlayerFainted, 44 HUDHideImmediately, 45 HUDHideFadeout, 46 SignboardMenu,
47/48 the two ExplosionObject requests, 49 CanMoveCameraForInGameCutscene, 50 StaySubspace, 51 MemoriesOfCliff,
52 EndingStaffRoll, 53 HeavyCutscene, 56 RaceMode, 57 FiringRangeMode, 58 AfterBeatBossForTimer. The reads: the
music-pause mask's one high bit is 46 (the signboard menu, next to the other menus); `SetGameState` (`0x2dd3b80`, by
name hash) can set bits 15, 34, 38, 49, 51, 53 and 58 only, which are script-owned states under this shift; one function
sets bits 31, 32 and 57 side by side (`0x32c8288`..). The enum's table lists value `0x20000` twice; the second is
taken as bit 18 of that enum.

**Unknown:** which bits are set on the title screen and during the start-up notices (the stopping test is true there,
but it also asks `0x26303b0`, a save-dialog and streaming test); which bit the map, the structure menu and a paused
cutscene's Continue/Skip page set; whether `Setup` and `Renovation` are screens.

### The menu and its open page

**Established:** `*(image+0x57965f8)` is the game's menu object (constructor `0x1b1d150` stores itself there, vtable
`image+0x3bbd988`; the HUD is a different menu object, see "Finding the marker HUD"). Its fields, from the
initialisation at `0x1b1e150`:

| Offset | Meaning |
|---:|---|
| `+0x20` | the menu resource (reference counted; for this game `DSUIMenuResource`, vtable `image+0x3e67750`) |
| `+0x98` | u32 phase; an action asked while it is 1 or 3 is queued at `+0xf8` (`0x1b1dccc`) |
| `+0xb0` | page manager, 0x60 bytes, vtable `image+0x3bc8820`: `+0x8` the menu, `+0x10` the open page, `+0x58` the resource's error page |
| `+0xb8` | layer manager, 0xa0 bytes, vtable `image+0x3bc88d8`: `+0x8` the menu, counted pointer lists at `+0x10/+0x18` and `+0x20/+0x28` |
| `+0xc0`, `+0xc8`, `+0xd0`, `+0xe0` | further managers (0x738, 0xb60, ?, 0x80 bytes) |

`0x1b1dee0(menu)` returns `*(*(menu+0xb0)+0x10)`: the open page (a `MenuPage` resource) or null. The game's own code
compares it with a page resource before opening one (`0x3669b39`..`0x3669bfd`, which then calls the open-page function
`0x1b1e640(menu, page, ...)`), and treats null as "no page" (`0x30065b3`, `0x366559a`). `0x1b1eb60(menu)` asks the menu
to quit. `0x1b1df00(menu)` returns the first entry of the layer manager's second list, else of its first, minus 0x40.

**Established — a page's identity:** a page is a named resource: 16 identity bytes at `+0x8` (the resource's
find-by-identity, vtable slot `+0x70`, base `0x1b2cd80`, compares them) and its name at `+0x20` (find-by-name, slot
`+0x78`, compares `page+0x20`; the game's override `0x30e3c80` walks 19 slots). `DSUIMenuResource` (reflected, size
0x588) holds 19 page references from `+0x1e8`, 8 bytes each, in the order of the reflected enum `EDSUIMenuPageId`
(descriptor `0x4d0d048`): 0 DeviceMenu, 1 GameOverMenu, 2 DemoPauseMenu, 3 InGamePauseMenu, 4 SkipMenu, 5 MovieMenu,
6 CommonDialogueMenu, 7 LoadingScreenMenu, 8 TitleMenu, 9 SplashScreenMenu, 10 SignboardMenu, 11 BirthdayMenu,
12 InstallMenu, 13 PrivateRoomPhotoMenu, 14 SDRConfigMenu, 15 HDRConfigMenu, 16 PhotoModeMenu, 17 SaveDataLoadMenu,
18 KeyAssignMenu (4 and 5 are members without an enum entry). The base `MenuResource` keeps its start page at `+0x90`
and further pages in the counted list at `+0xb0/+0xb8`.

**Inferred:** the name is the engine's string (a pointer to the characters, the length in the 32 bits 8 bytes before
them, a reference count 16 bytes before them: the count is touched that way at `0x3614bf7`). The reader accepts 1..48
letters, digits and underscores only.

**Unknown:** whether the open page is null during ordinary play; what the terminal's sub-pages (its top list, Claim
Materials, the quantity and confirm steps) are: one device page with state inside the game's own UI manager
(`*(image+0x7c00128)`, reached through `0x30125a0`; `+0x2a8` and `+0x3a0` are touched when the pause menu opens), or
entries of the layer lists.

### The highlighted entry

**Unknown.** No selected-index member was established statically. Candidates are the objects in the layer manager's two
lists (the top dialog or panel) and what they point to; `puppet.ui dump` writes the menu, both managers and the first
four entries of each list (0x200 bytes each, from 0x40 before the entry) to the mod log.

### Live checklist

**Evidence:** For one run, one copy, Episode 3 save; `virtual_pad` on so the mod logs every change.

Each step: do it with a pad script, then read the newest `UI state:` line (`puppet.ui` with `state <stamp>` forces one).

1. Title screen, loading, start-up notices, first second of play: note kind, flags and page of each. Expect page
   8:… on the title, flags with Loading while loading, `gameplay flags=- page=none` (or a constant page) in play.
2. `tap ESC`: expect `paused flags=PauseMenu page=3:…`. `tap ESC` again: back to the step 1 play line.
3. `key F 2000` at a terminal: expect `menu flags=TerminalOperation` and page 0. Walk Terminal Options > Claim
   Materials > an item > quantity > confirm; after every key note flags, page and `layers=a/b`. If nothing changes
   between sub-pages, send `dump <stamp>` before and after one DOWN on a list and diff the rows: a byte or dword that
   moves by one is the highlighted index; record its object's vtable and offset here.
4. Leave the terminal; press ESC during its exit scene: note the flags and page of the Continue/Skip screen (expected
   Cutscene with PauseMenu or SystemPause, page 2 or 4).
5. `tap I` (cargo): expect BaggageSelect. `key TAB 800` (cuff links) and the map: expect HandcuffDevice. Hold TAB at a
   structure: note what the structure menu sets. `key 1 700` (weapon wheel): expect WeaponSelector while held.
6. A cutscene (take or hand in an order): Cutscene / InGameCutscene / Movie. Fast travel or a reload: Loading.
7. Run `waitui paused 5000` after `tap ESC` (expect `PAD waitui met`), and `waitui paused 1500` in play without ESC
   (expect `PAD script FAILED: waitui paused not there after 1500 ms`).

Then correct the masks in `mod/ui.h` (`LoadingMask`, `PausedMask`, `MenuMask`, `CutsceneMask`) for anything that
differed, and replace `item=unknown` once step 3 found the index.

### Menus and the mouse: the pointer decides

**Evidence:** Static; the cargo pages' Confirm, not yet seen live (2026-11-22).

- **Where the pointer comes from.** The game has two `GetCursorPos` calls. One is in the window procedure
  (`0x1a19be0`, the `WM_SETCURSOR`/`WM_NCHITTEST` path). The other is the window's method `+0x88` (`0x1a17f70`):
  `GetCursorPos`, then `+0x70` (`0x1a18c90`): `ScreenToClient` and the render-scale divisions. The mouse object (global
  `0x5559200`, vtable `0x3b9e038`) returns the pointer through its `+0x30` (`0x19b7cb0`, which calls the window's `+0x88`)
  and sets it with its `+0x70` (`0x19b9360`, which calls the window's `+0x90`: `SetCursorPos`). The tool wheel and the menus
  read this pointer, not raw motion.
- **The raw mouse handler** (`0x19b8d70`, called with each `RIM_TYPEMOUSE` record) adds motion to `+0xd8/+0xdc`. It sets
  the left (`0x1`) and right (`0x4`) button-down bytes (`+0xd0`, `+0xd1` of the current buffer) only when the pointer
  (window `+0x88`) is inside the client rectangle (window `+0x58`); the middle button (`0x10`) checks the stored place
  `+0x118/+0x11c`. The handler returns at once while `+0xb9` (disabled) is set.
- **Menu input functions** (enum `EMenuInputFunction`, reflection table at `0x3df2908`): `MOUSE_ACCEPT`, `MOUSE_CANCEL`,
  `MOUSE_MIDDLE`, `MOUSE_OVER`, `MOUSE_RANGE_OUT`, `MOUSE_SCROLL_UP/DOWN`, `MOUSE_ACCEPT_PAD`, the `NAV_*`, `ACCEPT`,
  `CANCEL`, `TAB_*`, `CYCLE_*`, `MENU_OPTIONS`, ... Which function a page's prompt uses is in the game's data, not the
  executable; the key-assignment list (`kDSFunction*`) has no menu entry besides `Menu_OpenKeybindMenu`.
- **The SELECT CARGO page** (terminal > Share Locker > Donate, and the cargo menu): the bottom "Confirm" prompt shows the
  mouse with its left button lit; "Move To" beside the highlighted row is the same left button, "Select Multiple" the
  middle one. Live (2026-11-21/22, 30 keys, buttons and holds): no key or pad button confirmed; ENTER, DOWN and ESC work.
  A left click while the pointer is answered as the middle of the window lands on the porter's model, not on a widget,
  so nothing happens: `MOUSE_ACCEPT` acts on the widget under the pointer. The `point` pad step (`mod/pad.h`) puts the
  pointer on the button: in a 16:9 window the Confirm label is at about (0.234, 0.80) of the client area, its icon at
  (0.117, 0.795). Live 2026-11-22 (one-step candidates, each followed by a wait with no pointer): the pointer alone
  highlights Confirm; `point ... LMB` (200 to 3500 ms), ENTER and SPACE with it did not confirm. In those the press
  came in the frame the pointer first appeared and the release after it had gone, so the proxy now presses only after
  4 frames at the place and keeps the pointer 4 frames after the step (`redirect/virtual_kbm.h`).
- **Where the buttons come from.** Only the raw handler above writes the button bytes (`+0xd0..+0xd4` of buffer
  `+0x104`); the flip `0x19ba520` toggles `+0x104` and carries the held buttons and the pointer into the new buffer.
  The window procedure's `WM_LBUTTONDOWN/RBUTTONDOWN/MBUTTONDOWN/XBUTTONDOWN` case (`0x1a1a4b2`) only re-activates the
  mouse of an inactive window (`+0x50`, `0x19b9140`) and calls `SetForegroundWindow`; button-up messages are not handled.
  Deactivation (`+0x48`, `0x19b9580`) sets `+0xb9` and clears both buffers.

## Shout, scan and vitals for the partner

**Evidence:** Static only, nothing called (2026-11-14).

Build 13300582. Everything here was read from the executable; no address in this section has been read or called in a
running game yet. The mod's use of it is `mod/signals.h`.

### The shout and the game's own answer to it

**Established - a voice request:** the player entity's voice controller is embedded at entity `+0x4500`. The script
export `DSPlayerSystem_sExportedPlayVoice` (`0x26e6e50` -> `0x26e98a0`) hashes a voice name (`0x190d040`), fills a
request `{u32 hash, i32 -1, u8 0, f32 0, f32 0}` and calls can-play `0x2717f30` (`+0x4500`, `0x26a0b70`) and play
`0x27352e0` (`+0x4500`, `0x26a6330`, third argument 1). These need a `DSPlayerEntity`; the partner body is a
`DSPlayerAKukanEntity` (1952 bytes) and has no such controller.

**Established - the echo:** the controller's handler `0x26b4620(controller, request)` compares the request's hash with
six constants (`0x14a9f2d0`, `0x7f90124`, `0x75928227`, `0x2158e6cc`, `0x533365cf`, `0x4063963b`: the shout voices)
and calls the echo manager (global `0x7be8668`) at `0x273a980(manager, int index, bool, player entity, bool, bool, bool,
int kind)`. That function gathers what may answer (other players' online objects near the porter, friendly NPCs) and,
for each, makes an entity from `DSPlayerEchoManagerConfig.EntityResource` (manager `+0x418` -> `+0x20`, virtual
`+0x88`), adds it to the world, hides it, places it (`0x22dff80`), finds its `DSEchoComponent` (`0x22b2a60(entity +
0x90, type 0x4c23ec0)`) and asks it to speak: `0x2bbf3a0(component, int sentence or -1, bool, float delay)`, which only
stores the request (`+0x58` delay, `+0x60` sentence, `+0x64` state 1). At most 8 at a time (manager `+0x490`).
`DSEchoComponentResource` holds `EchoSentenceResources` (`+0x20`, `Array<Ref<SentenceResource>>`): the other porters'
replies. **Unknown:** the component's update that plays the stored request, and how the manager removes the entity.
This is the game's own "another porter answers" voice; using it for the partner needs an echo entity made at the
partner body and removed afterwards (a later experiment: the creator call is the virtual one above).

**Established - a voice line from the body itself:** the export `DSPlayerEntity_sExportedPlayAkukanVoice(int)`
(`0x2757d40`) takes the resident double and tail-calls `0x273bb10(DSPlayerAKukanEntity*, int container)`: under the
entity's lock (`+0x790`) it reads the entity's resource (`+0x58`), `DSPlayerAKukanEntityResource.SentenceResource
Containers` (count `+0x118`, pointers `+0x120`; a `DSSentenceContainerResource` has `SentenceResources`, count `+0x20`,
pointers `+0x28`), returns when the container index or its sentence count is out of range, picks one sentence at random,
builds the engine's sound message (vtable `0x3cf3a50`, helper name `JNT_C_B_008_Head`, set up by `0x22d3d90(message,
sentence, 0, 1.0f)`) and sends it to the entity (`0x235c990(entity, message, 0)`). It has one caller (the export). The
partner body is made from the double's resource, so it has the same containers. **Unknown:** how many containers there
are and what each says (they are data, not in the executable), and whether any of them suits a shout. Signature
(24 bytes, unique): `4c 8b dc 55 53 49 8d 6b a1 48 81 ec b8 00 00 00 48 8b 05 09 55 82 02 48`.

**Local detection** stays the one confirmed live on 2026-11-12: `Basic_Upper_Type` 10 with `Basic_Upper_Force_Type` 4
on the porter's animation manager; both are mirrored controls, so the body's upper layer follows the shout already.

### The Odradek scan

**Established - the state machine:** `0x282b530(state, dt)` runs the scan for the player's state object `S` (entity
`+0x54c8`; the same object whose byte `+0x4c7f` bit 0 the export `DSPlayerSystem_sExportedActivateOdradek`,
`0x26e64c0`, sets as a request). `S+0x60` is the owning entity, `S+0x4850` the scan state (u32; the function writes 0, 2, 3 and 4 and compares
with 5; 4 is written when the pulse is fired), `S+0x486c` / `+0x4870` its timers. When the pulse fires (`0x282c528`)
it does `inc dword [S+0x4874]`, sets `S+0x4868 = 0.8f` and state 4. **Inferred:** `S+0x4874` is a count of pulses
fired; the mod reads it to see a scan (UNVERIFIED live).

**Established - what the pulse is drawn from:** right after counting, the function writes named global render
variables with `0x22af4f0(name, float)`, `0x22af220(name, int)` and `0x22af7b0(name, bool)`: for slot `n = count & 1`,
`OdradekSensorPositionX_n`, `OdradekSensorPositionY_n` (the porter's x and y), `OdradekSensorEmitDirectionX_n`,
`...Y_n` (`S+0x4880`, `S+0x4884`), `OdradekSensorAngleRadian_n`, `OdradekSensorDistance_n` (the scanner's range, its
object's `+0x2ac`), then `OdradekSensorLastIndex = n` and `OdradekSensorLastIndexValid = true` (false with no scanner).
`0x32e3d70` (four callers in the renderer) reads the same names back into a block of six floats. **Unknown:** what
drives the wave's sweep over time (no time value is among these variables), so whether writing a slot draws a new wave
at that place or only moves a running one. The mod's `partner_scan: "pulse"` is that experiment.

### Blood, stamina and battery: the real values

**Evidence:** Live, 2026-11-19.

With `E` the porter's entity (`player + 0x70`):

| Value | Where | Maximum | Evidence |
|---|---|---|---|
| blood | `S+0xc0`, `S = *(E+0x54e0)` | `S+0xc4` | written from outside: `B+0x28` below followed it at once; the full recovery sets it through `0x27400f0` |
| stamina | `S+0x110` | `S+0x104` (ceiling `S+0x108`) | the same; falls with a sprint and creeps back at rest |
| battery | float `D+0x4810`, `D = *(E+0x54c8)` | `D+0x4814` | 1000 of 1000 in Episode 1; written lower it recharges slowly |

`DSPlayerSystem_sExportedRecoverBattery` is `0x26e6f30` (-> `0x27e1010`: `D+0x4810 = D+0x4814`, `D+0x47f8 = 0`).
`DSPlayerSystem_sExportedRecoverFull` is `0x26e6f50` (-> `0x2738940`, all of the above). The registrar loads the function
into `rax` **before** the two strings of its entry, so the function above a name pair is that pair's. An earlier note here
took the next entry's function for the battery's.

The block below is what the game reports, rewritten every frame: reading it is right, writing it does nothing.

### Blood and stamina

**Established - the status block:** `DSPlayerSystem_sExportedGetPlayerInfo` (`0x26e6b20` -> `0x26e9240`, about twenty out
parameters) copies from `B = player + 0x2b0`, the player being number zero of the manager at `0x7bc7568` (`0x23c60b0`:
`*(M+0x40)[i]` with `u32 +0x88 == 0`; its entity is `player + 0x70`). It returns `B+0x28` and `B+0x30` as they are, then
`B+0x28 / B+0x2c` and `B+0x30 / B+0x38` as rates, then `B+0x40` and `B+0x40 / B+0x44` (at most 1), `B+0x5c` and
`B+0x5c / B+0x58`, `B+0x64 / B+0x68`, byte `B+0xf0`, `B+0xe0` and `B+0xe0 / B+0xe4`, bit 10 of `B+0x4`, `B+0xf4 /
B+0xf8`, and more counters. **Unknown:** the meaning of each pair; the export's parameter names are not in the
executable. **Hypothesis used by the mod:** the first pair is blood (life) and the second stamina (the gap at `+0x34`
would be the current ceiling of a three-value gauge). To settle it: read both rates while sprinting (stamina falls)
and after a fall (blood falls).

**Live 2026-11-15, one copy, open ground, read once a second:** standing, both rates 1.00. In a twelve-second sprint
the second fell steadily (0.998, 0.997, ... 0.980) and did not come back in eight seconds of rest (0.979): that is
how stamina behaves. The first stepped once from 1.00 to 0.97 after five seconds of the sprint and was back at 1.00
three seconds into the rest; why is not known. After a drop from 12 m the first fell from 1.00 to 0.82 and the second
from 0.979 to 0.906, and both stayed there. So the hypothesis stands: the first pair is blood, the second stamina
(a fall costs both). Not seen yet: blood lost to a BT or to timefall, and stamina refilled by a drink.

**Carrying too much, off balance:** the porter's own animation controls `Is_Loading_Over` (bool 16) and
`Unbalance_Rate` (float 3), read by name from his animation manager like the other controls; the threshold for "off
balance" (0.5) is a guess until it is watched live.

## Test mode: material crates and the vehicle battery

**Evidence:** Static only, nothing called (2026-11-18).

For `mod/testmode.h` ("Test mode" in `README.md`): the item hashes of the six materials' crates, and where a vehicle's
battery charge is.

**Material crates.** `CreateBaggage` takes an item hash (`DSGameBaggageListItem` +0x30, "Cargo" above). The names of
the items ("Resins ({0})") are text resources in the packed game data, not in `ds.exe`, so a hash cannot be named from
the executable alone. What is known:

| Material | Hash | Status |
|---|---|---|
| resins | `0x0782598d` | **verified live** (2026-11-03): `CreateBaggage` made a "Resins (40)" crate. Whether a larger resins crate exists is not known |
| chiral crystals, metals, ceramics, chemicals, special alloys | unknown | the mod leaves them out of a set and logs which |

Leads, not confirmed:
- `ds.exe` compares an item hash in `edi` against a sorted set of 23 constants (a compiler's binary search, RVA
  `0x14bdcbd`..`0x14bde55`; the function returns early for all of them): `0x0782598d` (resins), `0x07cd5bdc`,
  `0x1a8b69f4`, `0x20cccd70`, `0x25b8dffe`, `0x2b555a36`, `0x2c135263`, `0x2f82df73`, `0x36e82c0a`, `0x3a301c45`,
  `0x3ba421c5`, `0x485b9f46`, `0x49cfa2c6`, `0x4a6e2ac1`, `0x593ed935`, `0x594cd15e`, `0x5c5e68cc`, `0x6171da8e`,
  `0x61f4fc71`, `0x6296fd65`, `0x69dddce2`, `0x768c05ae`, `0x7b8d3887`. Resins is in it, and 23 is close to six
  materials in four crate sizes: perhaps the material crates. What the function is for was not traced.
- Of those, `0x594cd15e`, `0x3ba421c5`, `0x6296fd65`, `0x6171da8e` and `0x1a8b69f4` appear in test-copy mod logs
  (`CARGO list`, cargo announcements); `0x594cd15e` is the most frequent after resins in early Episode 1, where the
  porter's records were metals, MULE boots and resins ("Cargo" above): perhaps metals.
- 48 code sites call a script-binding pointer (`[image+0x7c346b0]`) as `mov ecx, hash; mov edx, count; call`, resins
  among them (RVA `0x3be3ee`, count 1); probably the game giving items at story points. Not traced.

To settle them (README "Test mode", live checklist): a crate of each material on the ground beside the porter, the
lab command `list 3 <stamp>` in `puppet.cargo`, the record's `item=` per material; then `CreateBaggage` with each.

**Vehicle battery.** `VehicleEntityResource +0x130` ("Vehicles", "Entity and resource identities") is the resource's
battery setting, shared by every vehicle of the kind, not a vehicle's charge. The porter's own battery is another value
("Blood, stamina and battery: the real values"). The executable has no class or
field name for a vehicle's charge (the strings `VehicleBatteryGaugeCoefficient` and `VehicleBatteryGaugeHeight` are HUD
settings). Not known: where the riding vehicle keeps its charge. Next step: with a truck, read the vehicle entity's
floats before and after a drive (the charge falls) and after a charger.

## Free build: the rules on where a structure may stand

**Evidence:** Static 2026-11-19; to be confirmed live.

Aiming the construction device: tick `0x28d8a30`, preview `0x28b1c60`, master check `0x2c38200` by category (general
`0x2c38740`, bridge `0x2c36590`, jump stand `0x2c3a560`, ladder `0x2c3c070`, rope `0x2c3f120`); passing sets player `+0xc08`
bit 7 and confirming (`0x28d8070`) queues through `0x2c47af0` with no second check. A reason byte N shows the HUD text field
`0x130+8N` (`0x306f861`): 01 outside the chiral network, 08 structure too close, 13 obstacle, 15 deep water, 16 footing, 17
slope. After it is built, the class's settle (vtable `+0x60`, `0x2c346d0`; jump stand `0x2cf5c..`) casts four rays and takes
down a structure with no ground, or moves it; a load does not repeat the placement check but settling follows it, so the
settle changes must be on whenever such a structure exists. `freebuild.h` has every byte. Not covered: bridges (a bridge
without its far end is taken down at `0x2d1fab0`), the per-kind `LimitOfPlayerCreation` (config `+0x90`: past it the game
deletes an older structure), and `RestoreLastStrandingConstructions` (`0x2c8a710`), which still deletes overlaps.

## Icons on the device map

**Evidence:** Live, 2026-11-19.

The map menu's update `0x31baa60(map = widget+0xaf0, ...)` empties its icon list and calls `0x31bda70(map, xmm1)` from the only
call site `0x31bac63`; that function gathers the markers, adds each with `bool 0x31a8780(map, item*)`, then sorts and gives
out slots, so an item added before it is drawn like the game's own. Items are `0x60` bytes: `+0` and `+0x10` x, y, z, 0
(game axes), `+0x20` u8 icon kind, `+0x22` u8 marker type (0: no marker behind it), `+0x28` u64 id, `+0x3c` f32 alpha 1, the
rest 0 (`+0x50` is the filter mask: 0 cannot be filtered). `0x31a8780` changes the item and returns 0 for one it does not take.
The area on show is the u16 at `[[map+0x1d10]+0x20]` (100, 200, 400 in its code), the mode the byte `map+0x1d1a`. The
porter's own area is `0x262a860(*(image+0x7be6318))` (live: 200 in the Central region). Kinds seen live, with the name the map
gives them: `0x9e` "Porter" (the one used), `0xb5` "Fragile", `0xb6` a tower, `0xa5` "Reverse Trike", `0xae` "Custom Marker".
The label under the cursor comes from the call at `0x319c5e6` to `0x31c5fd0(item, title, detail, flag)`, which the mod follows
to set the title of its own icons (id top byte `0x4d`). `mapicons.cpp` retargets both calls through stubs in the padding at
`0x31ba24b` and `0x31b9cfb`. No marker is made, so none of this is saved.

## Map markers shared: another player's pin on this map

**Evidence:** Static, 2026-11-20, nothing called.

For `mod/groupmarkers.h`: a player's pins are read from the user-marker block ("Map markers" above) and the others' are
drawn as map icons ("Icons on the device map"), never as user markers. What the code says:

- **No map is kept with a user marker.** The set routine `0x2f22d00(manager, pos, group, point, snap, flag, u16)` takes a
  seventh argument (`[rsp+0x70]` in its frame) that its body never reads: it writes `+0x10` position, `+0x20` id, `+0x28`
  flags, `+0x2c` in use, `+0x41`/`+0x42` snap, `+0x43` flag, `+0x4c` group, `+0x4d` point, and sets bits 2 (and 10 with
  snap) of the manager's dirty mask `+0x5f08`. The map menu's wrapper `0x2f22c90` passes the porter's area
  (`0x262a860(*(image+0x7be6318))`) there, and the load path (`0x2f35b83`) passes the saved u16, so the save carries an
  area per pin but memory does not. The mod tags a pin with the map its porter is in when it first sees it.
- **The map's paths for kind `0xae` ("Custom Marker") take an item without a marker.** Each looks the item's id up first
  and goes on when nothing is found: the label (`0x319c44d`: `0x2f28d10(manager, 6, id)`, null → `0x319c5da`, the generic
  call at `0x319c5e6` that `mapicons.cpp` retargets, so the mod's label is used), the icon texture (`0x31c72d2` and
  `0x31c7454`: null → the kind's own item, `0x31c7319` / `0x31c7494`), the item under the cursor (`0x31c2edf` looks up with
  the item's marker type `+0x22`, 0 for the mod's; the group it records at `map+0x4e0` is -1 without a marker). The sort
  `0x31916d0` puts `0xae` first, then 1, 3 and `0xaf`. `0x2f28d10(manager, type, id)` walks the type's pointer range
  (`+0x5dc4+4*type` first index, `+0x5e4c+4*type` count) and returns a record in use with that type and id, else 0. Not
  established: what the map's own "remove marker" action does with such an icon under the cursor (to be seen live: it should
  find no marker and do nothing).
- **Enemies one player tags (not built).** The manager has a MULE marker pool, type 4: allocated by `0x2f27530` (records of
  0x40 bytes built by `0x2f1f730`, type byte `+0x2d` = 4), its first index at `+0x5dd4`, count at `+0x5e5c`; `0x2f2d300(manager,
  type, index)` returns the index-th record of a type. Unknown: whether a type-4 record in use is a MULE the player tagged
  (scanner, binoculars) or any MULE the HUD marks, which MULE it follows (its attached type and id at `+0x30`/`+0x38`, if it
  has the user marker's layout there), and the game's own routine that marks a MULE. A live read of the pool before and
  after a tag is the next step.

## HUD markers: the icon a slot shows, and names over far players

**Evidence:** Static, 2026-11-20.

The marker HUD logic `L` (vtable `0x3e53b50`) rebuilds its record list `P = L+0x1a3c0` every frame in `0x30941b0` (called
from the update `0x3096960`), adds records with `0x308ea00(P, kind, pos, marker, id, flag)` and sorts with `0x30934b0`
(the mod's hook is that sort call at `0x3096571`). A record is `0x40` bytes: position `+0`, kind `+0x10`, marker `+0x20`,
id `+0x28` (the marker's own id when there is one).

- **Icon items.** `L+0x1a358` and `P+0x58` (= `L+0x1a418`, copied at `0x308dbc5`) are raw pointers (no reference held) to
  the `DSUIMarkerHUDIconResource` (`0x4cf0680`, 0x638 bytes, 193 reflected members). Kind `k` has its item at `+0x20+8*k`:
  `0x01` DeliveryBotIcon at `+0x28`, ..., `0x98` MuleLastKnownIcon at `+0x4e0`, `0xb1` LikeIcon at `+0x5a8`, `0xb4`
  BossCliffIcon at `+0x5c0`, `0xbc` NPCFragileIcon at `+0x600`, `0xc2` HackingIcon at `+0x630`. Kinds 0, `0xb2` and `0xb3`
  have no reflected member (no item). The item (`DSUIMarkerHUDIconItemResource`) has the Icon at `+0x20` and a
  ScaleDownCurve at `+0x28`; the Icon (`DSUIMarkerIconResource`) has UITextures (count `+0x20`, data `+0x28`), HUDIconHeight
  `+0x38` (`0x30897f0` lifts the record by it), TextureScale `+0x40`. A `UITexture` has TextureName (a counted string)
  at `+0x40` and its size (two int32) at `+0x48`; whether the names are filled in this build is to be seen live (`hudicons`).
- **Slots.** 256 of `0x130` bytes from `L+0x80`: layer count `+0x10`, layer elements `+0x18`, root element `+0x20`, kind
  `+0xac`, id `+0xb0`, record index `+0xbc`, seen this frame `+0xc4`, state `+0xca`. `0x30898a0(L, kind, id)` finds the slot
  of (kind, id) or a free one (state 0, kind and id cleared by `0x3086770(…, 0)`). At `0x30974e2..0x30976f8` the update
  calls `0x3086770(L, slot, 2)` when the record's kind, id or index differ from the slot's, or the slot is not in state 2;
  only that path calls `0x3091090(L, slot, 1)`, which sets each layer's texture from the item of the slot's kind
  (`0x3006c60(icon, i)`, `0x3646da0(layer, texture)`; a layer without a texture is hidden). Its per-frame call
  (`0x309d0df`, flag 0) does nothing but for the user-marker kind `0xaf`. So a slot keeps its textures until the game
  assigns it again. The per-frame scale `0x309ca50` reads the slot kind's TextureScale and curve and sizes each layer
  from the texture it holds (`0x1dde990(layer+0x158)`, a reference taken and given back).
- **Scale alias.** `0x3089aa0(icons, kind, …)` reads the item of the kind and, for kinds 9..`0x2d` (table `0x3089bf8`),
  the item of a second kind without a null check (`0x2b` reads `0x64`'s; `0x1a` none).
- **Distance and pinning per kind.** In the adder's distance `0x3089ce0` kinds `0x98` and `0xb3` take the same branch
  (`0x3089d58`, any distance); `0xb2` and 0 take the default. `0xb3` is the marker of `EDSMarkerType` 12 (MuleOdradek,
  the producer's switch at `0x30944c2`), drawn by its own logic. So no free kind has `0x98`'s placement.
- **What the mod does** (`hudmarkers.h`, lab only for now): its records keep kind `0x98`; on the frame after the game
  assigned one of their slots, the hook calls `0x3091090(L, slot, 1)` itself with the slot's kind byte set to the source
  kind for that call. The game's own markers and the resource are never written; a real MULE marker keeps its icon. One
  frame of the `0x98` icon is shown after each assignment. Rejected: swapping `0x98`'s item pointer in the resource (every
  real MULE marker assigned meanwhile changes, and the resource's references are held wrong if it is unloaded meanwhile);
  pointing `L+0x1a358` at a copy of the resource on frames without a real `0x98` record (no flash, but a game pointer is
  written every frame and `L+0x1a418` follows it a frame late).
- **Names over far players.** The hologram-name records (above, "Finding the marker HUD and a custom label", live
  2026-11-09) have no distance limit in the HUD's presentation: `0x307cab0` takes the first three of its list after sorting
  by squared distance, mode-0 records unconditionally, and projects each with `0x329dd60` (no visibility test). The mod
  gives the nearest far players such a record at the place the server gave (lab `hudnames N`). Cloning the Bridges ID
  subtree instead (the recipe above) mutates the menu graph from a HUD task that runs beside another (`0x37016a0` submits two
  payloads), which nothing here shows to be safe; not done.

## Keeping structures out of the world

**Evidence:** Static 2026-11-19; live the same day.

Manager `M = [image+0x7bf4960]`; objects: count `M+0x56a258`, pointers `M+0x56a260`. In an object: id `+0x30`, type `+0x34`, state
`+0x36` (0 Inactive, 1 Unrealized, 2 Realized, 3 Removing, 4 being realized), body `+0x88`, owner `+0xb2`, online id `+0xb8`,
collision of an unrealized record `+0x368`, map marker `+0x4a8`. Only state 0 has none of the three, and no per-record update.
State 1 is not "not there": it keeps its collision.

Every way out of state 0 asks `bool 0x2c35fb0(object, u8 needPlaced, boxes)`, from six calls (`0x2c65993` spacing, `0x2c8653b`
queue, `0x2c87fee` and `0x2c88142` walker, `0x2c8a8b1` last stranding, `0x2c923d1` load pass), except the record being accessed.
A refused record stays or goes to state 0. The save writer `0x2ccec10` does not store the state, so nothing of this reaches the
save. Do not set `+0xad` bit 3 (value 8) for long: the gate refuses the record and the writer drops it. Do not call the
`SetActive*Constructions` exports (they end in `0x2c45600`, which discards every queued construction request). `serverworld.cpp`
leads the six calls through a stub in the padding at `0x2c362f0`.

Leaving records out of a save: `0x2ccef00` calls the records' writer `0x2ccec10(M, stream)` once (`0x2ccef1f`, `e8`). The writer
skips a record with `+0xad & 8` (also owner 0 with `+0xb1 & 2`). `serverworld.cpp` leads that call through a stub in the padding at
`0x2c92480` (20 bytes of `cc` from `0x2c9247c`), sets the bit on the server's records, calls the writer and clears the bit.
Live (2026-11-19): a save written so left out the server's two records, and the game that loaded it later, away from the
server, had neither and every record of its own.

The load wrapper `0x2c9bc70(rcx, rdx, r8)`, called at `0x2e11b75`, is followed through a stub at `0x2c35420`: the player's own
records are numbered `10000 + ++[M+0x572d34]`, and the count is saved, so its value after the load separates the save's records
from what is built later.

## Common telop: a caption of any text

**Evidence:** Live, 2026-11-19.

`DSUINodeGraphBindings_sShowCommonTelop` `0x3055f40(int pivot, float x, float y, const char16_t* title, const char16_t* text,
float seconds)`, game thread. Both strings must be non-null. `0x3054b10(0, 1)` hides it at once. It needs the UI owner
`*(image+0x7c00128)` and that object's `+0xa0`. Live at 2560 x 1440: `x`, `y` are in a 1920 x 1080 screen, pivot 0 puts the
text's top left there; `\n` breaks lines; the title is drawn small above the text; six lines of about 30 characters fit
easily. No menu page opens and input stays with the game. One telop at a time: showing it ends the game's.

The telops are a queue at `*(owner+0xa0)+0x38` (count, then the array at `+0x40`), 0x140 bytes each: title `+0x10`, lines
count `+0x18` and array `+0x20`, seconds `+0x64`, pivot `+0x70`, ending `+0x130`, ending at once `+0x131`. Showing marks the
last one ending and queues the new one, so the old caption fades out and only then the new one fades in (seen live: over a
second with nothing readable). The hide call marks the first one ending at once and drops the rest. Hide and then show, in
one tick, replaces the text with no visible gap. Writing a new string into a telop already up changes nothing on screen.

## Common dialogue: text and up to three buttons

**Evidence:** Live, 2026-11-19.

Menu page 6. `dlg = *(owner+0x2c0)`, `owner = *(image+0x7c00128)`. The game's simple call is `0x30f3760(dlg, setting, const
Text* body, callback*)`; the mod builds the same record so it can set the labels. Record of 0x48 bytes:

| Offset | Field |
|---|---|
| `+0` / `+4` | rows (at most 3) / the row first selected |
| `+8` | setting: 0 OK, 1 OK/Cancel, 2 Yes, 3 Yes/No, 4 Yes/No/Cancel, 5 no button, 6 timer |
| `+9..+0xb` | each row's button type: 1 OK, 2 Yes, 3 No, 4 Cancel, 5 custom |
| `+0x10, +0x18, +0x20` | each row's label; `+0x28` the body (`Text`: a counted string pointer) |
| `+0x30`, `+0x34`, `+0x38`, `+0x39` | style, timer seconds, timer on, accept enabled |
| `+0x3a`, `+0x3b` | the back button answers, may wait behind another dialogue |
| `+0x40` | callback: an object whose first virtual function is called with `(object, type)` on the game thread |

Strings: `0x191caa0` makes the empty one, `0x191ca20` one from UTF-16, `0x191caf0` assigns, `0x191cad0` releases. Build: empty
strings at the four string fields, `0x30e7c10(dlg, record, setting)`, then replace labels and body, set the callback, and
`0x30f3540(dlg, record)` shows it (it copies the record), then release the four. Replacing only the labels of setting 4
keeps the types, so the three rows answer 2, 3 and 4; Esc answers 4. `dlg+0x20` is non-zero while it is up, `dlg+0x78`
counts those waiting. `*(image+0x57965f8)` (the menu layers) is null in the world; when set, its `+0xb0` then `+0x10` is the
open page. The world is not paused. After an answer the next dialogue takes input about two seconds later.

## Saving and loading on request

**Evidence:** Static only, nothing called (2026-11-14).

Build 13300582, read with objdump from the pinned executable; no game ran. The mod's calls built on this are behind
`story_resync` and its lab commands (`mod/story.h`); nothing below has been confirmed live.

Names come from the game's own reflection data: `ESaveGameType` 1 Manual, 2 Quick, 4 Automatic (0xf: every type);
`ESaveGameSlot` 0xfe Memory, 0xff Auto, 0..22 Slot0..; `ESaveGameRestoreReason` 0 Invalid, 1 Manual, 2 Continue,
3 MissionFailed, 4 Debug, 5 AllDream, 6 AllDream_GasFaint, 7 AllDream_NoDemo, 8 BlackSam, 9 BlackSam_Annihilation
(enum tables at `0x3f15d80`, `0x3f15fb0`, `0x3f15e20`).

Objects: `GameModule* G = *(image+0x7be6318)` (null at the title screen; the application object is `image+0x7be6330`
and holds the same pointer at `+0x700`). The save system is `G+0x2a0`: a list of requests (count i32 at `+0x88`,
pointers at `+0x90`), one 0x80-byte request each with a state at `+0xc` (1..5 a save, 6..15 a restore while a game
runs, 16 the load when a game starts, 17 an error shown to the player (inferred)), the type at `+0x10`, the slot at `+0x11`, the restore reason at
`+0x48`. `0x3633640(system)` is its update (a jump table over the state at `0x3634624`); the save job is `0x36297c0`,
the load job `0x36346b0` -> `0x2635ed0(G, reader, mode)`. `G+0x450` is a state byte of the module that a restore
request sets to 3 when it was 0.

**A save on request.**

- Save system: `0x3630440(G+0x2a0, u8 type, u8 slot, u32, u8, ptr, u8, u8 reason, ptr)` makes a request in state 1.
  One caller only: the update of the DS save manager (`0x341c51b`, the call at `0x341ca1a`).
- DS save manager `M = *(*(image+0x7c0d6b0)+8)`: it holds one waiting save (`M+0xc0` kind, `+0xc2` flag word,
  `+0xc8` type, 0xff = none, `+0xc9` slot, `+0xe1` reason) and each update works out the "unsave reasons"
  (`0x33fea20`, a bit mask; the script exports `DSGameState_sExportedCalcUnsaveReason` `0x2dd3670` and
  `...CalcAutosaveRequestUnsaveReason` `0x2dd3650` -> `0x33fe830` ask the same manager; their results were not
  decoded). While a reason holds it waits or
  drops the request (both paths exist: `0x341cbd6` keeps it, `0x341cbc0` clears it); otherwise it calls the save
  system. A request is handed to it with `0x3411580(*(image+0x7c0d6b0), request*)` (-> `0x3411590(M, request*)`),
  the request built by `0x28ac740`.
- The node-graph functions the game's own scripts use (registered in `0x3656a30`):
  `DSCreateSaveGame` `0x365c560(u8 type, u16 flags, u16 flags, u16 flags, u8, ptr)`, `DSCreateSaveGameForRetry`
  `0x365c5c0` (type 4, slot Memory, reason 5), `DSCreateSaveGameWithActivity` `0x365c930`,
  `..._PlusWakeupDreamDemo` `0x365c970`, `DSCreateSaveGameForStrideQpidArea` `0x365c6e0` (no arguments; kind 9, which
  the manager drops unless bit 35 of the state word at `*(image+0x7bf6e88)+8` is set), `DSCreateSaveGamePlayWakeupDreamDemo` `0x365c8f0`.
  All but two end in the common body `0x365c770`, which fills the request (type from the first argument, slot Auto,
  tag `0x1d0d8b5`, kind 1 for an automatic save) and calls `0x3411580`. `DSCreateSaveGame` passes flag `0x40` where
  the "PlayWakeupDreamDemo" variants pass 0: read as "no wake-up scene when this save is loaded" (inferred from the
  names; not seen live).
- What the mod calls (`story::nativeSave`): `0x365c560(4, 0, 0, 0, 0, null)`: an automatic save into the game's next
  autosave slot, made by the manager when the game allows a save. The mod then waits for a newer `checkpoint.dat`.
- `0x362b4a0(system)` is "a memory checkpoint exists" (used before the retry restores), not "saving is allowed".

**A load while a game runs.**

- Save system: `0x362d750(G+0x2a0, u8 type, u8 slot, u8, u8 reason, u32, u8)` makes a restore request (state 6): it
  first drops waiting saves, refuses silently when a restore is already under way or when the module is not in a
  running state (`*(G+0x400)`'s state under 4 or equal to 7; the byte `image+0x4ba4cdd`; `0x3581400`), then the update
  opens that save's file again (the name from `0x3635630(type, slot, ...)`), checks it and runs the load job. Slot
  Memory with reason 5 restores the in-memory checkpoint instead (the retry after a failed mission: callers
  `0x2dcac60`, `0x3420020`).
- Application: `0x2636990(app, u8 type, u8 slot)`: checks that the save exists (`0x26376e0(app, type, slot)`: a
  non-empty name from `0x3635630`; false for type 0xff or slot 0xfc) and calls the restore with reason 1 (Manual).
- The save dialog: its confirm handler `0x324f4b0` takes the chosen entry's type (`+0x30`) and slot (`+0x31`) and
  goes to `0x3668f00(_, type, slot)` when a game runs (`app+0x700` set) and to `0x36655d0` at the title screen (the
  title path that ends in the same application state change as `Application_sExportedContinueLastSave`).
  `0x3668f00` requires `G`, checks type and slot against their enums and calls `0x26376e0` then `0x2636990`. So
  this is the pause menu's Load Game. The script exports `Application_sExportedSelectAndLoadGame`,
  `GameModule_sExportedReloadLastSaveGame` and `MenuSaveDataDialog_sExportedSelectLoadSlot` are empty stubs
  (`0x18e9b10`) in this build.
- `Application_sExportedContinueLastSave` (`0x2642a00`) returns at once when `G` is set, which is why it does nothing
  during play (seen live 2026-11-07); it asks for type 0xf, slot Auto: the newest save of any type.
- What the mod calls (`story::nativeLoad`): `0x26376e0(app, 1, 0)` to tell whether the game lists `manualsave0`, then
  `0x3668f00(null, 1, 0)`.
- `0x3635630` takes the list of saves from the storage object `*(image+0x577b670)` (virtual `+0x18`, one list per
  name prefix `autosave`, `manualsave`, `quicksave`; entries of 0x38 bytes with the owner's user index and the
  format version in the dword at `+0x28`). It skips an entry whose user index has no user object (`0x1ddd610`):
  read as the place where a save of another account fails (inferred).

**Unknown** (each needs a live look; the commands are in `mod/README.md`, "Story within a session"):

- whether the storage object lists a `checkpoint.dat` that appeared or changed after the game started, or keeps a
  list from start-up (if it does, the load of a freshly installed `manualsave0` is refused with result 1, or loads
  the bytes that were there before);
- the thread these functions expect (the mod calls them from its game-thread tick, as it calls the mission requests);
- what the restore does to a running world in practice: the same path as the pause menu, so a loading screen and a
  new world are expected, as after "return to title and load" (which the mod already survives while connected);
- how long the manager takes to make the requested save, and which unsave reasons drop the request instead of
  delaying it;
- whether a save made with flag `0x40` really loads without a wake-up scene, and where the porter stands after it.

## Story orders: what a mission request does for a main order

**Evidence:** Static only (2026-11-14).

- The three requests the mod uses for standard orders (start `0x33b80a0`, success `0x33b82d0`, fail `0x33b75e0`)
  are the ones the game's mission scripts call: the script commands `DSMissionLogicCommand_sRequestMissionStart`
  (`0x33c9c30`), `...sRequestMissionSuccess` (`0x33c9c80`) and `...sRequestMissionCancelSilent` (`0x33c9bb0`) look
  the mission up by UUID and jump into them.
- Neither request looks at the order's category for main and sub orders. The start's check `0x33b0bc0` treats
  category details 0..3 and 5 alike (it counts the orders under way against a limit); the success request needs
  state 4 (in progress) or 0x800 and `0x33a1890(S, id)` false. Both only append `{id, new state, flags}` to the
  system's queue (`S+0x814f0`, or `S+0x81530` while a flag of the construction manager's current object is set);
  the system's update applies it.
- What a main order then does (cutscenes, a move of the porter, the private room, the next orders becoming
  available) is not in the executable: it is the order's own logic graph in the game's data, which reacts to the
  state. **Unknown** until seen live. Expected from the design of the requests: the guest's game runs the same
  logic as the host's did, wherever the guest's porter stands; a step that needs the porter at a terminal or inside
  a facility may not fit.
- Not carried by a request: what the delivery terminal's own routine (`0x33b28e0`) does beside the state: the
  result screen, likes, the facility's connection level. A guest whose main order is completed by request gets the
  state and whatever the order's logic gives, not the terminal's rewards (the same holds for shared standard
  orders). (Corrected 2026-11-15, "Delivery rewards" below: the reward routine runs from the
  success request itself, so a request does reach it; what it then gives is unknown.)
- The mod sends a story order's "fail" only for state 8; any other way out of "in progress" (states 32 cancel, 64
  not available, 128, 256, 512, 1024, 2048 exist in `EDSMissionState`) is logged (`ORDER story ...`) and not sent.

## Delivery rewards: likes, porter grade and facility connection levels

**Evidence:** Static only, nothing called (2026-11-15).

Where the game keeps them:

- Likes state `L = *(image+0x7bf83b0)` (section "Likes for the partner"): `+0x18` likes from the world (i64),
  `+0x20` likes from other players.
- Porter grade state `P = *(image+0x7bfd960)`: five experience totals (u64) at `P+0x18 + 8*i` and five levels (u32)
  at `P+0x538 + 4*i`, i = 0..4, each stored XORed with a mask made from key words at `P+0x8b8..+0x8e0`. For a total
  the 32-bit key is `u32[P+k] ^ u32[P+0x8d8]` with k = `0x8bc, 0x8c0, 0x8c4, 0x8c8, 0x8cc`, and the mask is
  `(((key & 1 ? 0x120400002 : 0) ^ (key & ~1)) << 31) | key`. For a level the mask is the XOR of two key words:
  `0x8c8^0x8dc`, `0x8cc^0x8dc`, `0x8d0^0x8dc`, `0x8d4^0x8dc`, `0x8e0^0x8b8`. Settings at `*(P+8)`: `+0x28` the cap of
  a total, `+0x30`/`+0x34` the level range, `+0x88 + 4*reason` a coefficient per like reason. The writer is
  `0x2f237c0(P)`: it takes the per-reason like totals from `L` (`0x2e0b6d0`), maps each of the 18 reasons to a bucket
  (`0x2e1f020`), adds buckets 0, 1, 11, 2 and 12 to totals 0..4 (clamped to 999999999999) and recomputes each level
  from the table at image `0x3e1cf00`. Which total is which of the five categories shown to the player is
  **unknown** (no names in the code); the mask arithmetic is read from the code and not yet compared with a live
  value.
- Residents system `G = *(image+0x7bfd948)` (a lock at `G+8`): `*(G+0x10)` holds the facilities' resources (count
  i32 at `+0x20`, pointers at `+0x28`), `R = *(G+0x18)` their records. A resource (`DSHouseholdInfoResource`):
  `+0x08` its UUID, `+0x20` the lowest points a record is set to, `+0x24` an initial level, `+0x28..+0x38` the
  points needed for levels 1..5, `+0x3c` the points per level above 5, `+0x40` the name hash (u32), `+0x58` the
  argument of the highest-level lookup `0x2f2cd60`. Records: an open-addressing table `*(R+0x28)` with capacity
  (u32, a power of two) at `R+0x34`, 0x30-byte entries: `+0x00` slot hash (crc32 of the name hash | 0x80000000;
  0 = free), `+0x08` the name hash, `+0x10` the resource, `+0x18` the connection points (i32), `+0x1c` the connection
  level (i32). Lookup: `0x2f28d60(R, name hash)` returns the entry's `+0x10`. The highest points a record takes is
  `resource+0x38 + 94 * resource+0x3c`.
- The level of given points: `0x2f23510(R, resource, points, highest level)` counts the thresholds reached.

What adds to them:

- `0x2f29f00(R, resource, amount, context)` is the delivery reward's "add connection points": points += amount
  (clamped as above), the level is recomputed, and for every level gained it runs the level-up: two calls on the HUD
  object of `0x32173a0()` (`0x321e070` before, `0x321dfa0` after, each given `context`), the record's level, a
  node-graph event through `R+0x38` when set, `0x345e900(resource, level)` (unlocks of that level when the porter is
  at a terminal of that facility: `0x3435fc0` per level, the terminal's byte `+0x96`), per-level bookkeeping in `P`
  (`0x2f21f60(P, level, 1)` for levels 1..5), a telemetry object, and the graph at `*R`. It also lowers a stored level
  that is above what the points give. Two callers: the delivery reward (`0x3349a58`, context = the order's record)
  and `0x2ab3bfa` with a null context, so a null context is a case the game itself uses.
- `0x2f22490(R, out, resource, amount)` adds the points with the same clamps and no level-up (the reward's other
  branch, taken when its evaluation says the level-up is shown later).
- `0x2f40a80(likes, points, resource, reason, ...)` (script route, under the lock at `G+8`): likes through
  `0x2e12c80` and points with the same clamps, no level-up. `0x2f410a0(uuid, level)`
  (`DSResidentsBasicNode_sSetForceFirendshipOfHouseholdByGGUUID`) writes the level as given (it can lower it), raises
  the points to that level's threshold and calls `0x345e900`.
- Script getters for comparison: `0x2f3f760(resource, out points, out level)`
  (`...sGetFirendshipOfHousehold`), `0x2f3f6f0` by mission id, `0x2f3f750` by name hash.

What a completed delivery does:

- The mission system's update `0x33b1750(S)` drains the request queue (`S+0x814f0`). Every success entry (flag
  `0x10`) is collected (`0x33b51d0`) and handed to `0x3348ee0(instance)`, which, unless the order record's flags
  (`+0x30`) have bit 7, runs the evaluation and reward routine `0x3348f70(instance)`: it evaluates the delivery,
  adds connection points to the client's facility (`0x2f29f00`, or `0x2f22490`; skipped when the order's resource
  flags `+0x74` have bit 7) and gives the likes (`0x2e12c80(L, amount, resource, reason, ...)`, or `0x2e12de0` for
  orders of that flag). After the batch the update calls `0x3345fa0` (at `0x33b1ba4`), which gives more likes through
  `0x2e12c80` and recomputes the porter grade (`0x2f237c0(P)` at `0x33464ab`).
- A hand-in at a terminal reaches it the same way: the terminal's routine `0x33b28e0` marks cargo units delivered,
  the completion check `0x33b1410(S)` (called just before `0x33b1750` at `0x33c4082`) calls the success request
  `0x33b82d0`, and the next update rewards it.
- So a mission completed by request (what the mod does for the partner) runs the same reward routine as a hand-in.
  This corrects the note in "Story orders" above that the rewards belong to the terminal's routine. What differs
  is its input: the evaluation reads this game's own delivery data (the unit rows' packed word and condition
  values, the play log of the order), and a game that never carried the cargo has other numbers there. How many
  likes and connection points the partner's game then gives is **unknown** until both games are read after one
  delivery; the mod's `REWARD` log lines are made for that.

The mod (`rewards.h`, `share_rewards`): reads the records once a second, sends a facility's points total when it
rises, and tops the partner's record up to that total with `0x2f29f00(R, resource, short, null)`. Called live on
2026-11-15 (next section).

### Why points at the cap left the level at 2: the facility's level cap

**Evidence:** Static (2026-11-15).

Seen live (2026-11-15, an Episode 3 save): `0x2f29f00` from the mod's tick took facility `3cbb068` from 215 to 216
points and then to 9450, the most its record takes, without a fault, and the record's level stayed 2. The same
table had other rows whose level is below what their points reach (433 points at level 0, 1026 and 1041 points at
level 2 beside 610 points at level 3) before anything was added.

Read from the code:

- The add routine computes the new level as `0x2f23510(R, resource, points, H)` with
  `H = 0x2f2cd60(R, *(resource+0x58))` (`0x2f29f89..0x2f29fa4`), and compares it with the stored level
  (`0x2f29fac`): higher runs one level-up per level gained (the loop `0x2f29fc1..0x2f2a09a` writes the record's
  level at `0x2f29fe2`), equal does nothing, lower writes the computed level (`0x2f2a250`). There is no other
  condition on the level in it.
- `0x2f23510` counts thresholds reached in a row for n = 1..H: level n needs `LevelTH<n>` (`resource+0x28 + 4*(n-1)`)
  for n up to 5 and `LevelTH5 + (n-5) * LevelTHDefault` (`+0x38`, `+0x3c`) above; it stops at the first one above
  the points and never returns more than H. So H is a hard ceiling for the level whatever the points are.
- `resource+0x58` is the reflected member `LevelCap : Ref<IntegerFact>` of `DSHouseholdInfoResource` (the other
  members match the layout above: `InitialFriendship +0x20`, `InitialFriendshipLevel +0x24`, `LevelTH1..5
  +0x28..+0x38`, `LevelTHDefault +0x3c`, `NameHash +0x40`). `IntegerFact` has `DefaultValue` at `+0x30`; a fact's
  UUID is at `+0x08`.
- `0x2f2cd60(R, fact)`: no fact gives 99. Otherwise, under the lock at `D+0x18` of the fact database
  `D = *(image+0x5794720)`, it looks up a context in the table at `D+0x20` (`0x1b02fa0`: slots of 0x20 bytes, a
  hash at `+0`, a 16-byte key at `+8`, the context at `+0x18`; capacity u32 at table `+0x0c`) by the 16-byte key at
  image `0x7bfd980` (set at start-up from the text `dbae0685-360c-4dc9-a358-8a22dde46ed9`, `0x18a2e90`), then the
  fact's UUID in the context's integer values at `context+0x50` (`0x1b037e0`: slots of 0x18 bytes, a hash at `+0`,
  the UUID at `+4`, the value i32 at `+0x14`; capacity at table `+0x0c`). A value found is the answer, else the
  fact's `DefaultValue`; the result is held to 0..99.
- The stored level (`record+0x0c`, table entry `+0x1c`) is the one the game's scripts read:
  `DSResidentsBasicNode_sGetFirendshipOfHousehold` (`0x2f3f760`) returns the record's points and that field. So the
  mod reads the right field. Other exports in the same table (`0x2f16484..`): `sGetFriendshipMaxLevel` =
  `0x2f3f810` (the cap through `0x2f2cd60`, raised to `InitialFriendshipLevel` and held to 5, plus "is 5 or more"),
  `sCalcFriendshipLevel` = `0x2f3f640` (`0x2f23510` for given points, with the cap or with 99),
  `sGetCalculationFriendshipLevelTH` = `0x2f3f6b0` (the threshold of a level), `sGetFloatFriendshipLevel` =
  `0x2f3f7d0`.
- The add clamps the points only to the record's range (`InitialFriendship` .. `LevelTH5 + 94 * LevelTHDefault`),
  not to the capped level's threshold: points above a capped level are kept by the game itself. When the cap is
  higher at a later add, the same comparison runs every missed level-up in that one call.
- `0x2f386a0(R)` (one caller, `0x33b9ce8` in the mission system) walks every listed resource: a missing record is
  made with `InitialFriendship` and `InitialFriendshipLevel`; for an existing one whose capped level from its
  points is below the stored level, the points are raised to the stored level's threshold. It never raises a level.

Conclusions, and how sure:

- The add routine does recompute the level, and the mod reads the level the game uses. Both are read from the code.
- The level stayed 2 because the game's level cap for that facility was 2 in that save. This follows from the code
  if the cap's value was 2; the value is game data (the fact's default) or save state (the database), not in the
  executable, so it is an inference until read live. The rows whose level is below their points before any add
  fit it.
- What sets the cap fact (which story step, to what) is **unknown**: facts are written by the game's logic graphs
  through generic routines. Whether anything recomputes a facility's level at the moment its cap rises is
  **unknown**; the only recomputation found is the one inside the add routine, at the next add.
- There is nothing for the mod to call after the add: raising the level past the cap would be something the game
  does not do (only the script route `0x2f410a0` writes a level as given, and it is a story tool). A partner who is
  further in the story can have a higher level for the same points; the top-up then leaves the level where the
  local cap puts it, and the game catches it up when the local story raises the cap and points are next added.

The mod now reads the cap for its log (`rewards.h` `readHighest`, read-only, without the database's lock, so for a
log line only; `levelOf` is `0x2f23510`): `rewards 0` and `reward_add` print `level cap <H>, points alone give level
<n>`, and a top-up that leaves the level behind the partner's adds the same in brackets.

Live checklist (one copy, the Episode 3 save, `share_rewards` on; read-only except step 3):

1. `rewards 0`. Expect every row to end with `level cap <H>, points alone give level <n>` and, for every row,
   `level == min(n, H)`; a row with `level` above that has a level the story wrote as given (`0x2f410a0`): record
   it. Facility `3cbb068` is expected to show `level 2 ... level cap 2`. `level cap unknown` in every row means
   the fact database's layout is not what is written above: record it, nothing else depends on it.
2. If `3cbb068` shows a cap above 2 with `points alone give level` above 2, the explanation above is wrong: record
   the row and stop.
3. Pick a row with `level < level cap` and points below the next threshold (`points alone give level` equal to
   `level`), and `reward_add` enough to pass the next threshold in steps. Expect the level to rise by one in the
   step that crosses it, the game's level-up notice, and no `STALL` line or fault record. This is the level-up
   path of the add routine, not run live yet (the 2026-11-15 run never crossed a threshold below the cap).
4. Compare one row's `level cap` with the stars the map shows as reachable for that facility, if it shows them.

## Many bodies of the player's kind in one game

**Evidence:** Live, 2026-11-16.

The entity creator used for the partner's own body (`EntityResource_ExportedCreateEntity` on the resident double's
resource) was called 80 more times in one session, 300 ms apart. Every call returned a `DSPlayerAKukanEntity`; every
body took the in-place art-parts dressing, an instance of the porter's animation network (the "upgrade" of
double.cpp), `SetVisible`/`SetSleeping`, the fixed-position mover and the join to the porter's update group
(0x23f4040, kind 0, several bodies on one porter). No pool limit was met at 81 bodies besides the resident double.
Removal through the game's queued removal worked for all of them while the game ran on. Cost on the mod's side:
about 170 microseconds per body per game-thread tick (what takes the time inside a tick was not measured).

## Boss replays

**Evidence:** Director's Cut Boss Battle; static, 2026-11-20.

RVAs of build 13300582. **Established** means read in the disassembly; **inferred** is marked; nothing here was run
live when it was written.

- **The replays are missions.** `0x33cb020(id)` is true for 17 ids: 320, 500, 615, 630, 20130, 20430, 20610, 20615,
  20640, 25130, 25320, 25430, 25500, 25610, 25615, 25630, 25640. Fact 12 (`0x33acd40(S = *(image+0x7c0aff8), 12)`)
  is "a boss replay runs". `0x33b80a0(S, id, 0, ranking)` is the mission start; its first act is the check
  `0x33b0bc0(S, id, 0)` (call at `0x33b80bc`), and nothing starts when it fails. Asked from the open world with a
  replay id (lab `replay ID`), it started nothing (live, 2026-11-20).
- **The Boss Battle menu** writes its code into the menu data D = `*(*(image+0x7c00128)+0x318)` (the getter
  `0x30d6a10`): accept (`0x30ee860`) sets `D+0x20 = D+0x30 (row) + 0x1f` and calls `0x307a4f0` (call at `0x30ee879`,
  rcx = D); cancel sets `0x63`. Ranking rows use codes `0x24..0x2b` with `D+0x2c = 3`, `D+0x30 = row`,
  `D+0x38[row] =` difficulty. Rows shown depend on facts `0x33ad060(S, 7..11)`, so a row number may mean another boss
  in another player's game (inferred).
- **The private room hands it on.** The game-flow manager GF = `*(image+0x7c0d6c0)` has 17 modes at `*(GF+0x10)+8*i`
  (each with an active bit `+0x14 & 1`); mode 1 is the private room (its vtable `0x3ed5140`; its enter `0x341eeb0`
  sets game state `PrivateRoom` and `GF+0x58` bit 25). In the room's player logic (`0x27672c0`, state `+0x138 == 3`),
  after the menu: code = `D+0x20`; unless `0x63`, `0x273fe10(*(logic+0x30), 0x1a, 1, 0)` (call at `0x27677ef`; it sets
  entry 0x1a of a table under `obj+0x58` through `0x284a990`), then `GF+0x80 = code`, `GF+0x8c = 1` (`0x27677f4`).
  The room's script reads them with `GetPrivateRoomBlackBoardFromCpp` (`0x33c9fe0`: `GF+0x78`, `+0x7c`, `+0x80`,
  `+0x8c`, only while bit 25 is set) and calls `RequestMissionStart` (`0x33c9c30`): `0x333b890(S+0xa8, resource)`
  (call at `0x33c9c45`) finds the mission record, whose `+0x38` id goes to `0x33b80a0(S, id, 0, 0)`. That the object
  `*(logic+0x30)` is the porter's entity is **inferred** (the same pattern at a dozen other callers).
- **Entering the private room.** `0x3411950(GF, hash, id, facility)`: hash `0x3a1bb216` queues a start of mode 1 when
  it is not active (request bytes: type 1, priority 0x80, start; `+4` id, `+8` the facility's `+0x30` or -1); hash
  `0x303767f9` queues its stop when it is. The mode accepts a start unless the game state has GameOver, PlayerDied or
  PlayerFainted (TerminalOperation or DirectIntoPrivateRoom set always pass; `0x34090a0`). The direct path
  (`0x2839640`, a vtable method) passes id -1 and the facility `0x2c57cf0(*(image+0x7bf4960), *(*(image+0x7be7980)+
  0xfeb4), 0)` (the facility table, 0x710 bytes per row, `+0x80`; handle `0x1fffff` is none). The terminal's own path
  (`0x27919e9`) passes the facility of `+0xfeb0` through `0x2c57350`. What `+0xfeb4` holds outside that path, and
  whether the room opens from anywhere, is **unknown**.
- **A human boss's life (inferred, UNVERIFIED).** `Entity_ExportedGetHealth` is `entity->vtable[0x78]`, GetMaxHealth
  `[0x80]`; `Entity_ExportedSetHealth` (`0x2361d10`) goes to the destructibility D = `entity+0xc0` (`0x23ec3f0`): it
  writes the damage `D+0x68 = full + D+0x6c - health`, full being `*(D+0x30)+0x24`, then `0x23ec970`. Where Higgs's or
  Cliff's entity is found is unknown (lab `bosslife 1` logs the porter's D and the actor manager's units).

The mod: `replayhooks.h` (the four call sites, through padding at `0x30ee89f`, `0x27679fe`, `0x33c9c6e`,
`0x33b8710`), lab commands in `puppet.cargo` (README "Boss Battle replays together"), `groupreplay.h`.

## Materials and repairs of a structure

**Evidence:** Static, 2026-11-20.

RVAs of build 13300582, read from the executable only (nothing here was run live when it was written). **Established**
means read instruction by instruction; **inferred** is marked. The mod: `groupsupply.h` (`group_materials`).

**The construction object's counts (established).** Six i32 per material set, in the material order the menus use:

| Offset | What | Who writes it |
|---|---|---|
| `+0x210` | this porter's delivered materials | `0x2c41540` (a delivery, the menu's job `0x2cf98e0`); the record maker `0x2c32d70` from request `+0x90` |
| `+0x228` / `+0x230` | count / pointer of a contributors list, 0x38 bytes an entry, materials at `+0x10` | the record maker, from request `+0xa8` (entries with a valid user id, `0x1434adf40`) |
| `+0x248` | other players' materials | `0x2c321a0` (the routine the partner's and the mod's gives use); the record maker from request `+0x528` |
| `+0x260` | this porter's repair materials | `0x2c41cb0` (the menu's repair job); the record maker from request `+0x558` |
| `+0x278` | float, durability restored by repairs in all | the repair method below |
| `+0x27c`, `+0x2b8` | two more repair sets (the first clamped per level by `0x2c41af0`, called from the online code at `0x344c6e7`); `+0x298` a repair contributors list | inferred: the others' repairs, as `+0x248` is for materials; not used by the mod |
| `+0xd8` / `+0xdc` | float durability / wear not yet applied | below |

- `0x2c58a50(obj, out[6])` is the game's "have": `+0x210` + every list entry + `+0x248`. `0x2c5d9d0(obj, level, out)`
  sums the steps 0..level-1 (the vtable's `+0xf8`), so the counts are totals over the structure's life and a level's
  need includes the levels below. `0x2c59770` (status) reports `total(level+1) - total(level)` as the need and
  `have - total(level)` as what is there, and returns 0 when that is supplied, 1 while not, 2 at the top level.
- `0x2c321a0` adds to `+0x248` only below the top level (`config+0x98`); at the top it only reaches the road branch
  (category 14: materials become road repair) and the object's `+0xf0` method.
- `setConstructionMaterials` (body `OTGCSetConstructionMaterialsBody`: `id`, `mat` = `+0x210`, `rmat` = `+0x260`) is
  sent by `0x2cb5bc0` after the menu's material job (`0x2cf9c27`) and repair job (`0x2d32dcb`) for any structure with
  an online id, the porter's own and other players' alike (pavers send their highway calls instead). The lab command
  `upgrade 1000000+…` goes through `0x2c41540` only and never reaches it; that is why the 2026-11-20 probe saw nothing
  sent for another player's structure. `coop-world` answers it as an unhandled call (200, nothing kept).

**Durability (established).** `+0xd8` is a float; the full value for a level is the config's
`RainDurabilitySec[level]` (`config +0xa0 + 4*(min(level,5)-1)`; 0 for structures that do not wear). The construction
update (`0x2cb9xxx`) collects wear from the rain at the structure (`0x2e0c3a0`, times `+0x348`, scaled by `+0x374`) in
`+0xdc` and moves it into `+0xd8`; a structure of the game's own never drops below `config+0xb4`. A level-up sets
`+0xd8` to the new level's full value and `+0xdc` to 0. Wear is each game's own (its own rain and time).

**Repairs (established).** The menu's repair job `0x2d32aa0` turns the six repair counts into durability:
`amount = sum(count[k] * repairValue[k])`, the values being floats at `config +0x210 + 4k` (config = `obj+0x90`; the
reflected names `CrystalRepairValue`, `ResinRepairValue`, `MetalRepairValue`, ... belong to them, the order not
checked), then calls the object's method at vtable `+0x140`, which is `0x2ca2d30(obj, float amount)` in all ten
construction vtables (`0x3dd9408`, `0x3ddaec8`, `0x3ddcc38`, `0x3ddd0e0`, `0x3dddea0`, `0x3dde098`, `0x3dde4d0`,
`0x3dde768`, `0x3dde978`, `0x3de03f0`): `+0xd8 += amount` capped at the level's full value, `+0x278 += amount`,
`+0xdc = 0`, and a message (`0x2cad900`, id `0x102856c`) when it crosses `config+0xb4`. Then `0x2c41cb0(obj, counts)`
adds the counts to `+0x260` (and keeps statistics), then `setConstructionMaterials`. A paver (type 36) divides the
amount by the job's `+0x20` and repairs its road through `0x2e79650` instead.

**Not established.** Whether a served object's `mt` entries all go into the contributors list (the receiver's
`+0x210` staying 0) or the builder's own entry lands elsewhere; whether the repair values are in the material order of
`+0x210`; which menu path a "Repair" in the structure's menu takes besides `0x2d32aa0`. The lab command `supply 0`
(mod/README.md, "Materials and repairs on shared structures") lists each structure's counts and durability to check them.
## Blood for a downed or caught player

**Evidence:** Static, 2026-11-20; nothing called yet.

For `mod/rescue.h` (README "Blood for a downed or caught player"). Build 13300582, read from the executable only.

- **The blood setter** `0x27400f0(S, float value, int32 mode, int32 noStat)`, S the porter's status component
  (`*(entity+0x54e0)`, "Blood, stamina and battery: the real values"). It clamps `value` to `[0, max(S+0xc0, S+0xc4)]`
  (mode 1 or 2 scales the maximum by the constant at `0x3bcad78` first; config bits `[*(S+0x98)+0x5c8]` bit 25 or
  `+0x5cc` bit 27 raise `value` to the floor at `0x3b87f94`; bit 23 or `+0x5cc` bit 25 skip any write that would lower it),
  writes `S+0xc0`, and when the blood fell: unless `noStat == 1` it reports the loss to the mission system
  (`*(image+0x7c0aff8)+0xa8`, `0x3333010`); at zero (and two global flags clear) it posts `0x2dce3d0(.., 1 << 42)`.
  `0x2740210(S, rate)` is the same with `value = rate * S+0xc4`. **Established** by its callers: `RecoverFull`
  (`0x2738940`, value = maximum), `0x2739930` (value = maximum), the add-blood routine `0x27023c0(S, delta, mode, noStat,
  u16 cause, u32* causeRef)` (value + delta, then records the cause when blood reaches zero), the cryptobiote
  (`0x277df93`: value + `[+0x1928]`) and the death state, which sets 0 (`0x28d43ce..0x28d46d2`, `0x28fd717`). Signature:
  the first 40 bytes (`40 53 48 83 ec 30 48 8b 81 98 00 00 00 48 8b d9 8b 88 c8 05 00 00 0f ba e1 19 72 0c f7 80 cc 05
  00 00 00 00 00 08 74 08`), unique in `.text`. The mod calls it with mode 0 and noStat 0 for a value in `(0, maximum]`,
  so never through the zero path. Which item effect the blood bag runs (strings `BloodPack`, `SpeedOfAutoRevoeryBlood
  FromBloodPack`, `BloodTransfusion` at `0x3e33118`) was not traced; a pack refills over time, the mod gives at once.
- **No external terminal BT escape was established in this pass.** The player's state 16 (`P+0x8a0`, P the player state
  `*(*(porter+0x5460)+0x54a0)`, not `*(porter+0x54c8)`: corrected live 2026-11-22, see "Assisting the BT struggle"; sub-state table `0x4bd1420`: 1
  `0x287ecb0` caught, 4 `0x287f250` dragged, 5 `0x2881a10`, 8 `0x2881ee0` ...) changes sub-state through the request
  byte `state+0x10a` (the current one at `+0x108`, a forced change `+0x10b`), applied by `0x2792680`. The dragged
  sub-state writes no request of its own; its exits are inside the catch. Sub-state 5 writes `Int_Is_GazerCut` and
  `Interactive_Type`: the interaction that cuts a BT's cord, not an escape, and it is entered from sub-state 8
  (`0x28838b2`) after checks of the interaction's target. A request of 5 while dragged would play it with no target:
  **not done**. No export ends a catch for the porter; the catcher's end message with reason `0x073933db` ended the
  fight and the porter voided out (2026-11-14, "Real captures"). So the mod gives a caught porter blood and does not
  pull him free in this implementation. See "Assisting the BT struggle" for the later bounded progress assist.
- **Unknown, for the live check:** whether a porter who is down (death state 9, or a MULE knock-out) keeps blood given
  while down and gets up sooner, or the game sets it again; whether the setter's config bits are set in some state.

## Footpaths: the roads porters walk

**Evidence:** Static (2026-11-20).

Read from the pinned executable only (build 13300582), nothing called and no game run. Confidence: **high** for loads,
stores, branches and message shapes read instruction by instruction or from the reflection data; **medium** where a
meaning is put on them (marked); **unknown** where nothing here shows it. All addresses are RVAs. This extends "The road
paths `o`" above: these "roads" are the paths porters walked between two of the game's own locations.

**The road manager.** `R = [[image+0x7bfa148]+0x628]` (the road system's `+0x628`: the system's update calls
`0x34a2b10(R)` at `0x2e83424` with `mov rcx,[rsi+0x628]`). Its update `0x34a2b10` is a state machine on the dword
`R+0x3038` (13 states, jump table at `0x34a41f4`): 0 idle, 1 build an upload, 2..4 upload and its answer, 5..8 fetch the
data of taken roads one by one, 9 send `deleteRoads`, 10 its answer, 11 send an ask, 12 wait for the ask's answer.
Which branch a step takes in states 1, 4, 6 and 8 is chosen by the online manager's byte `[0x7c192f0]+0x5a` (1 in a
signed-in game, as above); the other branch is an older upload through `reserveRoadUpload` and an upload address, not
followed.

**An upload (high for the shape).** State 1 (`0x34a2cc1`) appends a 16-byte digest to the serialized path at `R+0x38`
(`0x14349ecd0`: HMAC-MD5 with a 16-byte key made from two constants, `0x3edf2b0` xor `0x3edf2c0`; MD5 init `0x18fd4b0`),
base64-encodes it (`0x1915470`) and sends `createRoad` (getter `0x32aa640`, sender `0x34a2f04`, the address
`otgc://gateway_reserve_upload/e/createRoad`) with `OTGCCreateRoadBody` (descriptor `0x4d8d090`) from `R+0x3060..+0x3080`:

| Key | Member | From |
|---|---|---|
| `sid`, `eid` | StartLocationId, EndLocationId: int32 | `R+0x3060`, `+0x3064` |
| `aid`, `ver` | AreaHash, DataVersion: uint32 | `+0x3068`, `+0x306c` |
| `len`, `hdif` | PathLength, MaxHeightDifference: uint32 | `+0x3070`, `+0x3074` |
| `sq`, `eq` | StartQpid, EndQpid: int32 | `+0x3078`, `+0x307c` |
| `vq` | ViaQpids: int32 array | `+0x3080` |
| `data` | the path and its digest, base64 | `R+0x38` |

- The base `gateway_reserve_upload` is registered at sign-in (`0x347007b` and `0x34704a6`, service registry `0x32ae1e0`)
  with the same address and `Bearer` token as `gateway` (in the branch a signed-in game takes, the session's `gateway`
  with `/` appended): so `createRoad` reaches `<gateway>/e/createRoad` like every other call (medium: the branch is read,
  the request was never seen).
- State 4 (`0x34a3202`): when the request is done without error, its answer object (`R+0x3298`) is passed to the check
  below and the road is given to the road system (`0x2e745e0(system, &road, R+0x3098)`) and set to state 2 in the online
  object manager for both locations: the answer is an `OTGCRoadResponse` (descriptor `0x4d9f800`, keys at `0x4d9e060`:
  `id`, `sid`, `eid`, `aid`, `ver`, `uid`, `url`, `cr`, `lp`, `sq`, `eq`; size 0x70, `id +0x20`, `sid +0x28`, `eid
  +0x2c`, `aid +0x30`, `ver +0x34`, `uid +0x38`, `url +0x40`, `cr +0x48`, `lp +0x50`, `sq +0x54`, `eq +0x58`). The static
  descriptor of the `e/` variant has no answer type (`0x4d8ead0` is 0; it is filled when the getter first runs,
  `0x32a6220`), so the answer type is inferred from that use (medium).
- `reserveRoadUpload` (descriptor at `0x4da3448`: body `OTGCReserveRoadUploadPost`, answer `OTGCRoadResponse`) has no
  sender outside the request registry: not used by this build (medium).
- **What starts one (medium).** The road system's `0x34a13e0` (called at `0x2e80bc1` with data version 4) fills the
  fields above and queues the upload; it is reached through `0x2e802b0`, which serializes the walked path with the
  engine's writer (`0x1d3d4a0`, `0x1d42820`, `0x1d3e8d0`). `0x2e802b0` runs from `0x2e80de0(system, location id)`
  (callers `0x27f4249`, `0x2e88116`, `0x3415a29`, `0x341f230`) and `0x2e80d50(system, position)` (`0x341f21c`): in the
  game-flow code at `0x341f208` a location whose owner byte `+0xb2` is 0 (the game's own) passes its construction id,
  any other its position. So a path is closed and uploaded when the porter reaches one of the game's locations.

**The check of a road (high).** `0x34a0d60(R, road)`: both `sid` and `eid` must be construction records (`0x2c57350` on
the construction manager) whose owner byte `+0xb2` is 0, else the road is set to AlwaysFail (5) for both locations; the
creator `cr` becomes a user id (`0x34b0100`); the road is added to the online object manager as kind 15 (Road) under
**each location id as its area** (`0x3498de0`); the kind's room for both must not be negative (`0x3497c50`); a creator on
the block list `0x7c1c4d0` sets it to Fail (4).

**The ask (high).** Two senders put an `OTGCFindQpidObjectsRoad` (`ro`, descriptor `0x4d93640`: `qe` EndQpids int32
array, `rlid` RequiredLocationId, `plid` PrioritizedLocationId, `ver` Version, `ct` Count) into a findQpidObjects body
(`OTGCFindQpidObjectsBody`, `0x4d937c0`: `q`, `aid`, `u`, `ro`, `m`, `o`):

- the road manager's own ask, state 11 (`0x34a3f9a`): a body with `q` = the porter's area (`R+0x30bc`), `aid` (`R+0x30ac`)
  and only `ro`: `qe` from `0x349fa30(area)`, `rlid` (`R+0x30b4`), `plid` (`+0x30b0`), `ver` (`+0x30b8`, 4), `ct`
  (`+0x30a8`, the kind's room for that place, at most 10), sent through the object manager (`0x3499330`);
- `0x34a0420`, in the road manager's table at `0x3edf398` (a hook the object manager calls while it builds an area's
  ask): `rlid` = that area, `ver` 4, `ct` at most 10.

`0x34a0f80(R, location, prioritized, flag, version)` sets an ask up (state 0 then sends it): nothing while the state is 5,
11 or 12; a location of 0 or less means the nearest of the game's own locations around the porter (searched only with
the flag) or none. Its callers: `0x2e79830(system, plid, rlid, flag)` with version 4, called by the idle tick below, and
at `0x334a418` and `0x33e7663` (medium: arrival at a terminal; `0x33e765c` passes a location of the game's own).

**When the game asks (high).** In state 0 the idle tick `0x349f5d0(R)`:

1. If the byte `R+0x3611` is set, and the game is signed in (`0x346f680`) and not in the states `0x2630370` and
   `[0x7be6318]+0x44c` test, it asks for the porter's area with no location (`0x2e79830(system, -1, -1, 0)`) and clears
   the byte. **The road manager's reset `0x34a1540` sets it** (`mov word [rdi+0x3610], 0x100` at `0x34a174a`; the reset
   aborts its requests and empties its lists; called by the road system's reset at `0x2e7a626`, medium: on a load). No
   other write to `R+0x3611` was found.
2. Else, when the last fetch is more than 300 s ago (`R+0x3620` against the clock `0x2f30fd0`), and the nearest
   construction (`0x2c52fe0`) is a new one (`R+0x3618`) whose owner byte is 2 and category 1 or 3, it asks with the flag
   set (nearest location).
3. Else it sends again an ask that failed (`R+0x3598`) once the porter is in its area.

So, alone, a game asks once after a load and then only as its porter moves between places, at most every five minutes.
**Derived:** setting `R+0x3611` while `R+0x3038` is 0 makes the next idle tick ask for the porter's area at once
(`groupfootpaths.h`); nothing else the reset does is needed.

**The answer (high).** The answer callback `0x34a0210` (table `0x3edf370`; edx = the error): for each road of the answer
set's `ro` (`+0x20`) that the object manager does not have yet (`0x3497540` by id and `eid`), the check above; the kept
ones go to `R+0x30e8`. If none was kept while the state is 12, the state goes back to 0 (an empty `ro` does not leave the
manager waiting). On an error the ask is kept in `R+0x3598` (case 3 above). State 12 then moves them to `R+0x30d8` and
state 6 fetches each one: in a signed-in game `getRoadData {"id"}` (getter `0x32af170`, sender `0x34a3852`), answer
`{"data"}` (`OTGCGetRoadDataResponse`, `0x4d955c0`); else the road's `url` through `otgc://road_download`. A second
callback, `0x34a00f0` (table `0x3edf378`), moves a road the manager already has from state 0 to Activating (1) when both
its areas `sq` and `eq` exist in the area table `[0x7bfdff0]` and are at least at state 2 (`0x2f4a090`, `0x2f46840`;
medium: connected to the network).

**The data (high for the checks).** State 8 (`0x34a38e3`): the base64 is decoded (`0x19151d0`, length `3n/4` less the
`=`), at least 17 bytes, its last 16 must equal the digest of the rest (else AlwaysFail for both locations); then, when
`R+0x3378` is set, `0x2e6ff50(system, stream, &road, 1, 1)` reads it into the road system's table of roads (`system+0x148`
count, `+0x150` entries of 0x150 bytes keyed by the road's id at `+8`; a road whose id is there already gives Fail), else
it is kept with the road (`0x32b3c50`) in `R+0x30f8`; the time of the fetch goes to `R+0x3620`. The format of the path
itself: a byte count of names, that many u32, a length-prefixed block of zero-ended names, a byte count of segments
(`0x2e6ffcd..0x2e703c2`); not read further. **A server cannot make a road**: the digest's key is the game's. It can only
hand on what games uploaded.

**Taking back.** `deleteRoads` (getter `0x32aad90`, sender `0x34a3ca3`, state 9) is sent 30 s after the first id was
queued (`R+0x35a8` count, `+0x35b0` ids, `+0x35b8` time; queued in `0x34a1540`'s region by the road system at
`0x2e7a626`): a list of road ids under a key not read (the body is built from a type whose descriptor was not found).
`refreshRoad` (`OTGCRefreshRoadQuery`: `id`, `sq`, `eq`) and `findRoads` (`OTGCFindRoadsPost`) have no sender.

**What the game shows of them: unknown.** The fetched roads join the road system's table, the one that also holds the
roads the game draws; whether a received walk is drawn as a worn path on the ground, shown on the map, used for the
"other porters' routes" of the original game, or only counted, nothing here shows. Live check: two games, one walks
from a terminal to the next while signed in to `coop-world`, the other asks (the mod's ask-again byte) and fetches it;
read `system+0x148` before and after, and look along the walked line in the second game.

The mod: `groupfootpaths.h` (the ask-again byte), the server: `world/footpaths.h` (README "Footpaths walked together").

## Builder names and likes on live-built copies

**Evidence:** Static, 2026-11-20/21; not run in a game.

Pinned build 13300582, the hash in "Static reverse-engineering inventory"; focused `objdump` disassembly only, nothing
called. **High** where the stores and calls are named (read instruction by instruction), **medium** where a meaning
is put on them. All addresses are RVAs. The mod: `structure_social.h` (`build_social`).

**Why a live-built copy has no name.** The game's own copies of served objects get their creator from the answer's
`c` (request `+0x50`, `0x34b0100`; "Construction records" in "The player's own strand"), and the hologram resolves that
user's name through the user manager (getter `0x34ad870`; that an unknown user's name comes from the server's
`lookup` is medium, seen live for the game's own copies, row "strand notices" in `../STATUS.md`; a caller at `0x2c301df` passes it the user id of the object it labels, `0x30929f0` then shows the text). `build_received`'s
copies (`LIVEBUILD`) are made through the construction queue with the online id only, so creator `+0xb4` stays 0 and
there is no name and no like record. **Medium**: that the label of a construction is the `0x2c30100` caller and that it
reads the creator at `+0xb4`; a live check must confirm the name appears.

**The user record.** `0x34ad380(manager, &user, &fallback)` returns the 0x30-byte user record for an id (or the
fallback's address when the id is unknown): `+0x18` the display name (engine string, assigned with `0x190adf0`),
`+0x2e` the state byte; the getter `0x34ad870` returns `+0x18` for states 5 to 9 (5 = resolved) and a placeholder
or a fresh lookup otherwise. The manager's lock is the critical section at manager `+0x38`. `0x34abff0` releases a
user reference (`0x34b0100` returns an owned one).

**The like record.** A construction's likes live in a 0x70-byte record of the likes state (`[0x7bf83b0]`, records
counted at `+0`, array at `+8`, a lock at `+0x11f0`), keyed by the object's `+0x3c` (0 = none).
`0x2c48730(object)` drops the old record (`0x2e13bd0` when `+0x3c` is not 0) and makes a new one for the object's
creator, skipping type 0x24 and some class kinds (medium: the new key is stored at `+0x3c`); the construction init calls it at
`0x2c32fd6`, after the creator is copied. `0x2e157a0(likes, key, total)` finds the record by key (stride 0x70) under
the lock and sets its online total (clamped to 999,999,999); online code calls it at `0x34a56fd` and `0x34a09d0`
(medium: with an answer's `lp`). Likes given locally and not yet sent stay in the record's own fields, so setting the total
again does not lose them (**medium**).

**Likes given to the builder.** The game asks the server for its like history itself (`getLikeHistory`, names at
`0x4d9861f`/`0x4d9875f`/`0x4d987a1`): the like tick `0x2e1a690` re-arms its timer at `0x2e1b839` with
`imul ecx,[rax+0xd8],1000` (a setting in seconds, times 1000; bytes `69 88 d8 00 00 00 e8 03 00 00`), and the answer
handler around `0x346d6cc` calls the named award `0x2e12d40` (the likes state, the count, the sender's user, flags 7:
the counter popup) and then the info log `0x30929f0` with message hash `0x123e6440`: the "received likes" notice with
the sender's name. So the builder's game awards and announces likes on its own once the server has them in its
history; only the pace is the setting's. The mod writes `b9 b8 0b 00 00 90 90 90 90 90` there (`mov ecx,3000`, nops):
every 3 s whatever the setting, and only after the ten bytes match.

What the mod does with this (`structure_social.cpp`): for a LIVEBUILD copy (owner `+0xb2` 2, state 1 or 2, record id
and online id re-read and equal to the server's), `0x34b0100` the server's `c`, publish the server's `builder_name`
into that user's record (state 5) under the manager's lock, call `0x34ac430` + `0x2c48730` when the creator or the
like key differs, then `0x2e157a0` with the server's `lp`; user 1 (the local porter) is never bound to a Net copy.
Unknown until a live run: that the hologram then shows the name and the count, that a like given to the copy is sent
with the copy's online id (`sendLike` `oid`), and that the 3 s history read causes nothing else (the same tick also
sends this game's pending likes).

## Ziplines: how the game links them

**Evidence:** Static, 2026-11-20.

Question: can a received zipline (another player's, made as the Net variant 23) be linked to and ridden across, and
does a link one player makes between his and another's zipline reach the others? Read from the pinned executable only.

**The class.** `DSZiplineConstructionPoint` (reflection descriptor `0x4c45150`, size 0x590, no reflected members of its
own; base `DSConstructionPoint`). Constructor `0x2cf1aa0`, destructor `0x2cf31c0` (behind the deleting destructor
`0x2ce6710`, slot 1). Table at object `+0` `0x3ddcc38`; object `+0x18` (the construction record of "Structures") holds
`0x3ddcde8`, so a record whose first pointer is `image+0x3ddcde8` is a zipline. Its config (`object+0x90`,
`DSZiplineConstructionPointConfig`) has `ConnectCheckHeightOffset +0x4a0`, `ConnectCheckSphereSize +0x4a4`,
`PassableRadius +0x4a8`, `PassableRadiusLv2 +0x4ac`, `DistanceToOpen +0x4b0` (values are game data, not read).

**The links.** Object `+0x528` is an array: count (i32), capacity (i32, `+0x52c`), entries (`+0x530`), 24 bytes each: a
weak handle `{target, prev, next}` whose target is the other zipline's record (object + 0x18). `0x191c790` registers a
handle with its target (a list at target `+8`, under a lock picked by a CRC of the target), `0x191c810` unregisters it,
`0x1b54bd0(array, handle*)` appends a copy, `0x1b3e9d0(dst, src, n)` moves n handles. A handle whose target goes is
nulled; every loop over the list skips a null entry.

**Linking (slot 2, `0x2ce5520`).** After the base set-up `0x2c612e0` it calls `0x2caa000(manager, world word
[obj+0x38], &position [obj+0x40], category 9, radius = config +0x4ac, out array)`, which walks the manager's list for
that category (`manager+0x56a118 + 16*category`: count, pointers) and keeps every object of the same world word whose
distance (float, from the f64 positions) is below the radius. **No owner, creator or state test.** For each result it
appends a handle to this zipline into the other's list and a handle to the other into its own (`0x2ce55e3..0x2ce565f`:
`0x191c790`, `0x1b54bd0`, `0x191c810` at `0x2ce55fa`, `0x2ce560b`, `0x2ce5615`, and again for the other direction). No
uniqueness test (the array append is a plain push).

Who calls it: the construction queue processor `0x2c85ce0` calls slot 2 (`call [rax+0x10]` at `0x2c863fd`) for every
new construction object, after loading it from its request (`[rax+0x50]`) and before the gate `0x2c35fb0`, the state
change `0x2c6acf0` and the insertion into the category list (`0x2c86567`). So every zipline the game makes, from the
save, the menu, `CreateConstruction`, a `findQpidObjects` answer or the mod's livebuild request, links itself to every
zipline already in the table within its reach, both ways; it is not in its own category list yet, so not to itself.

**Unlinking (slot 4, `0x2ce57f0`).** For each entry it finds itself in the other's list, unregisters that entry, moves the
last entry into its place (`0x1b3e9d0(entry, last, 1)` at `0x2ce58ec`) and lowers the count (`0x2ce58b8..0x2ce5900`); then
unregisters and frees its own list and calls the base slot 4 `0x2c45760` (map marker, collision, online notices). The
removal paths `0x2c45076` and `0x2c953f8` take the object out of the manager's lists (`0x2ca1260`) and call slot 5 (base
`0x2c44cf0`), which calls slot 4, then slot 1. So **a zipline taken down leaves every list in that game**.

Other uses of the list: slot `0x2ce5ac0` (vtable `+0x80`) takes the lowest of the linked ziplines' `+0x448` (record
relative, object `+0x460`) for its own `+0x4b8`/`+0x4bc`; `0x2ce6510` (vtable `+0x150`) marks every linked zipline
(`+0x4a8` of the record, object `+0x4c0`) and hands each to `0x2ca3380`. Neither was followed further. The ride itself
(`HumanoidZiplineState`, `ZiplineDetectionComponent`) was not traced: **whether the ride checks the target's owner or
state is unknown**; the game's online mode lets players ride others' ziplines.

**On the wire.** `OTGCCreateObjectPost` and `OTGCObjectResponse` carry no link: `ExtraInfo` (`ei`) is only
`AlternativeQpidId` (`aq`), `CustomizeInfo` is `cp` and `col`, and no gateway call names a link. No object kind is a link.

**Conclusions.** A link is each game's, made from range when a zipline is made, so it never travels: a link between
player A's zipline and player B's exists in every game that holds both, and goes in every game that takes one down.
Held for a network across players: (1) every game holds the same ziplines (`build_received`, livebuild); (2) at the same
level, because the reach the ride uses follows the level (`PassableRadius` against `PassableRadiusLv2`; the link itself
is made with the level-2 radius whatever the level); (3) two cases the range query gets wrong for co-op: a zipline made
while the other end's record is not in the table yet (it is linked when the other is made later, unless the other was
made first and this one later appears without its set-up running, which is not known to happen), and a zipline kept out
of play in state 0 (`server_world`, "Keeping structures out of the world"), which the query still links. The mod's
`ziplines.h` checks the lists against the rule and repairs with the four routines above (high confidence in the
layout and the routines: read from the zipline's own code; the repair calls not yet run in a game).

## Gestures

**Evidence:** Static only, nothing called (2026-11-20).

Build 13300582. Read from the executable only; no address here has been read or called in a running game. The mod's
use of it is `mod/gestures.h` (README "Gestures").

**Established - no gesture key outdoors:** the game's key functions (`EDSFunction`, names `kDSFunction...`) have
`Common_Shout`, `Common_Sensor`, the markers, and four `PrivateRoom_Button0..3`, but nothing for a gesture in the field.
The private room's own gestures are named by its action table (`GestureThumbsUp`, `GesturePleaseLook`, `GestureStepping`
near `0x3dd4418`).

**Established - the gesture is a player action:** the player's action enum (entries from `0x3d8fd78`, 40 bytes each:
value, name) has `InGameGesture` = 0x15 (21), between `Damage` 0x14 and `Ghost` 0x16. Its action object (0x2e0 bytes,
made at `0x2798700`, vtable `0x3d830a8`, kept at the action owner `+0x860`) runs a sub-state machine: the current
handler at `+0x130`, chosen from the table `0x4bcd450` by `0x27bcba0(action, _, u8 index)` (exit the old, enter the new;
vtable `+0x98`). Handlers (phase byte r8b: 0 enter, 1 exit, 2 update): 1 `0x277d050`, 2 `0x277d2a0`, 3 `0x277d410`,
4 `0x277d9b0`, 5 `0x277dcb0`, 6 `0x277e610`. On entry each pulses `Action_Rewind` (bool 0x29) and `Action_Rewind_Long`
(0x42) with `0x2741c80`, sets `Is_InGameGesture` (bool 0x38, `0x273f7f0`) and `InGameGesture_Type` (float 0x31,
`0x2741df0`): 0, 1, 3, 4, 7 and 8 for handlers 1, 2, 3, 4, 5, 6 (constants `0x3b87f94` 1.0, `0x3b87f98` 3.0,
`0x3b8f2e0` 4.0, `0x3b9304c` 7.0, `0x3b93050` 8.0). On exit each clears `Is_InGameGesture`. The registration writes the
two enums at `0x188416f` (bool 0x38) and `0x1884fca` (float 0x31); the mod's mirror has them as bool 56 and float 49.

**Established - how it starts:** a request byte at the player entity `+0x5af0` (with an id at `+0x5b58`, a target
transform at `+0x5b10..`, two floats at `+0x5b5c`/`+0x5b60`, a mask at `+0x5b70`), written by `0x273f9a0(entity, u32
kind, const transform*, u32 id, float, float)` (the last request wins) and through the wrapper
`0x273fba0(entity, kind, id, float variant)` (the entity's own transform `+0x2c0 -> +0xc8`); `0x2737e60` clears it. The
gesture action's start test (vtable `+0x8`, `0x27d56f0`) maps kind 2 to handler 6, kinds 5 and 6 to handler 3, kind 7 to
handler 4, and an interaction prompt of type 0x9a (built at `0x279d740`) to handler 5. Handler 3 reads the variant
(`+0x5b5c`: 1.0 -> `Temporary_Float0` 1, 2.0 -> 2 and a flag, else 0); with kind 6 it holds the pose (`Temporary_Bool0`,
type 3) and ends after 40 s or a cancel input; with kind 5 it takes another path (`0x28dbee0` on the action `+0xb0`,
camera-like fields at action `+0x90 -> +0xab0..+0xadd` written on entry for both). Handler 4 (kind 7) ends after 15 s or a
cancel input (`+0x5340` bit 26) and sends message `0x4e6fbb3e` through `0x284a7d0` when it does.

**Established - who asks:** the script export `DSPlayerSystem_sExportedSendDSPlayerMessage` (registered at `0x266c326`,
implementation `0x26e7120(u32 message, i32 arg, float, void*, void*)`): returns when the player system global
`0x7be7980` is null, else finds the local player (`0x283ec30`) and calls `0x2737db0(player, message, arg, float, p, q)`,
which checks the class of the player's message handler (`player+0x520`) and calls `0x27e0750(handler, message, arg,
float, p, q)`. That handler is a switch on name hashes (CRC-32C, initial value 0, no final xor, as `0x190d040`); the
names are not in the executable. Three of its cases make gesture requests on `handler+0x428` (the entity) with id
`*(0x4af1150)`: `0x26c38479` -> kind 7 (unless `0x3409690(*(0x7c0d6c0), 4)` is true; at `0x27e0c39`), `0x42b1876c` ->
kind 5 (variant 1.0 when arg is 1, else 0; `0x27e0c5a`), `0x46fe4b26` -> kind 6 (arg 1 -> 1.0, arg 2 -> 2.0 at
`0x3b8f2c8`, else 0; `0x27e0cf7`). Kind 2 comes from an animation-event name hash `0xa04073d` in another action
(`0x27da692`), not from a message. Signatures the mod checks (each unique in `.text`, at its address): `0x26e7120`
(24 bytes), `0x2737db0` (24), `0x27e0750` (32), the three comparisons `0x27e0776`, `0x27e09a2`, `0x27e0cb9` (16 each)
and the three request blocks `0x27e0c39` (24), `0x27e0c5a` (32), `0x27e0cf7` (32).

**Established - the mirror carries it:** `Is_InGameGesture` is not a pulse-only control (`controls.cpp` holds and steps
it), `InGameGesture_Type` is a stepped float, and the two entry pulses reach the body as triggers (`gestures_test.cpp`).

**Unknown:** what each message's gesture looks like and what the game's scripts call them; whether the `0x3409690` guard
or the action rules refuse a request in ordinary play; whether kind 5's other path moves the camera visibly; that the
pinned call has no effect beyond the porter's action (the handler's other cases were not followed). Handlers 1, 2 and 5
(types 0, 1, 7) have no message route found.

**Confidence:** high for the addresses, the enums and the message-to-request mapping (straight-line code); medium for
the meaning of the variants and the ends (read from the update phases, not run); none for the look of any gesture.

## Odradek scan

**Evidence:** Static, 2026-11-21, nothing called; for `group_scan`.

Build 13300582, read from the pinned executable only. It extends "Shout, scan and vitals for the partner" above (the
scan state machine `0x282b530` on the porter's state object `S = *(entity+0x54c8)`, the pulse counter `S+0x4874`, live
since 2026-11-15). Nothing here has been read or called in a running game yet unless it says so. The mod's use of it is
`mod/groupscan.h`.

**How a scan starts.** The script export `DSPlayerSystem_sExportedActivateOdradek` (`0x26e64c0`) sets bit 0 of
`S+0x4c7f` as a request; the key's path ends in the same state machine (states 0, 2, 3 charging, 4 fired, 5). When it
leaves state 3 (`0x282bdf2`..) it fires: the origin is the porter's transform (`*(S+0x58)+0xc8`, 3 doubles and the
rotation) **unless bit 6 of `S+0x4c7c` is set**, when it is the transform stored at `S+0x4890` (position 3 doubles,
then 0x24 bytes). `0x27e7d00(S, bool on, const transform*)` sets that bit and copies the transform; its two callers
(`0x28a2736` on, `0x28a2f74` off) belong to a component near the cart code (`0x2cb2800` is called just before); what
it is is **unknown**. So a scan at another place is, statically, the porter's own scan with this override: request
bit plus override. **Not tried**: it would also run the porter's own animation, battery cost and wave, and reveal what
is near that place *in this game* (see below for what that means for BTs).

**What a pulse does** (`0x282be1a`..`0x282c6fa`, in order):
- writes the origin to the player system `P = *(image+0x7be7980)`: `P+0x205d8` (3 doubles), `P+0x205f8 = 2.356` (an
  angle, 135 degrees), `P+0x205f4` (a float from `0x25e48d0`), and increments `P+0x205d4` (a second scan counter);
  `0x2849960(pos)` is the visibility test every reveal below uses (position against `P+0x205d8`, `+0x205f4`, `+0x205f8`:
  a cone in the emit direction `S+0x4880`/`+0x4884`); the road manager (`0x349f222`..`0x34a5308`) reads the same fields;
- clears byte `+0x2d` on every entry of the porter's **reaction-point list** (count `S+0x48d0`, entries `S+0x48d8`, 0x40
  bytes each; below);
- copies two lists into the state: **MULE camp points** from the MULE manager `*(image+0x7bf09d8)`
  (`0x2afabe0`: for every camp actor id at `+0xd8`/`+0xe0`, the camp actor's `+0x120` points, 24-byte positions at
  `+0x128`, 16-byte UUIDs at `+0x118`) into `S+0x4ab8` (count) / `S+0x4ac0` (0x30-byte entries: position, UUID, a
  done byte `+0x28`); and **objects with an entity** from the manager `*(image+0x7bf29b8)` (`0x2b7e7d0`: every pointer
  of its list `+0xb0`/`+0xb8` but the porter's; a manager used by the MULE, BT and vehicle code; what it holds exactly
  is **unknown**) as references into `S+0x4ac8` (count) / `S+0x4ad0` (0x20-byte entries, done byte `+0x18`);
- counts the pulse (`S+0x4874`), sets `S+0x4868 = 0.8`, state 4, and writes the render variables named above and the
  scanner's range: `*(scanner+0x2ac)` to `P+0x205f0` and to `*(0x2f40090())+0x5fd0`; with no scanner `P+0x205f0 = 0`
  and `OdradekSensorLastIndexValid = false`;
- fills a 0x48-byte block of a render object found through `0x141a8f4e0(*(image+0x578c120), type 0x48779a0)`
  (`+0xe0`: origin, range, the emit direction, two flags 0x101): the drawn wave, **inferred**.

**What the wave reveals** (`0x27cf2e5`..`0x27cf735`, each frame while the wave's radius `S+0x485c` grows):
- **BTs**: the gazer manager `*(image+0x7bebec0)` is asked for the ids within the radius (`0x299d6f0`, flags 0x80000);
  for each id that passes `0x2849960` and is not in the reaction-point list yet, a `MsgDsNotify` (vtable `0x3d603f0`,
  event hash `0x32c2a99d`) goes to the actor through the actor manager (`0x22fb870(*(image+0x7bbb8c0), id, &msg)`) and
  `0x278aeb0(S, 0, id, ...)` adds or refreshes its reaction point. An entry: `+0` the game actor id, `+0x8` byte,
  `+0xc` / `+0x10` floats (durations, **inferred**), `+0x14` byte set for a script point (`AddOdradekReactionPoint`)
  rather than an actor, `+0x18` the script point's id, `+0x20` an entity pointer, `+0x28` u32 the pulse count when it
  was last refreshed (`S+0x4874`), `+0x2c` byte, `+0x2d` byte "reached by this pulse" (the scan path passes 1).
  **This is what the mod reads**: entries with `+0x14 == 0`, `+0x2d == 1` and `+0x28 ==` the pulse are the BTs the
  pulse revealed; their actor ids give the gazer actor and its locator UUID (the gazer unit, "BTs: the gazer and
  catcher managers"), which is the same in every game (live 2026-11-12).
- **MULE camp points**: when reached and visible, `0x2af15e0(MULE manager, &uuid)` (each camp actor's `0x2b37660`), and
  the entry's done byte is set. What a point is (a post, a sensor pole) is **unknown**.
- **Objects with an entity**: when reached and visible, a `MsgDsNotify` with hash `0x1bd2ebe2` goes to the entity
  (`0x235c990(entity, &msg, 1)`); its effect is **unknown** (an outline, inferred).
- **Cargo**: no cargo list is touched by the pulse or the wave. The scanner settings `DSPlayerOdradekConfig.BaggageSensor*`
  (detect, search and spread ranges, `BaggageSensorDisplayMarkTime`, `...DisplayOutlineTime`) are data, not in the
  executable; a per-object effect that remembers the scan count `P+0x205d4` exists (`0x2747160`: record `+0x34`, a
  0.3 s fade, a marker id `0x1a000 | (index & 0x1fff)` given to `*(image+0x7bf9a30)` through `0x2e2dc60`), and is
  **inferred** to be how cargo shows its scan mark. So which cargo a scan marked is **not read**: the mod sends the
  cargo lying in the world (`mod/cargo.h`, location 1) within the scanner's range of the origin instead.
- **Terrain colours**: drawn by the renderer from the render variables and the block above; replaying them is the
  partner path's `pulse` experiment (writing the variables at another place), not tried live for what it shows.

**Showing a scan from code, statically:** the BT reveal for a given gazer is two calls on the game thread (the
`MsgDsNotify` 0x32c2a99d to the actor, and `0x278aeb0` on the porter's state with the scan's arguments: `rdx = 0`,
`r8d =` id, `xmm3 =` a float from `*(arg)+0x3320`, then on the stack a float, 1, 1, 0, 0, 0, 0 and a pointer); its
arguments are only partly read and nothing was called, so **the mod does not call it**: it shows the others' BTs and
cargo as HUD marks (`hudmarkers.h`, the pings' set) for 20 s, a BT at the place of the same BT (locator UUID) in this
game when it is loaded. **Live experiment to settle it** (one copy in a BT area, timefall, BTs revealed by a scan of
its own first): read the reaction-point list after the porter's own scan (lab: nothing yet; the mod's log lines below
give the ids), then, for one gazer id not in the list, call `0x22fb870(actor manager, id, &MsgDsNotify{hash
0x32c2a99d, +0x18 = 1})` alone and watch whether that BT is drawn; then `0x278aeb0` alone with the arguments above;
compare the entry written with one the game wrote.

## Vehicles left by other players: the game's online-vehicle request

**Evidence:** Static only, nothing called (2026-11-20).

Build 13300582 (hash above), read-only, RVAs. Used by `parked.h` (`parked_vehicles`). Confidence: the call sites,
layouts and flag writes below are read from the instructions; what a flag *means* is marked as inference.

**The online path.** `0x34b4660` (called from `0x34b937d` and `0x34b9467`, both in `0x34b8f60`) makes a vehicle the
online layer handed the game. It turns the served place into game units (`l[i] / 10^exp`, as for structures), takes a
free `DSNetVehicleInfo` from its manager's list (`+0xa0`, count `+0xa8`), gets the vehicle unit with
`0x2f6c840(*0x7bfecc0, type)`, builds a request on its stack and queues it with `0x2f654e0(unit, &request)`
(`0x34b4fcd`); the flags are `(old & 0xfffffc0e) | (variant & 0x3f) << 4 | 0xc0a` (`0x34b4fa1..0x34b4fbd`), the paint word
from the object's vehicle block (`vi`, `+0x3c` of `+0xe8`). The parking take-out (`0x2f830a0`, "Actual parking
take-out" above) queues the same request with other flags.

| Request (0x68 bytes) | Meaning (both builders) |
|---|---|
| `+0x00` | world transform: 3 doubles, 9 floats (row-major), 0x3c bytes |
| `+0x40` | engine string: the online object's id (parking: the record's name); empty is the static empty string `0x4562cb0` |
| `+0x48` | parking controller (`+8` of it); 0 online |
| `+0x50` | user handle (dword into the registry `*0x7c1d780`; `0x19566d0` makes 0, `0x34ac430` copies, `0x34abff0` frees); 0 = none |
| `+0x54` | paint word |
| `+0x58`, `+0x5c`, `+0x5e` | parking only: a stored vehicle's state (applied for source 0 by `0x2f82910`) |
| `+0x60` | flags: bits 0-1 source (online 2), bit 2 the player's vehicle list (parking: `R9B`), bit 3, bits 4-9 variant, bits 10, 11 (online), 12-14 |

**The queue** `0x2f654e0(unit, request)` takes the unit's lock (`+0x3e0`), refuses silently when four wait (`+0x3f8`,
entries at `+0x240`, 0x68 each), refuses variants the unit type does not have (unit virtual `+0x150`: variant 3 and 7
only on type 3, 4, 5, 6 only on type 2), refuses during some story states (`0x262a860(*0x7be6318)` 500, 510, 520, 1100,
1200, 1400; and 200 within a distance of a fixed place), and with bit 11 set asks `0x2af5140(*0x7bf09d8, request, 0)`
(the MULE manager, "Enemies" above; inference: no online vehicle inside a camp); these last two report the request's id
to `*0x7c18670` virtual `+0x40` before refusing (`0x2f65651`). Nothing is returned: the caller learns of the vehicle
only by finding it.

**Making it.** The unit's update (`0x2f98520` -> `0x2f98f40`) takes a free actor of the unit (`+0x48` array, `+0x40`
count; free: `+0x20` 0 and not `+0x19e` bit 3; with none free, `0x2f7db10` picks one to recycle and `0x2f69a70` releases
it), copies the request's source bits into actor `+0x198` bits 11-12 and its variant into bits 22-27, the paint to
`+0x1a2`, calls the actor's spawn (virtual `+0xb8`) and then the unit's `+0x100`. Then: the id string to `+0x1b8`
(`0x2f9953e`), the user handle to `+0x1c0` (source 1 makes a fresh one with `0x34abdb0`), the parking controller to
`+0x148`; source 0 only: `0x2f82910` with the stored state; flag bit 2: `0x2f5ab00(0x2fa8030(), actor)` and `+0x19d`
bit `0x40`; bit 3: `+0x19c` bit `0x20`; bit 10: `+0x19d` bit 4. The entity the actor makes is an ordinary vehicle
(`0x2f68b70`: the unit's virtual `+0xc0` creates it, `0x2f6905a` links entity `+0x8a8` = actor, entity `+0x898` =
actor `+0xb0`), not the pooled display vehicle ("The partner's vehicle"), so it has its physics (inference from the
path; to be seen live). The actor's entity reference is `+0x68` and points at the entity's `+0x20` (`0x2f69aa9`).

**Releasing it.** `0x2f69a70(actor)`: despawns the entity (`0x22f6ec0` when `+0x24` is not 0), takes the actor out of
the manager's `+0x58` lists (`0x2f5a1d0`, `0x2f5a180`), frees its state (`+0x140`), clears the source bits, the id,
the handle and the paint. The unit's update calls it to recycle an actor.

**Driving it** (`0x2f7c4c0`, the driver registration that writes `+0x63c`): an actor of source 0, 1 or 2 not yet listed
goes into the manager's `+0x58` list (`0x2f52740`, `0x2f7c5f3`), and the actor gets `+0x198` bit 31 (`0x2f7c729`);
`*0x7bfecc0 +0x190` is the vehicle driven.

**The save.** `0x2fa6bc0` writes at most 100 vehicle records; before each it asks `0x2f70020(actor)`: a live actor
(`+0x20`, not `+0x19e` bit 3) of source 0, 1 or 3 is always written; one of source 2 (online) only when its bit 31 is
set (driven by this porter), when its state `+0x140` has `+0xc` above 0, or when it stands within 150 m of the porter
(`0x3bd83d8` = 22500 = 150²). The record (`0x2f7cf20`) keeps the source at `+0x3e` and the variant at `+0x3f`.
**So the game itself keeps an online vehicle in the player's save once he drove it, or when it stands near him at a
save**, marked as online (source 2), not as one he built or took out of a garage. Whether the record keeps the id
string, and what a load makes of a source-2 record, is not known.

Also seen: `0x2f742f0` (an entity below a height) reports a source-2 vehicle's id to `*0x7c18670` virtual `+0x40` and
sets entity `+0x560` bit 24 (inference: an online vehicle lost); the parking record word keeps the source in bits 4-5
(`0x2f7fe60`).

**What the mod relies on** (`parked.cpp`, each checked against the pinned bytes before use): `0x2f654e0` (first 10
bytes and the `+0x150` call at `+0x16`), `0x2f69a70`, the string routines `0x190aa00`/`0x190ad20`, the unit table
`*0x7bfecc0 +0x28 + 8 * type` with the unit vtables (`0x3e261c0` bike, `0x3e26b98` truck), the vehicle vtables, and the
actor fields above. The request is the online path's: source 2, flags `0xc0a | variant << 4`, the server's id (`y` and
12 letters, never a letter of the game's online kinds) as the id string, no user handle, no parking controller.

Still unknown, for the live check: that the request makes a drivable vehicle where it was asked (and how long the
unit's update takes); whether the game offers "Use" on it; its battery and damage (the online path sets none: the
actor's defaults); whether `*0x7c18670` virtual `+0x40` or anything else does something visible with an id the online
layer does not know (the queue's story-state refusal, a lost vehicle); what `0x34b2db0` adds for the game's own online
vehicles (the mod does not call it: the `DSNetVehicleInfo` stays unused); whether a save keeps the copy's id; how many
free actors a unit has.

## Deliveries made together

**Evidence:** Static, 2026-11-21, read-only executable; nothing called.

What the mod needs to see that this porter completed an order, and what the delivery carried (`together.h`). Method: the
script bindings' names (`DSMissionInfo_*`) are registered by `0x3327...` with a `lea rax,[function]` just before the
`lea r8,[name]` of each registration call (`0x332b8a0`); the functions are tiny readers of the order record.

- **The record is `DSMissionInfo`.** `DSMissionInfo_GetMissionId` is `0x1926c20`: `mov rax,[rcx+0x38]; ret`, the mission
  id of the 0xa0-byte static order record ("Orders: the mission system", above). The other bindings take the same
  record.
- **The moment it completes.** A hand-in at a terminal ends in the success request (`0x33b82d0`), and the mission
  system's next update runs the reward (`0x3348f70`; "Delivery rewards", above). What a reader of the records sees
  then (live 2026-11-12, a success by request): state `+0x2c` 4 (in progress) -> 16 (success), result `+0x2a` 2 -> 4,
  no instance at `+0x08`. The mod treats a standard order (resource `+0x46` 2 or 3) seen in progress at one look and
  success or result 4 at the next as completed here; an order the mod itself completed by request (a party's success,
  `group_orders`) is excluded by the mod, not by the game.
- **Premium.** `DSMissionInfo_IsPremium` is `0x335e7d0`: `mov eax,[rcx+0x30]; shr eax,9; and al,1`: bit 9 of the
  record's flags. This is the bit the start request's first flag sets (`0x33b80a0(S, id, a, b)`: `a` sets bit 9 and
  clears bit 10, above), so a premium order is a standard order started with that flag. The script's debug start
  `DEBUG_RequestDSMissionStartPremium` is registered at `0x336375f`. Whether the bit stays set after the success is
  unknown: the mod reads it while the order is under way.
- **The order number shown to the player**: the resource's `+0x40` (above). Its width is not read from code; the mod
  reads two bytes (numbers seen live are below 1000).
- **Cases.** `DSMissionInfo_GetDeliveryCount` is `0x335e5f0` -> `0x333ce40`: it looks the mission id up in a table at
  `*(image+0x7c0aff0)+0x816f8` (`0x2f28680(table, id, &entry)`) and returns the entry's byte `+0x24`. Note the global
  is `0x7c0aff0`, eight bytes before the mission system's `0x7c0aff8`; which object it is was not followed.
  `DSMissionInfo_GetDeliveryMaxCount` (`0x335e600` -> `0x333cf60`) takes `resource+0x20` (with resource `+0x74` bit 9)
  or, for category 5, a virtual `+0x130` and its `+0xe4`. The mod does not use either: it counts the order's rows in
  the unit table (`S+0x18`, read live) while the order is under way, because the rows of a completed order may be gone.
- **Where it is handed in.** `DSMissionInfo_GetGoalDeliveryPointPosition` is `0x335e630` -> `0x333d700`: the resource's
  virtual `+0xd0` gives the goal delivery point, whose virtual `+0x80` gives its position (24 bytes copied: three
  doubles). Not used: the porter's own place at the look that sees the success stands for the terminal.
- **Grade.** Not found: `DSMissionInfo_GetEvaluationType` (`0x333d650`) returns `*(resource+0x20)+0x20`, a type and
  not the grade a delivery earned; the evaluation's result lives with the reward routine `0x3348f70` and was not
  followed. The mod says no grade.
- **Never written.** The helper's own order stats are not touched: no order record of his is changed, no story order is
  completed and no fake order made. His likes come through his game's own like history (`getLikeHistory`, the
  server's entries of type `together`).

Unknown until a live run: that the state and result read as above for a hand-in at a terminal (they were read for a
success by request), the bit 9 of a premium order while it is under way, the number's width, and whether the game
counts or shows a like-history entry whose object id is not an object of the world (the server names the credit
there).

## Watching another player

**Evidence:** Static, 2026-11-21, nothing called.

Build 13300582, read from the executable only; no address here has been read or called in a running game. The question:
can the camera follow another player's body (the mod's own Sam, `others.h`) instead of the porter, the way a spectator
camera in other co-op games does? Answer from static research: **not safely**. The mod's `group_roster` therefore marks
the watched player (row, name tag, HUD marker, a "Watching Bea: 320 m north-east" line, `roster.h`) and leaves the
camera with the porter. Its key is O, not the standard's Tab: Tab opens the cuff links (see "Keys" above), and [ and ]
and PgUp/PgDn are not among the bound keys recorded there. Eight-row pages avoid putting all 32 rows
on the common caption at once; readability at 1280x720 remains a live check.

- **The camera's script exports** (`DSCameraInterface`, registered in `0x266b1c1..0x266b40a`: `lea r8, name` /
  `lea rdx, short name` / `[rsp+0x20] = implementation`). Every one works on one global request block
  C = `*(image+0x7be7998)`, never on an entity:

  | Export (short name) | Implementation | What it does |
  |---|---|---|
  | `SetCameraRotationHeading(deg, f)` | `0x26e60d0` | `C+0x200 = deg * pi/180`, `C+0x204 = f`, sets bit `0x40` of `C+0x29d` (inferred: a request the camera takes later; the reader was not traced) |
  | `SetCameraRotationPitch(deg, f)` | `0x26e6100` | `C+0x1f8 = deg * pi/180`, `C+0x1fc = f`, bit `0x20` of `C+0x29d` |
  | `GetCameraPosition` / `GetCameraRotation` | `0x26e5fb0` / `0x26e5fc0` (jumps to `0x26e8f80` / `0x26e9020`) | read the active camera through `*(image+0x7bc7568)` (`0x23c5060`, then `+0xd0`) |
  | `RequestTargetConstrainCamera(...)` | `0x26e6050` (→ `0x26ea1d0`) | under the lock at `C+0x2a0` (`0x1a03f20`) copies two 16-byte vectors, floats and five bools, and a `WorldPosition` (16 bytes + a double at `+0x10`) into `C+0x40..`: the porter's camera made to keep a **world position** in view |
  | `RequestShowdownCamera` / `StopShowdownCamera` | `0x26e6040` (→ `0x26ea050`) / `0x26e6190` | the boss "showdown" framing (not followed further) |
  | `RequestForceRadioCallCamera` | `0x26e6020` | sets bit `0x04` of `C+0x29d` |
  | `SetEnableForceSubjectiveCameraMode(bool, f)` / `IsForceSubjectiveCamera` | `0x26e6130` / `0x26e5fd0` | bit 7 of `C+0x29c`, `C+0x208 = f`; first person |
  | `Set/ResetAroundCameraCollisionTriggerType`, `SetStock` | `0x26e60b0` / `0x26e6090`, `0x26e6160` | `C+0x1e4` (reset: `0x13`); `C+0x20c` (only 1.0 or -1.0) |

  None takes an entity to follow; the heading, pitch and target-constrain requests turn the porter's own camera, which
  stays at the porter. `CameraNodeGraphBindings::sExportedAdd/RemoveCameraModifier` (name strings at RVA `0x3f1ed90`, `0x3f1ede0`)
  add modifiers to the same camera.
- **The follow camera** is a component of the porter: `ThirdPersonPlayerCameraComponent` (name string `0x3f2a7b0`; exports `GetCurrCameraMode`,
  `GetPrevCameraMode`, `ECameraFollowMode`, `CameraFollowResource`, `CameraModeSelector`), and the porter's child
  `CameraEntity` (vtable `0x3d198e8`, see "the entity tree" above: porter `DSPlayerEntity` → `CameraEntity`). Following
  another body would mean re-parenting that entity or retargeting the component's subject, which other systems (input
  relative to the camera, streaming around the camera and porter, the HUD) also read. Nothing static shows a supported
  way, so the mod does not try.
- **Photo mode** has its own camera collision component (`DSPhotoModeCameraCollisionComponent`, string `0x3de8f58`); in the
  game its camera stays within a short distance of the porter (a player's observation, not read from the code).

The live experiment, if a camera turn is wanted later (lab only, one copy, Episode 3 baseline, the porter standing
still, another body 20-50 m away): call `SetCameraRotationHeading(deg, f)` on the game thread with the heading from
the porter to the body (`atan2(east, north)` in degrees) and `f` 0, then 0.5, then 1; read `GetCameraRotation` before
and on the next three frames, and take a screenshot each time. Note whether the camera turns at once or eases (what
`f` means), whether it springs back when the mouse moves, and whether `C+0x29d` bit `0x40` clears after one frame (a
one-shot request) or stays. Then the same with `SetCameraRotationPitch`. Only if all of that is clean would the watch
turn the camera towards the watched player while the list is held.
## Delivery board metadata

**Evidence:** Static only (2026-11-21).

Read-only evidence in build 13300582; nothing in this section was run in a game. The board uses the same static mission
array and 0xa0-byte records as `orders.cpp` (section "Orders"). State 4 means active. Resource `+40` is DisplayNo;
`+46` is the category detail. The script registration at `0x33278e9..0x3327911` binds `DSMissionInfo_IsPremium` to
`0x335e7d0`, which returns bit 9 of the record's `u32 +30`. Thus premium status is a direct read, not a guess from cargo.

Reflected resource layouts:

- `DSDeliveryMissionResource` and `DSCollectMissionResource` both have DeliveryPoints `Array<Ref<DSDeliveryPointInfoResource>>` at
  `+c0`. Arrays use count i32 at +0 and data pointer at +8. A delivery point has DSArea u16 at `+68` and
  DeliveryPointLocatorId i32 at `+70`. These give a destination ID/area; resolving localized facility names is unknown.
- Delivery BaggageResources at `+d0` is an array of refs to `DSMissionBaggageResource`; collection BaggageInfos at `+d0`
  is an array of 0x48-byte `DSMissionAppearPosInfo`, with BaggageResource at `+28`.
- `DSMissionBaggageResource` (descriptor `0x4dd6090`) has BaggageListItem ref at `+20`. `DSGameBaggageListItem` has
  TypeOfVolume u8 at `+3e` (enum descriptor `0x4de8c50`, values table `0x3ed63f0`: 0 S, 1 M, 2 L, 3 LL, 4 Human),
  and Weight float at `+50`. The board reports volume classes and total resource count, not remaining cargo on the body.
- The final or predicted premium grade of an active order is unknown; a previous completion's rank must not be presented
  as this delivery's grade. Other resource categories are listed with metadata unknown rather than read as a delivery.

The reader bounds counts, preserves 64-bit mission IDs as hex strings, returns no snapshot on an unreadable mission table
and returns an empty snapshot only when the table was read and there are no active orders. Fake-memory fixtures exercise
these offsets; the mapping from category 2/3 to these reflected resources and terminal IDs/classes must still be compared
with the live order menu on the supported build.
## Player colour rendering limits

**Evidence:** Source and static-record review.

Reviewed the established hologram-name, info-log, device-map and HUD-marker
contracts above against their current adapters. This review did not examine a
new binary or run a game.

- The hologram record is 0x30 bytes, position +0, native string +0x10,
  presentation mode +0x18 and provider id +0x1c. No RGB field or validated
  per-record tint setter is established by the existing static record. The
  optional `nametag::Api::tint` is deliberately not bound to a guessed offset.
- Info-log entries have a **palette index byte**, not RGB, at +0x15 in the
  queued entry. Its index-to-colour mapping and a per-name colour-span contract
  are unknown. Passing an RGB byte to it would not implement this palette.
- The established device-map item +0x3c is **alpha**, not tint. The HUD icon
  resource and texture setter are shared with stock markers. No per-item RGB
  setter is established; the mod leaves map/HUD icons unchanged.
- The common dialogue currently accepts one native string and button strings;
  per-name RGB spans are metadata only until a native implementation is found.

Unknown: supported rich-text colour syntax, a safe UI-phase tint setter, native
outlines/shadows for light scenes, colour changes while a label stays selected,
and colour propagation across linked servers. No speculative markup or memory
writes were added. The palette's black/white contrast is tested numerically;
actual scene readability still needs live checks after native rendering exists.
## Markers on a player who is down or caught

**Evidence:** Static, 2026-11-21, nothing called.

The HUD icon resource `DSUIMarkerHUDIconResource` (reflected members read from the pinned executable, offsets from the
object): kind `k` has its item at `+0x20+8*k` (as "HUD markers: the icon a slot shows" above). Among them, `+0x4b8`
MuleDeadIcon (kind `0x93`), `+0x4c0` MuleSleepingIcon (`0x94`), **`+0x4c8` MuleFaintIcon (`0x95`)**, **`+0x4d0`
MuleRestrainedIcon (`0x96`)**, `+0x4d8` MuleCDTIcon (`0x97`), `+0x4e0` MuleLastKnownIcon (`0x98`), `+0x610`
LifeGaugeIcon (`0xbe`). Kinds `0x95` and `0x96` are outside the scale alias table (`0x3089bf8`, kinds 9..`0x2d`), so a
slot restyled with either reads its own item only.

What the mod does (`groupsignals.h` `helpMarks`, `hudmarkers.h` `attachHelp`): each other player shown within 300 m
whose presence says Down (else Caught) gets a record of kind `0x98` (any distance, pinned to the screen's edge) at his
place, as a third set on the HUD markers' hook, id tag `0x4844` (down) or `0x4843` (caught); the hook restyles those
slots with `0x95` or `0x96`'s textures through the game's own assignment `0x3091090`, as it does for the far players'
icon source, whatever that source is. A state change is a new id, so the game reassigns the slot and the mod restyles it
with the new state's icon; the record is gone the tick the flag is. Unknown until live: what MuleFaintIcon and
MuleRestrainedIcon look like and whether their textures are loaded outside a MULE camp (the restyle leaves the slot with
`0x98`'s icon when the item or its textures are missing).

## Where the player looks

**Evidence:** Static, 2026-11-21, nothing called.

The marker HUD's update `0x3096960` (`r12` = the logic `L`, `mov r12,rcx` at `0x3096989`) projects each record with
`0x329dd60(out, *(L+0x18), point)` (`0x3096dcf` loads the menu from `L+0x18`). The projector's first call is
`0x3703ab0(menu, &camera)` (its only caller, `0x329dd98`): `camera = *(*(*(menu+8)+0xd0)+0x20)` (each tested for null,
false then), whose virtual `+0x98` returns a world transform; `0x3703ab0` copies its place (3 x f64, game axes) to `+0`,
its 3 x 3 rotation (f32) to `+0x18`, and the camera's `+0x40..+0x58` (near 1.0, far 8192 and the lens, from the defaults
`0x1932850` sets) to the same offsets, and returns true. `0x1e06150` then builds the view and projection from that block
(`0x19378d0`, `0x1938320`). So the HUD's own camera is readable with the HUD's own call in the HUD's own job. Which
rotation row is the view direction was not worked out from `0x19378d0`; the mod does not assume it (below).

No ray cast or terrain-height query was found in the records above, and none was looked for further: an aimed ping uses
the porter's ground height.

What the mod does (`grouppings.h` `PingPress`, `aim`; `hudmarkers.h` `wantCamera`, `camera`): while the ping key is held,
the HUD hook calls `0x3703ab0(*(L+0x18), buffer)` once a frame before the game's own projection (bytes checked at install;
without them the HUD works and an aimed ping is sent where the porter stands) and publishes place and rotation. At 0.5 s
the mod takes the row, of either sign, that points most nearly from the camera at the porter (a third-person camera looks
at him; within 45 degrees, else no aim), follows it to the plane of the porter's feet, and sends the ping there; when the
ray points level or up, or lands beyond 290 m (the server takes a ping's place within 300 m of where it has the sender),
the place is 290 m along the ray's heading at his height. The log names the row used (`camera row N`): a live run shows
which row the game uses.

## Handing equipment over

**Evidence:** Static, 2026-11-21, nothing called.

Reflected enums (descriptor `-1`, kind 3, u16 count at `+8`, values at `+0x18`, 0x28 bytes each):
- `EDSBaggage2Category` (`0x4c31608`): 0 Private, 1 SamMission, 2 SimpleMission, 3 OnlineMission, 4 Mule,
  5 FriendlyMule, 6 Discarded, 7 DynamicOffline, 8 BossBattle, 9 BossBattle640, 10 DynamicOffline640, 11 Reward,
  12 EnemyDeadbody, 13 OnlineTrash, 14 Cart, 15 DummyBaggage, 16 SpawnFromMule, 17 HalfLifeCube, 18 FiringRange. The
  record byte `+20` the mod calls the kind fits this: 7 on crates `CreateBaggage` makes, 0 on the porter's equipped gear
  (live 2026-11-07); read as the category from now on (not confirmed by a write).
- `EDSBaggage2Type` (`0x4c31508`): 0 Normal, 1 MainWeapon, 2 SubWeapon, 3 Item, 4 Cart, 5 Body.
- `EDSGameBaggageListItem_BaggageCaseType` (`0x4de8a60`): 0 Normal, 1 LiquidOnly, **2 Weapon**, 3 Item, 4 Equipment,
  5 BBPod, 6 BodyBag, 7 Dummy, 8 Handcuffs, 9 Material, 10 Cart, **11 ConstractionMachine** (the PCC), **12 Ladder**,
  13 Delicate, **14 Rope**, 15 Vehicle, 16 LivingThing, 17 SmallDelicate, 18 ToxicGas.
- `EDSGameBaggageListItem_ContentsType` (`0x4de8bd0`): 0 Commodity, 1 Weapon, 2 Equipment, 3 Special, 4 RawMaterial.
- `EDSGameBaggageListItem_BaggageAttribute` (`0x4de8a20`): 0 Locked, 1 Personal, 2 Dummy, 3 Discarded, 4 DummyBaggage,
  5 NonBaggage.

`DSGameBaggageListItem` (0x70 bytes; the record's `+28`): `+0x3a` AttributeOfBaggage, **`+0x3b` TypeOfCase**, `+0x3c`
TypeOfContentsDamage, `+0x3d` TypeOfContents, `+0x3e` TypeOfVolume, `+0x40` Contents, `+0x48` Amount, `+0x4c` SubAmount,
`+0x50` Weight, `+0x54`/`+0x58` durability of contents and case, `+0x5c`/`+0x60` their initial values, `+0x64` MissionId,
`+0x68` Rarity.

The taker's side makes the item the way an ordinary case is made: `CreateBaggage` (`0x2cd6b20`) queues a kind-4 request
(item hash at `+4`, transform) on the manager; the queue loop (`0x2c95540`) builds a creation block with the hash at
`+0x48` and calls `0x2c470e0`, which tests only that the hash is not -1 and a manager flag, copies the block into a new
record (`0x2c207f0`, a plain copy, no list-item read), takes a slot (`0x2c4dde0`) and inserts it (`0x2c2ac30`). Nothing on
that path reads the item's case or contents type, so a weapon's, a PCC's, a ladder's or an anchor's hash is made like a
crate's (statically; the record's category and what the game draws for it are for a live run). The giver's side is the
ordinary `DeleteBaggage` on the record offered (location byte 2 is accepted, above).

What the mod does (`handover.h`): besides ordinary cargo (kind 7), the porter's own gear (kind 0) whose case type is
Weapon, ConstractionMachine, Ladder or Rope may be handed over, only from a cargo slot the carrier chain names that is not a
hand (slots 1..5, 8, 9: back, arms, waist, carriers; a weapon in slots 10..12, the weapon slots, is not cargo); only that
record is taken out (after a restart of the giver's mod the record is not known, and the hand-over ends with the gear kept).
Refused, with the existing refusal line: Item (3) and Equipment (4) case types and any other gear (boots, suits, gloves,
masks are worn; an item's or equipment's use after a remake is not known), gear in a hand, gear when the carrier chain is
not readable, an order's case. What the taker gets is a new item of that kind with the list's initial values (durability,
ammunition): the giver's wear and remaining ammunition do not travel. Unknown until live: whether a weapon or a PCC made
by `CreateBaggage` is usable when picked up, whether the game counts a Private record taken out by `DeleteBaggage` as
lost equipment anywhere, and the category the made record gets.

## Story bosses in group play

**Evidence:** Static synthesis, 2026-11-21.

RVAs of build 13300582, synthesized from the verified records in this file (no `ds.exe` binary was mounted in the
game-free worker sandbox, so no new disassembly was run). The mod: `storyboss.h` / `storyboss.cpp` (`group_bosses`).

- **How the game flags a story boss fight (established / inferred).**
  - Game-state object `G = *(image+0x7bf6e88)` (vtable `image+0x3dfedb0`, current frame 64-bit word at `G+0x8`,
    requested at `G+0x10`; "Which screen is up"):
    - **Established:** bit 15 (`0x8000`) is `BossBattle` (`EDSGameStateForScript::BossBattle`); bit 16 (`0x10000`) is
      `AfterBeatBoss`. Neither bit is in `StoppingMask` (`0x184f407fe47f7f`), so normal gameplay presence and other
      players' bodies remain active during a story boss fight.
    - **Established (replay exclusion):** private-room Boss Battle replays also set `BossBattle` while fact 12
      (`0x33acd40(*(image+0x7c0aff8), 12)`) is 1 ("Boss replays"). Campaign story bosses have `BossBattle == 1` and
      fact 12 `== 0`.
    - **Inferred (human boss and arena bits):** bit 32 `WW1`, bit 33 `M650Beach`, bit 34 `HiggsFistfight` (script-settable
      via `0x2dd3b80`), bit 51 `MemoriesOfCliff` (script-settable), bit 58 `AfterBeatBossForTimer`.
- **BT story bosses — catcher, whale and titan fights in tar (established, read and write confirmed live).**
  - Catcher manager `C = *(image+0x7bee060)` ("Catcher life", "BTs: the gazer and catcher managers"):
    - Records at `C+0x88` (count) / `C+0x90` (pointer), stride `0x110`: `+0x0` weak entity (`entity = weak - 0x20`),
      `+0x20` actor id, `+0x28` catcher type (`0` octopus, `1` quad, `2` whale, `3` titan, `4` ghost), `+0xf0` inactive
      byte (`0` = active), `+0xf4` life in percent.
    - Catcher base component (vtable `image+0x3daf340`, found in `entity+0x90` / `entity+0x98`, verified by `+0x48 == entity`
      and `+0x58 == actor id`): `+0x138` full life (100), `+0x13c` current life (percent, read and write confirmed live),
      `+0x140` bar life. Death fires only inside the hit handler when life transitions to zero and exits if already zero;
      so the mod clamps all writes to `Floor = 0.05` percent (never writes `<= 0`).
    - Entity world position at `entity+0xc8` (3 doubles in game axes `(x, y, z-up)`, converted to core axes `(x, z, y)`)
      supplies distance from each porter to the boss for nearest-player ownership and hand-off.
    - Any catcher type outside `0..4` is refused safely.
- **Human story bosses — Higgs and Cliff (inferred / unknown).**
  - **Inferred (from "Boss replays"):** generic entity health uses `Entity_ExportedGetHealth` (`entity->vtable[0x78]`),
    `Entity_ExportedGetMaxHealth` (`entity->vtable[0x80]`), and `Entity_ExportedSetHealth` (`0x2361d10` -> `0x23ec3f0`),
    which accesses the destructibility component `D = *(entity+0xc0)` and writes damage `D+0x68 = full + D+0x6c - health`
    where `full = *(*(D+0x30)+0x24)`, then calls `0x23ec970`. Also noted elsewhere in this file: HUD marker
    `BossCliffIcon` (`+0x5c0`), MULE AI domain symbols `..._by_cliff_order`, and animation bool `Is_HiggsPhase`.
  - **Unknown (not guessed; refused by default in `storyboss.cpp`; experimental readers below):**
    1. Where Higgs's and Cliff's live entities are enumerated (their GameActor unit vtable(s) under `*(image+0x7bbb8c0)`
       or a dedicated boss manager global — only MULE `0x3db71b8`, camp `0x3dbe8d0`, Gazer `0x3da58a8`, Catcher
       `0x3daf530`, and Jellyfish `0x3da81d8` are mapped so far).
    2. Whether Higgs/Cliff health uses `entity+0xc0` directly and whether writing `D+0x68` or calling `0x2361d10` safely
       triggers phase transitions and defeat cutscenes without an unkillable-on-zero bug.
    3. Where boss stagger / guard / poise gauges live (for both BT bosses and human bosses).
  - **Diagnostic hook for the next live run:** when `group_bosses` refuses an unrecognised or human `BossBattle` state,
    it logs `STORYBOSS refused safely: ...` together with a one-shot dump of active GameActor manager units
    (`vtable-base:count`), complementing `bosslife 1`.

### Human story boss readers

**Evidence:** Game-free implementation, 2026-11-22.

**UNVERIFIED for Higgs and Cliff.** No new disassembly or game run was performed. (Superseded by "Titan and Higgs
health" and "Cliff health" below: both keep their life on their actors, the unit RVAs are known, and the
destructibility candidate read 0 on every boss, so the mod no longer uses it.) `storyboss.cpp` now implements a
single-part human reader and a guarded damage-field writer using the existing generic actor and destructibility
notes above. `group_boss_higgs` and `group_boss_cliff` default to false; the original refusal remains while off.
Both require `group_bosses`. An accepted human replay also requires `group_boss_replays` and a human arena flag
(`HiggsFistfight`/`M650Beach` for Higgs, `MemoriesOfCliff`/`WW1` for Cliff), even if `BossBattle` is absent.

Named constants in `storyboss.h::human` (all numeric values below require confirmation **on the human bosses**):

| Constant | Candidate value / interpretation | Evidence already in this file |
|---|---|---|
| `ActorManager`, `ManagerCount`, `ManagerUnits` | image `+0x7bbb8c0` -> manager; `+0x440` i32 count, `+0x448` unit pointers | "Enemies: the game actor manager", used by `enemies.cpp` |
| `UnitCount`, `UnitActors` | unit `+0x40` u32 count, `+0x48` actor-pointer array | same generic GameActor unit layout |
| `ActorLive`, `ActorLod` | actor `+0x20` u8 live, `+0x24` u32 LOD (2 has an entity) | same; not a verified human boss role discriminator |
| `ActorEntity`, `WeakBias` | actor `+0x68` weak entity reference, subtract `0x20` | generic actor notes and "Vehicles left by other players" (`0x2f69aa9`) |
| `EntityDestructibility` | entity `+0xc0` -> D | generic `Entity_ExportedSetHealth` (`0x2361d10` -> `0x23ec3f0`), "Boss replays" |
| `Resource`, `FullHealth` | D `+0x30` -> resource; resource `+0x24` float full health | same generic setter |
| `Damage`, `Bonus` | D `+0x68` float damage, `+0x6c` float bonus; current = full + bonus - damage | same generic setter; bonus meaning on these bosses unknown |
| `EntityPosition` | entity `+0xc8`, 3 f64 in game axes; core axes `(x,z,y)` | generic entity/catcher position notes |
| `Settings::higgsUnitRva`, `Settings::cliffUnitRva` | **unknown**, default `0` (refuse); config `group_boss_higgs_unit_rva` / `group_boss_cliff_unit_rva` | no human unit vtable is documented; fixture RVAs in the test are synthetic, not evidence |

The exact-unit selector accepts **exactly one** live LOD-2 actor, and refuses an active actor with no body, malformed
counts (manager >256 / unit >1024), missing reads, invalid or nonfinite health, or multiple candidates. It never
assumes the MULE unit is Cliff or uses a nearest-human heuristic. If the boss shares a unit with soldiers or other
NPCs, the selector will refuse; a verified boss-role discriminator is then required before sharing that fight.
The percent is `(full + bonus - damage) / full * 100`, restricted to `(0,100]`. Stagger remains absent.
Before writing, `humanDamageFor` enumerates again and checks actor, entity and damage address against the selected
part, then computes `damage = full + bonus - full * wantedPercent / 100`, only if damage rises and resulting health
stays positive. The native adapter stores that damage value directly; it does **not** guess the calling convention
of the exported setter or invoke `0x23ec970`. Whether a direct store updates HUD, phase scripts and defeat is unknown.

**Live verification required before changing defaults:**

1. Start Boss Battle replays with codes 288–291 (`32–35 + 256`, expected to include Higgs/Cliff; exact mapping
   **unknown**). Read fact 12 and the game-state word (`BossBattle`, bits 32/33/34/51); establish which code/phase is
   which boss. Record the actor-manager chain and all unit vtable RVAs, active actor counts, live/LOD bytes and weak
   entity references. Identify the boss independently of ordinary soldiers, Sam and other NPCs; do not guess from
   proximity. Enter only a measured, boss-specific unit RVA in the corresponding decimal config key. If no unique
   unit exists, first research a role discriminator; do not disable the ambiguity check.
2. Read entity `+0xc0`, D `+0x30/+0x68/+0x6c`, resource `+0x24`, and entity position `+0xc8` before and after a real
   hit. Compare the formula and scale to the visible boss bar and, when safely observable, the entity's GetHealth
   and GetMaxHealth virtuals (`+0x78/+0x80`). Check Higgs fistfight/beach and Cliff encounter phases separately;
   establish whether bonus is bounded as assumed, and whether entities/units change between phases.
3. With the respective human flag on only for the experiment, verify a modest downward damage-field write changes
   the actual boss health and bar without healing, crashing, changing a soldier, or skipping a phase. If the store
   alone is insufficient, research and verify the native health setter/update contract before enabling it for players.
   Finish with an ordinary hit at the floor and read phase/defeat flags and the resulting cutscene. No zero-health
   writes. Confirm all flags off still yields the original refusal with no writes.
4. In two copies, record the owner and visitor's raw health fields before and after hits by each player; confirm one
   cumulative damage increment and equal normalized health, no echo, and safe refusal on missing/ambiguous entities.
   Check hand-off and phase replacement. Stagger/guard/poise offsets are still unknown and must stay unwritten.

Game-free coverage: `storyboss_test.cpp` exercises these layouts using synthetic memory, the damage conversion and
write preconditions, default-off config and per-kind isolation, replay gates, join, shared damage and mirroring;
12 new `MUTANT_STORYBOSS_*` protections are registered with the existing parallel runner. This proves the candidate
layout's implementation, not that the candidate offsets or unit identity fit the game's human bosses.

### Titan and Higgs health

**Evidence:** Static, 2026-11-23; constants UNVERIFIED until a live read.

Live facts this starts from (a read-only boss probe in Boss Battle replays, 2026-11-23): replay code 289 is the BT titan,
a `DSCatcherGameActor` (actor vtable `0x3daf3e8`) in the ordinary `DSCatcherGameActorUnit` (`0x3daf530`), body a
`DSControlledEntity` (`0x3def9b0`) with `DSCatcherTitanComponent`, `DSCatcherTitanDamageComponent`,
`DSCatcherTitanMovementComponent` and `DSCatcherTitanTentacleComponent` but **no** `DSCatcherBaseComponent`
(`0x3daf340`): the catcher reader found its active record and then "active catcher component not found". Code 290 is
Higgs: `DSHiggsGameActor` (actor vtable `0x3e2b738`) alone in a `DSHiggsGameActorUnit` (unit vtable `0x3e2b878`, one
actor), body a `DSControlledEntity` with `DSHiggsDamageComponent`, `DSHiggsAiActionComponent`,
`DSHiggsWeaponComponent` and others. The game-state word in both replays was `BossBattle` + `AllowPathRecord` only
(no `HiggsFistfight`, `M650Beach`, `WW1` or `MemoriesOfCliff`). The destructibility candidate `D = *(entity+0xc0)`
read 0 on the titan, on Higgs and on the porter.

How the components were found: each reflected class (`otgc.py`-style dump of the type records) gives its size and,
for these, its message handlers (type record `+0x78`, pairs of message type and handler; count in the header byte at
`+0x8`). `DSCatcherTitanDamageComponent` (type `0x4c03350`, size 0x8e8, vtable `0x3dac080`) handles `MsgDamage` at
`0x2a26320`, `MsgEntityInit` at `0x2a3f600`, `MsgEntityUpdate` at `0x2a5ec50`. `DSHiggsDamageComponent` (type
`0x4caccd0`, size 0x5e0, vtable `0x3e291f0`) handles `MsgDamage` at `0x2fc8ce0`, `MsgEntityUpdate` at `0x2fdb010`,
`MsgDSHiggsTarryDamage` at `0x2fd8310`. A component is found on an entity by its type through `0x22b2a60(entity+0x90,
type)` (the list the probe walks: count `entity+0x90`, pointers `entity+0x98`); every component here has its entity
at `+0x48`, like the catcher base component.

**Titan.** Its life is not in the component but in a state block `S = *(component+0x880)`:

| Field | Meaning | Evidence |
|---|---|---|
| `S+0x50` | main life, current (float, the scale of the resource's `MainLife`) | init `0x2a3f6dd`; the update subtracts the frame's damage: `S+0x50 -= min(sum * comp+0x8e0, comp+0x8e4)` at `0x2a5fa1e` |
| `S+0x54` | main life, full (`DSCatcherTitanDamageParameter.MainLife`, resource `+0x20` -> parameter `+0x20`) | init `0x2a3f6e2`; ratio `S+0x50 / S+0x54` at `0x2a5f951`, `0x2a5fa3c`, `0x2a609cf` |
| `S+0x58 + 12 i` | 18 part lives (`+4` current, `+8` full: head, body, arms, legs, umbilical cord, ten tentacles, Higgs) | init loop `0x2a3f730` from the parameter's `HeadLife` .. `HiggsLife` |
| record `+0xf4` | the catcher record's life percent: the update writes `100 * clamp(S+0x50 / S+0x54, 0, 1)` | `0x2a609ca`..`0x2a60a4d`, through `0x2a7cda0(catcher manager, entity+0x314 actor id, percent, ...)` |

Phases are bands of that ratio (`DSCatcherTitanPhaseParameter.LifeRateMin/Max`, list at `comp+0x8a8`); while a phase
change is held back (state flags `S+0x134`), a hit leaves life at `LifeRateMin * full + 100` at most (`0x2a5fbcc`).
**Death is polled**: the update tests `0 >= S+0x50` (`0x2a5fccf`) and goes down its death path, unlike the catcher
base component, whose death happens only inside a hit. So a write must never reach 0; at the mod's floor (0.05 %) a
real hit still finishes the titan. The mod (`storyboss.cpp`): for an active record of type 3 without a base
component, the `DSCatcherTitanDamageComponent` whose `+0x48` is the record's entity; percent `100 * S+0x50 / S+0x54`;
the writer re-reads the same component and `S` and stores a lower, nonzero `S+0x50`.

**Higgs.** `DSHiggsDamageComponent` keeps no life: `MsgDamage` queues a 0x70-byte damage record (damage amount at
`+0x40`, kind at `+0x5c`) at `component+0xb0` (count) / `+0xb8`, and the update hands each to `0x2fea2e0`, which
finds the Higgs actor (`entity+0x314` actor id through the actor manager, `0x22fa980`) and changes the actor:

| Field (`DSHiggsGameActor`, vtable `0x3e2b738`, size 0x3b0) | Meaning | Evidence |
|---|---|---|
| `+0x154` (i8) | phase 0, 1, 2 | set with the life at `0x2fe3320` |
| `+0x158` (float) | life in the current phase | `0x2fea2e0`: `life = max(0, life - damage)`; in phase 2 never below 1.0 (`+0x174` set) unless the damage kind `+0x68` is 6, which sets 0 |
| `+0x160`, `+0x164`, `+0x168` | full life of phases 0, 1, 2 (`DSHiggsConfig.P1Life/P2Life/P3Life`, config at actor `+0x180` and locator `+0xb0`; 6000 each when the locator has none) | copied at `0x2fc2852`..`0x2fc2896`; the phase start sets life to it (`0x2fe33ad`..`0x2fe33d5`) |
| `+0x15c` | an int set with phase 0 from `+0x16c` (a difficulty table value) | `0x2fe33db` |
| global | `*(image+0x7be7980)+0x204b8` = `life / phase full` each update (a UI value) | `0x2fec445`..`0x2fec4e4` |

Cryptobiote healing (`0x2fc6d80`) adds `DSHiggsConfig.CryptbiosisRecoverLife` (`+0x68`) up to the phase's full life.
The mod: the actor of the exact Higgs unit, actor class checked, phase 0..2, percent `100 * life / phase full`; the
writer refuses when the phase changed since the read and stores a lower, nonzero life at `+0x158`. A phase ends when
the life reaches 0 (phases 0 and 1) or by the scripted finish (phase 2); sharing writes stop at the floor, so a real
hit or the script still ends each phase.

**Not known yet (the live run must show):** that `S+0x50/S+0x54` and the record's `+0xf4` follow the titan's bar and
a hit; that Higgs's `+0x158` follows his bar and a hit, and what `+0x154` reads in each phase of the replay; whether
a direct store is honoured by the bar (the titan's record percent is recomputed every update, so it should follow);
whether a phase change of either boss replaces the actor, component or state block (the writers re-read and refuse
then).

### Cliff health

**Evidence:** Static, 2026-11-23; constants UNVERIFIED until a live read.

Live (read-only boss probe, 2026-11-23): replay codes 292, 293 and 294 (rows 36-38 + 256) are Cliff's battlefields,
full of MULE soldiers (`DSMuleGameActorUnit` `0x3db71b8`, `DSMuleCPGameActorUnit` `0x3dbe8d0`); 292's game state is
`BossBattle` + `WW1`, 293's `BossBattle` alone, 294's `BossBattle` + `Night`. In each, one live `DSCliffGameActor`
(`0x3e2c958`) is alone in a `DSCliffGameActorUnit` (`0x3e2a8b0`, one slot), its body a `DSControlledEntity` with
`DSCliffComponent`, `DSCliffDamageComponent`, `DSCliffPatrolComponent`, `DSCliffUmbilicalCordComponent`,
`DSCliffWeaponComponent`, `DSCliffVoiceControlComponent` and `DSCliffFacialRigManagerComponent`. His life fields
were not read yet. From the type records: `DSCliffGameActorUnit` (type `0x4cae750`, vtable `0x3e2a8b0`), `DSCliffGameActor` (type
`0x4cac250`, size 0x390, vtable `0x3e2c958`), `DSCliffDamageComponent` (type `0x4cadf30`, size 0x610, vtable
`0x3e2c8e0`; `MsgDamage` `0x2fc8160`, `MsgEntityUpdate` `0x2fda110`), `DSCliffConfig` (`MaxLife` `+0x20`,
`MaxStamina` `+0x24`, `MaxEndurance` `+0x2c`, `HeadshotDamageCoefficient` `+0x34`, `DuringReactionDamageCoefficient`
`+0x38`, `LossLifeRateToEscape` `+0x3c`), reached from `DSCliffGameActorLocator.Config` (`+0xb0`).

| Field (`DSCliffGameActor`) | Meaning | Evidence |
|---|---|---|
| `+0xb8` | his `DSCliffConfig` | locator init `0x2fc10f0`: `actor+0xb0 = locator`, `actor+0xb8 = locator+0xb0` |
| `+0x160` (float) | life; starts at `MaxLife` | init `0x2fc1156`, reset `0x2ff25f7`; the hit `0x2fe9c10` (from the damage component's update `0x2fda110` -> `0x2fb6fb0`, component `+0x60` = the actor) writes `max(0, life - damage)` at `0x2fea057` |
| `+0x164`, `+0x168` | stamina, endurance (from `MaxStamina`, `MaxEndurance`) | same init |
| `+0x210` (i32) | escapes so far | the hit: the next escape threshold is `MaxLife - MaxLife * LossLifeRateToEscape * (escapes + 1)` |

A hit that crosses the escape threshold (when an escape is allowed, `0x2fc5b40`) leaves life at the threshold and
sets `actor+0x1f8 |= 0x200` (he escapes); a hit to 0 is floored at 1.0 unless the fight allows the end. So a lower
life stored directly skips the escape the hit would have caused; the next real hit then finds itself past the
threshold (whether that resets life up to it is not known: a live check). The mod: the exact Cliff unit and actor
class, percent `100 * life / MaxLife`, a lower nonzero life written at `+0x160` after a fresh re-read.

## A story BT boss on demand

**Evidence:** Static, 2026-11-22.

Question: how to bring a story BT boss (whale, titan) into a game for a test, without a save at that point of the story.
RVAs of build 13300582, read from the executable; nothing here was run live. **Established** means read in the
disassembly or the reflection data; **inferred** is marked.

**The catcher's enums (established, reflection).** `EDSCatcherControlCommand` (the catcher command `0x2a928c0(u8)`):
0 `BringCatcher`, 1 `ForceOrderToReturn`, 2 `PrepareBringCatcher`, 3 `AllowCreateCrater` (sets manager `+0x2ad`),
4 `ForceDeactivate` (the `0x3d4cf4a9` message). `EDSCatcherType`: 0 `Octpus`, 1 `Quad`, 2 `Whale`, 3 `Titan`, 4 `Ghost`,
5..7 `Reserve`, 8 `Max`. The manager record's type byte (`+0x28`) uses the same numbers.

**How a catcher fight starts (established).** `0x29fafb0(C, request, u8 type, 0, u32 source)` takes the manager's lock
(`C+0xe8`) and calls `0x2a01b00`. The request is a position (3 f64) and 36 bytes of rotation (the defaults at
`0x4591d70`/`0x4591d90`). Its callers:

| Caller | type | source | position |
|---|---|---|---|
| the gazer's catch `0x29b1cd0` | 8 (`Max`: any) | 0 | the caught porter's (`+0x110`, then `+0x40`) |
| command 0 `BringCatcher` (`0x2a92b80`) | 8 | 1 | the porter's `+0xc8`, unless a fight runs (`0x2a15050`) or he is in a cleared sphere (`0x2a158e0`) |
| command 2 `PrepareBringCatcher` (`0x2a92a05`) | 8 | 1 | a transform the actor manager hands (vtable `+0x48`, then `+0x18`) |
| `0x2a287e0` (call at `0x2a29a42`) | a record's byte `+0x58` | 2 | an entity's `+0xc8` |
| `0x2a6aeb0` (calls `0x2a01b00` itself at `0x2a6afc1`) | its own argument | 3 | an entity's `+0xc8`, the entity passed on |

`0x2a01b00` first picks a territory: `0x2a0b790(C, request, type, source)` locks `C+0x300` and walks the territories
(`C+0x308` count, `C+0x310` pointers). It keeps the nearest one whose sphere (centre `+0x20`, 3 f64; radius float
`+0x80`; or a shape at `+0x1e0`) holds the position (`0x29fb820`), whose resource byte `*(t+0x70)+0x58` equals the type
(type 8 takes any), that no active crater of the current area covers (`0x2a15c00`), and, for a catch (source 0), whose
resource (`t+0x88`, else `*(t+0x70)+0x60`) has byte `+0xbb` clear. The choice goes to `C+0x328`; with none, no fight
starts. The territories are collected once, when the manager is set up (its vtable `0x3daf258`, slot 18 = `0x2a1cc50`),
from the world's objects of one reflected type (descriptor `0x4c003d0`; inferred: `DSCatcherTerritoryLocator`).

**Three routes.**

1. **Spawn a whale or titan in the open world** (the lab's `catcher 0` with a type). The type argument can ask for one,
   but only at a position inside a territory of that type. Inferred: those territories, and what the boss needs around
   it (the whale's tar sea and `DSWhaleMovePath`/`DSWhaleAttackPath` nodes, the titan's `DSCatcherTitanPath`), are the
   story places' data; whether they are in the manager's list outside their story mission is **unknown** (a read-only
   dump of `C+0x308` in a live game would tell). The game state would not have `BossBattle` (inferred: the mission
   script sets it; the executable names `DSMissionMiscCommand_sNotifyBossBattle`), and the fight writes the save: a fight
   ended as the game does leaves a cleared sphere (`C+0xa8`, saved), a porter taken leaves a voidout crater (saved).
   Not chosen.
2. **Share the Director's Cut Boss Battle replay** ("Boss replays"). The game loads the arena and spawns the boss
   itself, by the menu code (`0x1f + row`) the room's script reads. Each game runs its own replay; two players who
   start the same one stand in the same arena, so the story-boss sharing (`storyboss.h`: kinds 111 whale, 112 titan,
   owner and visitors, one life) applies unchanged once fact 12 no longer excludes it. The menu's facts 7..11
   (`0x33ad060`, calls `0x30f8788`..`0x30f87d5` in `0x30f8660`) only count the rows unlocked; a save past all five
   unlocks all five. **Chosen**: the mod writes nothing to start it but the blackboard code (`group_replays`, lab
   `replaycode`), or the player picks it in the menu.
3. **Start the boss mission directly.** `0x33b80a0(S, id, 0, 0)` with a replay id from the open world started nothing
   (its check `0x33b0bc0` refused it, live 2026-11-20); the campaign's boss missions are script data. Not chosen.

**What fact 12 changes for the mod (established in the mod's code).** It is the only thing that keeps a replay out of
`storyboss.h` (the reader and the tick), makes `fights.h` leave the fight alone (as `BossBattle` does), and is
`groupreplay.h`'s "a replay runs". With `group_boss_replays` a replay is read as a story boss when `BossBattle` is set or
its catchers are up, and `group_replays`, if on, leaves the life to `group_bosses` (one writer).

**Risks and unknowns of route 2.** Whether a replay sets `BossBattle` (the earlier synthesis says so; not seen live, so
the reader also takes the replay's catchers); which menu row is the whale and which the titan (the rows are the data's;
the mod logs the catcher type of the fight it reads); whether presence and the relay's "near" work in a replay arena (the
two porters must be shown to each other there); whether a replay writes anything to the story save (inferred not: it
is a separate mission that returns to the room); a replay player next to a campaign player in the same arena would share
the fight too.

## Strand contracts

**Evidence:** Static, 2026-11-21; nothing called.

Question: which gateway calls make, cancel and read a strand contract, and in what shape? Read from the pinned
executable (build 13300582) only; no game was launched.

**The calls.** The executable names `otgc://gateway/e/setStrand` (engine string at `0x4da3a78`, its string object at
`0x4da3a98`) and `otgc://gateway/e/getRelationships` (`0x4d98ee0`, object `0x4d98f08`), beside the plain forms. Each is
registered by a getter of its call descriptor: `0x32b4a50` (setStrand, descriptor `0x4da3ad0`) and `0x32af040`
(getRelationships, descriptor `0x4d98f60`). Their message classes, read with the reflection method of "Sign-in and the
online protocol":

| Class | Members (JSON key: type) |
|---|---|
| `OTGCSetStrandBody` | `AddAccount` `add`: strings; `DelAccount` `del`: strings |
| `OTGCGetRelationshipsQuery` | `Uid` `uid`: String |
| `OTGCGetRelationshipsResponse` | `Strand` `strand`, `History` `history`: arrays of `OTGCGetRelationshipsOneResponse` |
| `OTGCGetRelationshipsOneResponse` | `UidTarget` `uid`: String; `Time` `t`: int64 |
| `OTGCFindQpidObjectsBody` (for `u`) | `Users` `u`: strings (beside `q`, `aid`, `ro`, `m`, `o`) |
| `OTGCFindMissionsBody` (for the targets) | `TargetIds` `targetIds`: strings; `TargetRate` `targetRate`: uint32 |

**Who calls them.** Both descriptor getters are called (besides from the call table's registration, `0x2dd89b0` and
`0x2ddaaf0`, and from `0x2de6b40` and `0x2debaf0`, not read) from one function, `0x34a9a50` (reached by a jump at `0x34a7ad3`), which reads
the descriptor of `DSNetStrandManagerConfig` (`0x4dfa5b0`; one reflected member, `StrandCounts`: int32 array) and
clamps the count it takes from it to 30 (`0x34a9b45`: `mov ecx,0x1e; cmovg`, stored at manager `+0x1d0`). Its timer is
`DSNetworkParam +0x50` (`StrandUpdateIntervalSec`, times 1000 at `0x34a9b75`; the parameter object from `0x34ba180`).
It walks a list of entries whose byte `+0x18` holds bit 0 (to add) and bit 1 (to cancel), turns each entry into an
account string through `0x34ad380` (on the global `0x7c1d780`), collects two string arrays and sends them as
`setStrand` (`0x34aa1cd`..`0x34aa312`, request state 2). `DSNetworkParam` also has `StrandSendIntervalSec` (`+0x54`) and
`MissionFindPriorityRate` (`+0xc0`, likely `targetRate`). Other names in the executable: `DSOnlineSetFriendStrand`,
`DSNetFriendManager`, `AcceptStrand`, `CancelStrand`, `AllowedStrandNumbers`, `MaxStrandAmount`.

Inferred (medium): this is the strand manager; the game makes and cancels contracts with `setStrand` `add`/`del` of
account ids and reads them with `getRelationships`, at most 30. Unknown: which account form the ids have (the server's
player ids, which the game knows from the objects' `c`, are expected), what `uid` the game asks with, what it shows of
`history`, the unit of `t`, and what fills `u` and `targetIds`. The server side is in `../world/README.md`, "Strand
contracts". A live check: sign in to `coop-world` with `--trace`, make a contract from the game's menu, and read the
`setStrand` and `getRelationships` bodies in the trace.
## Rankings: the Director's Cut leaderboards

**Evidence:** Static, 2026-11-21.

RVAs of build 13300582, read in the disassembly and the reflection data (`otgc.py`); nothing here was run live.

- **Six gateway calls** (each a static call record built lazily, getters `0x32afaf0`..`0x32b00e0`, the types each one
  registers beside it): `getRankingSchedules`, `putRankingRecords`, `updateRankingRecords`, `getPlayerRankingRecords`,
  `getLatestRank`, `deletePlayerRankingRecords`. Their requests are sent by the online ranking manager (an object of
  0x470 bytes with six request slots of 0x88 bytes, constructor `0x349cc40`), whose update (`0x349db10`) runs again
  every 300 s (`0x493e0` ms) while signed in.
- **Shapes** (JSON keys from the reflection data):

| Class | Members |
|---|---|
| `OTGCRankingGetSchedulesBody` | `rn` RequestNum int32 (4), `ct` ClientTime int64 |
| `OTGCRankingGetSchedulesResponse` | `rs` Array of `OTGCRankingSchedule`, `ut` int64 |
| `OTGCRankingSchedule` | `bi` BasementIndex int64, `s` StartDate int64, `e` EndDate int64 |
| `OTGCRankingPutRecordsBody`, `OTGCRankingUpdateRecordsBody` | `recs` Array of `OTGCRankingRecord` |
| `OTGCRankingRecord` | `mid` uint64, `sid` int64, `s` Score uint64, `tc`, `cc`, `f` uint32, `c` Category, `r` Rank, `d` Difficulty, `dr` DetailRank (uint8) |
| `OTGCRankingRecordsResponse` | `rs` Array of `OTGCRankingRecord`, `rw` `OTGCRankingRewardsRecord` (`ms` Array of uint32, medals: the game reads 10 of them unchecked at `0x3459890`, the array data at +0x10; an empty `ms` crashed both games live, 2026-11-22), `ut` int64 |
| `OTGCRankingGetLatestRankBody` | `mid` uint64 |
| `OTGCRankingGetPlayerRecordsBody` | SeasonId uint32, **no JSON key** in the reflection data |
| `OTGCRankingDeletePlayerRecordsBody` | `sid` uint32 |

- **Which answer each call reads** (the slot each sender fills, and the response type of the slot's holder, vtables
  `0x3edf258` RecordsResponse and `0x3edf280` GetSchedulesResponse): getRankingSchedules (`0x349d620`, slot `+0x258`)
  the schedules; putRankingRecords (`0x349de20`, `+0x38`), updateRankingRecords (`0x349e0b0`, `+0xc0`),
  getPlayerRankingRecords (`0x349d410`, `+0x148`) and getLatestRank (`0x349d220`, `+0x2e0`) a RecordsResponse;
  `+0x1d0` (a plain answer, vtable `0x3e09348`) is left for deletePlayerRankingRecords.
- **The seasons.** Schedule `i` (at most four) is copied to the ranking system `RS = *(image+0x7c0dd60)` at
  `RS+0x78+24*i` (`0x3459a50`); `GetCurrentRankingSeasonId` (`0x33ca5d0` -> `0x1a43180`) returns `RS+0x90`, the second
  schedule's `bi`: the second schedule is the current season. An empty list sets the manager's error `0xc739`. Records
  whose `sid` is the current season go to one map (`RS+0x148`), any other to a second (`RS+0x158`).
- **What the game does with an answer's records** (`0x34593f0`, mode by call): getPlayerRankingRecords mode 0 (the whole
  record kept, flag bit 11 set), putRankingRecords mode 1 (with flag bit 19 the record is the current one, `RS+0xd8`;
  else only `r` and `dr` are taken, into `RS+0xe4`/`RS+0x108` and the map), updateRankingRecords mode 2 (the other
  season's map, flag bit 3), getLatestRank mode 3: **only `r` and `dr`** are copied, into the entry of that order. So
  `r` and `dr` are the server's rank. `RS+0xe4` starts at 12 (no rank); 12 is taken as "unranked".
- **The upload queue** (`0x349d860`): a record is queued for putRankingRecords only when no queued record of the same
  order has a higher difficulty or a score at least as high: a higher score is better, for every category.
- **Not established:** what `r` and `dr` mean on screen (`DSRankingRankRewards` has rewards for the top 1, 10, 30, 50,
  60, 70, 80, 90, 95 and 100 percent, which suggests a tier and a percentage); the unit of `s`/`e` and `ct` (seconds is
  what the live request showed for `ct`, 2026-11-11); the meaning of category `c` (the ranking kinds are missions,
  bosses, races and firings: `DSRankingResources`); when the game sends updateRankingRecords and
  deletePlayerRankingRecords; the JSON key of getPlayerRankingRecords' season.

## Assisting the BT struggle

**Evidence:** Static, 2026-11-21; chain corrected live, 2026-11-22.

Build 13300582, executable SHA-256 `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
Read-only PE inspection and focused MinGW objdump disassembly; no game launched or native function called.
This refines the earlier "Blood for a downed or caught player": an external **terminal escape call** is still
UNVERIFIED, but the drag has a native accumulator that can be assisted without requesting a state transition.
All addresses below are RVAs.

**Corrected 2026-11-22 (static re-derivation, then read live): the chain to T.** The first pass took
`P = *(porter+0x54c8)` (owner `P+0x60`). That is wrong: `porter+0x54c8` is the porter's **inventory component**
(`DSPlayerInventoryComponent`, vtable `0x3d81a88` live; it is owned by the porter, so the `+0x60` check passed), and its
`+0x8a0` was null all through two live catches, so the first implementation never found a struggle. The player state is
reached through the controller:

```
E = porter entity                 DSPlayerEntity, vtable 0x3d7d0d8
C = *(E + 0x5460)                 DSPlayerController, vtable 0x3d6f488 (cached by 0x271fa60)
P = *(C + 0x54a0)                 DSPlayerState, vtable 0x3d82348 (set by P's init 0x27e6538, cleared by 0x279a3d2)
T = *(P + 0x8a0)                  the drag state, vtable 0x3d841f8
```

Back links, all true live: `P+0x30 = E`, `P+0x418 = C`, `P+0x428 = *(E+0x54c0)` (`DSPlayerParamComponent`),
`*(C+0x5370) = P+0x820` (written by `0x26b8b00`). `*(E+0x520)` gave the same P live (`0x2706e30`/`0x26e9f27` type-check it
as `DSPlayerState`); the mod uses the controller route. P's `+0x820` is an array of 0x25 state slots, and `+0x8a0` is
**slot 16 itself** (the first pass's "alias at `P+0x980`, index 16 of an array at `+0x900`" was not seen live). T is
allocated unconditionally in P's init (`0x2798690`): it lives the whole session, active or not. P's init loop
(`0x27e6621`) sets `T+0x28 = C` (**the controller, not the porter**, as the first pass said), `T+0x30 = E` and
`T+0x38 = D = *(E+0x54c0)`, the parameter component holding the threshold below.

**Established: dispatch.** `0x2798d4f..0x2798d8a` allocates 0x620 bytes, constructs T with `0x2781e70`, and stores it
at `+0x8a0`. The constructor installs vtable `0x3d841f8` at `0x2781eac`. The generic active bit is `T+8` bit 0:
`0x27d4fa0` sets it on entry; `0x27d1ed0` runs the exit and clears bits 0 and 2. Bit 2 requests completion.

The current/requested sub-states are bytes `T+0x108/+0x10a`, with a forced re-entry byte `+0x10b`.
`0x2792680` compares these, calls the vtable's `+0x98`, and installs the new current sub-state. For T,
`0x27bcc00` dispatches through table `0x4bd1420` and saves the selected routine at `T+0x130`.
Sub-state 4 selects `0x287f250`; its **internal phase** is a different byte, `T+0x140`.
The internal phase jump table at `0x28819c4` has 14 entries.

**Established: native progress and release.** Write `D = *(T+0x38)` (`= *(E+0x54c0)`, checked live):

| Site | Native behavior |
|---|---|
| `0x287f5cb` | Initializes float `T+0x3c8` to zero on entry to the drag. |
| `0x287fd96..0x287fdb5` | Internal phase 6/7 adds `D+0x1160` times `T+0x2c8` to that float. |
| `0x287fd26..0x287fd43` | In internal phase 3, compares that float with `D+0x1144`; at or above it selects internal phase 12. |
| `0x287fe00..0x287fe21` | Repeats the same comparison after the native increment. |
| `0x287fe4a..0x287fe9f` | Phase 12 clears control 0x1c, sets 0x1b, advances to 13, resets player effects and calls the controller's virtual `+0x280`. |
| `0x287fe9f..0x287fec4`, `0x2880065..0x28800a8` | Phase 13 waits for native animation/control completion (query 0x59), then clears 0x1b/0x1c/0x1d and returns to phase 2. |
| `0x287faca..0x287fb48` | The ordinary update can mark the whole state complete when no drag entity and no `T+0x460` remain, or the native action conditions finish. It does not simply replace the main state number. |

**Interpretation:** `T+0x3c8` is accumulated resistance/damage toward this drag's release threshold; the native
increment is an escape-progress contribution. The exact resource-name mapping of `D+0x1144/+0x1160` and their live
values is **unknown**. The metadata has `HunterHpWhenPlayerDragged` (name `0x3d79928`, member record `0x4bc5958`,
resource offset `+0x5d4`) and `mHunterDragGoalKickPower` (name `0x3d79ab0`, record `0x4bc5bc0`, `+0x5e4`), but this
pass did not prove that resource-to-runtime mapping. The implementation uses the actual native compare/add fields.

**Established: the timeout is another route into the same comparison.** At `0x287fb4d..0x287fb93`, after the
elapsed float `T+0x138` exceeds 120 seconds (constant `0x3b89108`), the game raises `T+0x3c8` to at least
`D+0x1144 + 10` (constant `0x3b9c178`). Resetting/advancing this timer would change the whole drag timeline;
that is not used for an assist.

**Established / unresolved: the player's struggle input.** The native drag calls `0x28f1bd0` while updating.
That routine follows the drag entity handle from `C+0xc`, where `C = *(T+0xd8)+0x4a0`, and the path waypoint list
(`T+0x208/+0x210`, index `+0x2cc`). At a missing entity or exhausted path it sets `T+0x2d0` (`0x28f1d6a`,
`0x28f1ff5`); phase 3 sees this byte at `0x287fd11` and selects phase 7, which makes the increment above.
This is path completion, **not a proven struggle-button pulse**. The phase-3 test of `T+0x480` selects phase 8;
phases 8..11 manipulate controls 0x1c/0x1d and a teleport notification, then return to phase 2. The precise input
binding, its upstream input sample and whether each kick consumes lung/stamina were not established. Calling the
whole update with synthetic arguments would also advance path following, animations and effects and is unsafe.

**Established: cleanup is more than clearing a flag.** The drag's normal sub-state exit
`0x287f8a6..0x287faa0` clears `Is_Drag` (control 0x12) and control 0x13, removes its temporary object at `T+0x3c0`,
and calls `0x28d0c00(C)`. That function, when `C+0x74` bit 1 is set, builds a tracked-reference message from
`C+0x18`, passes it to `0x27e4d40` on the owner's `+0x54c0` component, and releases the tracked target through
`0x191c810/0x191c790`. It then clears the bit, sets `C+8=0`, `C+0xc=0x1fffff` (invalid handle), and `C+0x78=0`.
The whole state's exit `0x28e1e80` also clears the porter's `+0x5350` bits 13 and 8 and exits any active sub-state.
The exact catcher-side message handling is **unknown**. Manually clearing `Is_Drag`, those porter bits, the drag
handle or its tracked target would skip part of this coordinated cleanup; none is written by the assist.

**Rejected terminal shortcuts.** Sub-state 5 (`0x2881a10`) is still cord-cutting with an interaction target, not
an escape from sub-state 4. Calling `0x28d0c00` alone lacks the sub-state/player exit sequence. Forcing phase 12
would skip the native threshold decision and its preceding gameplay. Ending the catcher through `0x2a6cf20` /
reason `0x073933db` has the earlier voidout observation; this pass supplies no safer reason hash or terminal call.

**Live probe (2026-11-22, read only, one natural catch on a disposable copy, nothing written).** Every link above and
every back link read true. While caught, slot 16 (T, vtable `0x3d841f8`) was the active slot besides slot 1, and T read
`[active byte T+8, current, requested, phase, routine T+0x130]`:

| Time in the catch | T | Other fields |
|---|---|---|
| 0.0 .. 0.8 s | `[1, 4, 4, 1, 0x287f250]` | progress `T+0x3c8` 0, scale `T+0x2c8` 1.0, `T+0x2d0` 0, handle `C'+0xc` 0xe001, `C'+0x74` 2 |
| 1.0 .. 3.7 s | `[1, 4, 4, 3, 0x287f250]` | progress 0: **phase 3 lasted about 2.8 s** |
| 3.9 .. 6.4 s | `[1, 4, 4, 13, 0x287f250]` | progress **100** (threshold `D+0x1144` 100.0, kick `D+0x1160` 100.0), `T+0x2d0` 1 |
| 6.5 s on | `[0, 0, 0, 13, 0x18e9b10]` | caught cleared, `Is_Drag` back to its idle value, handle 0x1fffff (invalid), `C'+0x74` 0 |
| about 4.5 s later, 5.7 s | `[1, 17, 17, 13, 0x288b580]` | sub-state 17 of the same slot, caught not set |

(`C' = *(T+0xd8)+0x4a0`, the drag context.) Elapsed `T+0x138` counted seconds from the drag's entry. The porter's input
was idle all through, so the release came from the native path completion: `T+0x2d0` set, phase 3 took the phase-7
increment (`D+0x1160 * T+0x2c8` = 100, the whole threshold in one step), then 12 and 13, and the game's own exit
cleared the drag after 6.4 s. The phase byte `T+0x140` and the progress keep their last values (13, 100) after the
exit; only the active bit, current sub-state and routine show the drag is over. So with these values a catch can
end without any struggle and the assist's window is phase 3 (seconds); the quarter cap is 25 per assist. Whether
other catches (other BT kinds, a longer path) keep phase 3 longer is **unknown**. No assist was applied in this run.

**Implemented boundary (`group_pull_free`, default off).** On the caught porter's game thread only, with the
pinned progress and comparison signatures checked for unique matches, require the chain above with every vtable
(porter, controller, player state, drag state) and back link (`P+0x30`, `P+0x418`, `T+0x28 = C`, `T+0x30 = E`,
`T+0x38 = *(E+0x54c0)`), the active handler, active bit 0 without completion bit 2, current=requested sub-state 4,
no forced re-entry and internal phase 3. Read the actual native progress, threshold, increment and scale; reject
non-finite or implausible gauges/scales. Add at most one native increment, further capped at one quarter of the
threshold, and clamp to the threshold. Re-read all guards and require the identical snapshot before writing only
the four-byte progress float. The game decides when to enter phase 12 and performs all cleanup. Each helper request
is handled once with rescue's 10-second receive gap across all helpers. Receipt confirms a progress write, **not
an escape**. Live timing, phase availability, the native release and its safety after assistance remain UNVERIFIED.

Validation: the executable hash matched; both runtime signature byte sequences matched at their stated RVAs and
occurred exactly once in `.text`; focused disassembly corroborated the sites above. Game-free fake-memory tests
exercise the guard, bounded increment, stale snapshot refusal and exact four-byte write on the live layout (with the
inventory at `E+0x54c8` and its null `+0x8a0`); mutant `PULL_FREE_OLD_CHAIN` (the first pass's chain) must fail them.
The chain and the sub-states were read live (above); an assist itself has not run live.
## Spectating another player: camera target and transform write

**Evidence:** 2026-11-21; static pass on ds.exe 2026-11-22.

Goal: watch another player's delivery (`spectate` in `mod/spectate.h`), either by retargeting the third-person camera
onto another player's shown body (`DSPlayerAKukanEntity`, `mod/body.h`) or by driving the camera's world transform as a
free-follow camera behind the watched player while holding back local porter input.

**Scope:** the first part ("Established from the pinned record") reuses addresses already in this document. The static
pass of 2026-11-22 ("How the game picks the camera it shows", below) read `<game dir>/ds.exe` (build 13300582) read-only
with the name-reference method (exported-function registration sites, rel32 call index, `.pdata` bounds, objdump);
nothing was called and no game ran. Anything not read from code is marked **unknown**.

### Established from the pinned record

- **Camera entity in the porter's entity tree** ("The resident Sam double"):
  `porter DSPlayerEntity` -> direct child `CameraEntity` (vtable `image + 0x3d198e8`, type getter `0x242daf0`, parent
  back-link `camera + 0x70 == porter`) -> child `DSPlayerAKukanEntity` (vtable `0x3d7de48`). The existing
  `mod::puppet::findDouble` already walks `porter + 0x78` / `+0x80` to locate `CameraEntity` by vtable `0x3d198e8` and
  verify `+0x70 == porter`.
- **World transform layout and setter** ("Puppet leads", "The resident Sam double", `mod/puppet.cpp`):
  Every `Entity` stores its 60-byte `WorldTransform` at `entity + 0xc8` (3 x `float64` position, Z up) and
  `entity + 0xe0` (3 x 3 `float32` row-major rotation: rows Right, Forward, Up). `Entity_ExportedSetWorldTransform`
  (`0x2361ea0`, 28-byte signature pinned in `mod/puppet.cpp`) calls `0x22dff80(entity, transform)` under the entity
  lock (`+0x288`) and `0x235bf60(entity, 0)` for subtree dirty propagation.
- **View and UI paths** ("Finding the marker HUD", "Which screen is up"):
  `*(image + 0x7bc7568)` -> player 0 -> `player + 0xd0` (`GameView`), `GameView + 0x610` (HUD menu). Game state flags
  include `Cutscene` (bit 6), `Movie` (18), `InGameCutscene` (19), `CanMoveCameraForInGameCutscene` (49), and menu page
  16 (`PhotoModeMenu`).
- **Holding back local input** (`mod/chat.cpp`):
  A `WH_GETMESSAGE` hook on the foreground game window thread intercepts `WM_INPUT` (`RIM_TYPEKEYBOARD` key-downs,
  letting `RI_KEY_BREAK` key-ups through so held keys release cleanly) and `WM_KEYDOWN`/`WM_CHAR`. For spectating,
  `mod/spectate.cpp` extends the same hook to swallow `RIM_TYPEMOUSE` moves and button-downs (always passing every
  `RI_MOUSE_*_BUTTON_UP` through) while collecting relative mouse deltas for camera orbit and `VK_ESCAPE` to return.

### How the game picks the camera it shows

**Evidence:** Static, 2026-11-22.

All addresses are RVAs. `Player` is the object the manager `0x7bc7568` hands out (`Player_sExportedGetLocalPlayer`,
`0x23ca2e0`); its constructor is `0x23c2220` (vtable `0x3d0f1c0`, second vtable at `+0x40`).

- **Player fields (established, constructor and accessors):** `+0x70` the player's entity (`Player_ExportedGetEntity` is
  `0x2361b80`, `mov rax,[rcx+0x70]`), `+0x78`/`+0x79` the bytes `Player_ExportedIsLocalHuman` (`0x23ca080`) tests
  (`+0x78 != 0 && +0x79 == 0`), `+0xd0` the `GameView`, and a **camera stack**: `+0xe8` count (int32), `+0xec` capacity,
  `+0xf0` array of 24-byte reference entries whose first qword points at `camera + 0x20` (the code subtracts `0x20`),
  guarded by a lock at `+0xf8` (TryEnter / Enter / Leave through the import table).
- **The camera shown is the top of that stack (established).** `Player_ExportedGetLastActivatedCamera` (registered at
  `0x23ba0bf`, function `0x23c9f90`) and the internal getter `0x23c5ea0` both return the last entry minus `0x20`.
  `0x23c5930` builds the view from the top camera: under the camera's entity lock (`+0x288`) it copies the camera
  entity's own `WorldTransform` (`+0xc8` position, `+0xe0` rotation, `+0x100` last float) and reads the field of view at
  `camera + 0x3c4` and a second float at `+0x3c0`. When `Player + 0x79` is set it uses the player entity's transform
  and a fixed 90 degrees instead. Seven call sites use it (`0x2360811`, `0x237f0e4`, `0x23d27a2`, `0x242d782`,
  `0x2629e47`, `0x335af6a`, `0x36d8f23`); which of them feeds the renderer is **unknown**.
- **Switching cameras (established):** `0x23c3070` (`ActivateCamera(player, camera, ?, blend seconds in xmm2, int,
  stack index on the stack)`) inserts a camera, calls the camera's vtable `+0xc8` with the player (`CameraEntity` stores
  it at `camera + 0x330`, `0x24310f0`) and `0x23f4040` on the player entity's `+0x208`, and tells the `GameView` to
  blend (`0x23c3be0`). `0x23c4b30` (`DeactivateCamera`) removes one, calls vtable `+0xc8` with null and, when the top
  changes, vtable `+0x148` on the old top (`camera + 0x388 = 0`, `0x242e5c0`) and `+0x140` on the new one
  (`camera + 0x388 = 1` and transform-dirty propagation, `0x242e480`). `0x23c6360` reports whether a camera is on the
  stack. Cutscene, flyover, death and photo-mode cameras are separate camera entity types
  (`SequenceCameraEntity`, `FlyoverCameraEntity`, `FlyoverDeathCameraEntity`, `DeathCameraEntity`; photo mode has a
  `DSPhotoModeCameraCollisionComponent`), so the game points the view elsewhere by pushing another camera entity, not by
  retargeting the porter's camera. Callers pair up (`0x2630c99`/`0x2630bab`, `0x36d2414`/`0x36d4940`,
  `0x2f11dd5`/`0x2f11f3a`, `0x3564cc3`/`0x3564506`, `0x24960bb`/`0x249b11a`).
- **The porter's camera writes its own transform (established).** The third-person camera is a component of the camera
  entity: code at `0x362a9a5` takes the top camera (`0x23c5ea0`), looks up the component of type
  `ThirdPersonPlayerCameraComponent` (type record `0x4e99d50`; its getter `0x36aca30`) in the camera's component list
  (`camera + 0x90`, lookup `0x22b2a60`) and calls `0x36d4480` on it. That routine, and `0x36c3010` (reached from the
  component's update at `0x36d5f20` when the byte `component + 0x211` is set, and from three other camera routines),
  copy the component's own 60-byte transform at `component + 0x88` into its entity (`component + 0x48`) through
  `0x22dff80`, after saving the entity's previous transform at `entity + 0x108`. The Death Stranding subclass is
  `DSThirdPersonPlayerCameraComponent` (type record `0x4bb25e0`).
- **Consequence for the free camera (inferred):** the mod's per-frame hook runs in the message pump
  (`mod_game_thread_frame`, return chain `1a19387 -> ... -> 263d2ae`), before the world update of that frame. When the
  third-person component writes the camera entity later in the same frame, the view (`0x23c5930`) shows the game's camera,
  not the mod's. Whether the component writes on every frame or only when `+0x211` is set is **unknown**, so the mod
  checks it at run time: each tick it reads the camera back and, when the game moved it away from the mod's last write
  on 10 ticks running (half a second), it stops spectating with `last_reason` "camera driven by the game" and status
  `camera_overridden: true` (the roster's watch then falls back to its map marker).
- **Where the orbit target comes from:** **unknown.** The component's target was not found in this pass; reads of
  `camera + 0x330` in the camera code (`0x36a6653`, `0x36cea01`, `0x36d3d35`, `0x36d52e0`, `0x36d6455`) treat the value as
  a reference to an object at `-0x20`, which does not match the raw `Player` pointer stored by `0x24310f0`; they may be
  other camera entity types. Retargeting the orbit onto a borrowed body therefore stays unattempted.

### Unknowns

**Evidence:** Each requires further static inspection of `ds.exe` or live verification.

1. **Third-person follow/orbit target retargeting:** where `ThirdPersonPlayerCameraComponent` stores its follow/orbit
   target (the camera stack and how cutscene cameras take over are now read, above), and whether pointing the orbit target at a
   borrowed `DSPlayerAKukanEntity` (which has no `DSPlayerController` or `HumanoidMover`) is safe without crashing or
   confusing gameplay systems — all **unknown**. Retargeting is therefore not attempted.
2. **Per-frame `CameraEntity` transform write (`Entity_ExportedSetWorldTransform`):** the view is built from the top
   camera's own `WorldTransform`, and the third-person component does write that transform (above). Whether it does so
   on every frame, after the mod's write, is **unknown** until a live run; the mod detects it and stops.
3. **Side effects of moving `CameraEntity`:** Whether moving `CameraEntity` away from the local porter affects Decima
   world streaming, LOD selection, audio listener position, or the parked resident double child (`DSPlayerAKukanEntity`,
   whose `FixedPositionMover` keeps it at its own anchor; "The resident Sam double" notes it stayed at origin while
   `CameraEntity` moved with the porter) — **unknown**.
4. **Gamepad suppression:** `WH_GETMESSAGE` holds back keyboard and mouse messages; suppressing XInput gamepad movement
   of the local porter while spectating (without `virtual_pad`) is **unknown** / not hooked in `mod.dll`.

### Fallback implementation (`mod/spectate.h`)

The watch now pushes a camera of its own ("Pushing a camera for the watched player", below). When that route is not
available or refuses, `spectate` uses the free-follow camera fallback:
- Finds the unique `CameraEntity` child of the local porter (checked by vtable `0x3d198e8` and parent back-link
  `+0x70 == porter`), saves its resting `WorldTransform`, and takes keyboard/mouse input.
- Every game-thread tick (20 Hz) and frame (`mod_game_thread_frame`), verifies `CameraEntity` identity and writes a
  right-handed Z-up `WorldTransform` 4.5 m behind and above the watched player's shown body (facing `feet + (0, 0, 1.45)`,
  with mouse-orbit yaw and clamped pitch `[-0.35, 1.15]` rad) via signature-checked `Entity_ExportedSetWorldTransform`
  (`0x2361ea0`).
- Releases and restores the saved camera transform **before** `otherBodies->drive` removes a leaving body, and
  immediately on Esc, target hidden/removed/changed, local game event/menu/death/chat, world reload (without writing to
  a stale camera pointer), or shutdown.
- Reads the camera back on every tick and stops (`camera driven by the game`, status `camera_overridden`) when the
  game moved it away from the mod's last write on 10 ticks running, so the porter is never left frozen behind the
  game's own view.

### Next static / live checks

- Static (on `ds.exe`): when `0x36d5f20` runs relative to the view read, and what sets `component + 0x211`; where
  `ThirdPersonPlayerCameraComponent` keeps its follow target; and whether a camera entity of the game's own kind (a
  flyover or sequence camera) can be made and pushed with `0x23c3070` for the watched player, which would be the clean
  route (the game's own way of pointing the view elsewhere).
- Live (two copies on loopback `coop-world`): enable `spectate: true`, issue `spectate <id> <stamp>` via
  `puppet.spectate`, read back `CameraEntity + 0xc8/+0xe0` and the status `spectate.camera_overridden`, and confirm
  whether the viewport follows the other player and restores cleanly on Esc and when the watched player leaves range.
  Also read `Player + 0xe8` (stack count) and the top entry minus `0x20`: it should be the porter's `CameraEntity`
  during play.
- Live result (2026-11-22): the free camera does not hold. The watch started (input held, 34 writes) but the view never
  moved and the override detection stopped it with "camera driven by the game"; Esc restored everything.

### Pushing a camera for the watched player

**Evidence:** Static, 2026-11-22.

Read from `<game dir>/ds.exe` (build 13300582) with objdump, the `.pdata` bounds and a rel32/RIP-reference index; nothing
was called and no game ran. This is the route `mod/spectate.h` now takes (`StackApi`, `PushedCamera`).

- **ActivateCamera `0x23c3070` (established):** `(Player*, CameraEntity*, float blend seconds [xmm2], int [r9], int index
  [stack])`. Under the stack lock (`Player + 0xf8`) it remembers the old top, returns at once when the camera is already
  on the stack, calls the camera's vtable `+0xc8` with the player (stored at `camera + 0x330`), `0x23f4040` on the
  player entity's `+0x208`, then inserts at `index` or, for `index < 0` or `>= count`, appends (top). When the top
  changed it calls vtable `+0x140` (activated) on the new top and `+0x148` (deactivated) on the old, and on the append
  path tells the `GameView` (`Player + 0xd0`) to blend (`0x23c3be0`, `blend` 0 is a cut). Every game caller pushes with
  blend 0 or a resource value, `r9` 0 and index -1.
- **DeactivateCamera `0x23c4b30` (established):** `(Player*, CameraEntity*, float blend, int)`. Finds that exact camera
  on the stack (nothing happens when it is absent), removes only that entry, calls vtable `+0xc8` with null, notifies
  the player entity (`0x23fdcb0`) and, when it was the top, blends the view to the new top. It never removes another
  entry.
- **The stack holds weak references (established):** each 24-byte entry is a weak pointer node `{target, prev, next}`
  linked into the target's list (`0x191c790` links, `0x191c810` unlinks; the target is `camera + 0x20`). An entry whose
  camera was destroyed reads 0.
- **How the game makes its own cameras (established):** `0x242c990(CameraEntityResource*, u8 mode)` creates through the
  generic entity creator `0x2373940` (the resource's type getter `+0x68`, the RTTI factory `0x1a8eee0`, transform,
  vtable `+0x28` init from the resource) at the origin with an identity rotation, checks the result is a `CameraEntity`
  and stores `mode` at `camera + 0x39c`. Its callers then call `0x234f3e0(camera, 0)`, add it to the world through the
  manager `*(image + 0x7bc4e70)` vtable `+0x18`, and push it: the player's own game camera (`PlayerGame` `0x2630a60`,
  kept at `Player + 0x180`, resource looked up through `0x2467560`, unparented), the porter's camera (`0x36d22e0`,
  resource at its component resource `+0x20`, parented to the porter, so it is the `CameraEntity` child of
  `DSPlayerEntity`), sequence/component cameras (`0x3564b30`) and a DS camera (`0x269f540`). Every one passes mode 2.
  Removal is the reverse: DeactivateCamera with blend 0, then the manager's vtable `+0x20`.
- **CameraEntity constructor `0x242b2f0` (established):** vtable `0x3d198e8`, player `+0x330` = 0, mode `+0x39c` = 0,
  field of view `+0x3c4`/`+0x3c8` = 70.0 and `+0x3c0` = 1.0. Mode 2 is read once (`0x24324e0`, from `0x36ea0b9`) for
  third-person behaviour of the top camera; a camera of mode 0 skips it.
- **Who moves a camera (established):** the third-person update (`0x362a9a5`) looks up `ThirdPersonPlayerCameraComponent`
  (type record `0x4e99d50`, name at `+0x40` = `0x3f2b0d8`) in the **top** camera's type table and writes only through
  it. The lookup `0x22b2a60` binary-searches the entity's sorted u16 type ids (count i32 at `entity + 0xa0`, ids at
  `entity + 0xa8`; components at `+0x98`) for `id - record.id <= record.range` (u16 at record `+0`/`+2`, assigned at
  run time; `0xffff` before). A camera without that component is moved by nobody on this path, so the mod's writes hold
  (other components, if a copied resource has any, are **unknown**; the override detection stays).
- **The entity creator the shown bodies use makes cameras too (established):** `EntityResource_ExportedCreateEntity`
  (`0x23806a0` → `0x2374400`) calls the resource's vtable `+0x80`; for `CameraEntityResource` (vtable `0x3d19670`, slot 0
  type getter `0x2429c60`) that is `0x2366570` → the same generic creator `0x2373940`, then `0x234f3e0(entity, 0)`, the
  place and the world add (manager vtable `+0x18`). `Entity_ExportedGetResource` (`0x2362ba0`) gives the resource of a
  camera; `Entity_ExportedRemove` (`0x2361c20`) queues the removal.
- **What the mod does:** the local `Player` is the manager's player with u32 `+0x88` = 0, `+0x78` != 0, `+0x79` = 0 and
  `+0x70` = the porter. It reads the stack (count i32 `+0xe8`, at most 32; entries `+0xf0`, 24 bytes, target minus
  `0x20`), picks a camera on it of the exact `CameraEntity` class whose type table lacks the third-person component,
  takes its resource (accepted only with the `CameraEntityResource` vtable), creates a camera from it through the puppet
  creator at the follow pose, accepts it only as a `CameraEntity` with mode 0 and no third-person component (otherwise
  removes it), and pushes it with ActivateCamera(player, camera, 0, 0, -1), accepted only when it is the top afterwards.
  It writes the camera through `Entity_ExportedSetWorldTransform` every tick and frame. To stop it re-reads the stack
  and calls DeactivateCamera(player, camera, 0, 0) only when the player is still a local player, the stack holds the
  camera and the camera is still the mod's entity (class, resource reference `+0x58`, mode 0), then queues its removal
  (on the game thread only). Signatures (40 bytes from each start, both unique) pin ActivateCamera and DeactivateCamera;
  44 bytes at `0x23c5eca` pin the top getter's reads of `+0xe8`/`+0xf0`/`-0x20` (checked, never called).
- **Live (2026-11-22, first run of this route): the stack held one camera**, the porter's (`CameraEntity`, mode 2, the
  top); the player's game camera at `Player + 0x180` was not on it. The type-table check did not find the third-person
  id on the porter's camera, so the first version copied the porter's camera resource: the creator's update
  (`0x2374400` → `0x234f3e0` → `0x237c5c3`) reached a DS camera component (`0x269d9a0`) that passes its entity's parent
  (`entity + 0x70`, null on the copy) to `0x235c990`, which reads `+0x60` of it: an access violation on the game thread
  (the mod's stall watchdog reported the held tick first). Since then a template must be **below the top and have no
  parent** (`+0x70 == 0`), besides the class and component checks; with only the porter's camera on the stack the route
  refuses before any game call ("no plain camera to copy") and the free fallback runs (and stops on the override).
  Whether the third-person component is in the camera's type table at all is **unknown** (the id table read may be
  wrong, or the component may be found elsewhere); a live probe should dump the porter camera's components
  (`+0x90` count, `+0x98` pointers, each one's vtable) and `Player + 0x180`.
- **Live probe (2026-11-22, read only, before any watch and again with the pause menu open: identical):** the stack
  held one camera, the porter's (`CameraEntity`, mode 2, parent = the porter); `Player + 0x180` was 0 (no game camera
  of the player's own). The porter camera's 9 components: `DSThirdPersonPlayerCameraComponent` (vtable `0x3d6edd0`),
  `VegetationCollisionComponent`, `AttachedLightsComponent`, `SceneComponent`, `SoundComponent`,
  `QueryTriggersComponent` and three `EffectComponent`; its type-id table (count `+0xa0`, ids `+0xa8`, layout confirmed)
  holds `6445, 6487, 6664, 6721, 6735, 6795, 6806 x3`. Run-time ids: `DSThirdPersonPlayerCameraComponent` (record
  `0x4bb25e0`, name `0x3d66f80`) 6445, `ThirdPersonPlayerCameraComponent` (`0x4e99d50`) 6592, **both range 0**: a check
  against the base record alone never matches the porter's camera, which is why the first version took it for plain.
  The mod now checks both records. With no camera to copy the route refuses ("no plain camera to copy").
- **A camera without a resource is not possible through the game's creators (static, 2026-11-22).** The post-create
  step every creator runs, the export included (`0x234f3e0`), resolves the resource from `entity + 0x58` (`0x1dde990`)
  and adds its component count (`add ebx, [resource + 0x90]` at `0x234f500`) without a null check; it rebuilds the
  entity's component list from the resource and sets flag `0x40000`. A bare `CameraEntity` (constructor `0x242b2f0`)
  would fault there, and skipping the step leaves an entity the world add and update were not written for. Not built.
- **The camera resources reachable from the porter (live probe):** the porter camera's own `CameraEntityResource`
  (vtable `0x3d19670`; resolved like `0x1dde990`: block `[entity + 0x58]`, object `[block]`, loaded when bit 59 of
  `[block + 8]`, resource `[object + 0x20]`) lists five component resources (`+0x90` count, `+0x98` pointers):
  `DSThirdPersonPlayerCameraComponentResource` (vtable `0x3d5e460`), `VegetationCollisionComponentResource`,
  `SceneComponentResource`, `QueryTriggersComponentResource`, `AttachedLightsComponentResource`. The DS porter
  parameter block `[porter + 0x510]` (whose `+0x320` camera resource `0x269f540` uses for a child camera of the porter's
  camera) was null in play.
- **Where this leaves the watch (2026-11-22): no safe camera source in play.** Ruled out: copying the porter camera's
  resource (its DS third-person component needs the porter as parent: the first crash); a camera without a resource
  (`0x234f3e0`); the player's own game camera (`Player + 0x180` null); the DS parameter block's camera resource (null);
  suspending the third-person update (no gate the game toggles, below); cutscene, flyover and death cameras (their
  resources exist only during those events). Not attempted because they change or forge game data: a copy of the
  porter camera's resource with a filtered component list (the resource is registered with the streaming manager
  `*(image + 0x7ae90e0)` through the entity's reference, and which of the four other components need the parent is
  unknown), or swapping the shared resource's component list around a creation. **Missing for a safe route:** a
  `CameraEntityResource` loaded in play whose component resources hold no third-person component and nothing that
  needs a parent entity, or a reviewed way to make a resource object of the game's own (a static pass on the RTTI
  factory `0x1a8eee0` and the streaming manager's `+0x18` for an object not loaded from a file). The mod therefore
  refuses the watch before any game call; the roster's watch then shows the map marker.
- **A camera resource the game keeps loaded (static, 2026-11-22, after that probe):** `GameLibSystemAssets` (type record
  `0x4ef1760`, vtable `0x3f50638`, slot 0 getter `0x37cc350`) is looked up by type (`0x1a980e0`) during PlayerGame setup
  (`0x2630a06`) and kept in `*(image + 0x7c309a8)` (cleared at `0x262864a`). Its `+0xc8` is a `CameraEntityResource` from
  which the game itself makes a camera with **no parent**: `0x3643114` and `0x3644320` (a menu/UI system, object field
  `+0x158`) call `0x242c990(resource, 1)`, `0x234f3e0(camera, 0)` and the world add with `(0, 0, 0)`, and never
  `0x235e990`. Its component resources are **unknown** statically (a live probe reads them). The mod now tries it after
  the stack's plain cameras: it is accepted only with the `CameraEntityResource` class and a component-resource list
  (`+0x90` i32 count, at most 64, `+0x98` pointers) holding neither third-person resource (`ThirdPersonPlayerCameraComponentResource`
  vtable `0x3f2d478`, getter `0x36abab0`; `DSThirdPersonPlayerCameraComponentResource` `0x3d5e460`, getter `0x26471f0`);
  the camera made from it must have the `CameraEntity` class, mode 0, neither third-person type id and **no parent**.
  Photo Mode pushes no camera of its own: its enable (`0x362a7a0`) drives the porter camera's third-person component
  (live: page 16 open, stack depth 1).
- **That resource is the flyover camera's (live, then static):** class `FlyoverCameraEntityResource` (vtable
  `0x3ee94f8`, getter `0x34f6dc0`; type getter `+0x68` → `0x34f68a0`, creator `+0x80` = the generic `0x2366570`), **no
  component resources** (`+0x90` = 0), the same pointer before and after Photo Mode (resident). It makes a
  `FlyoverCameraEntity` (vtable `0x3ee95b8`, getter `0x34f6da0`; constructor `0x34f4ca0` calls the `CameraEntity`
  constructor and sets the view offset `+0x510..+0x54f` to identity). Its overrides: `+0xc8` (`0x34fbd20`) stores the
  player and, when it leaves a `PlayerGame` (pop), sets byte `+0x240` of `[PlayerGame + 0x160]` to 1, as every pop of
  the game's own flyover does; `+0x110` (`0x34fb8d0`, its update) recomputes only the view offset `+0x510` from resource
  floats `+0x1cc`/`+0x1d0`, never the world transform `+0xc8`; `+0x120` (`0x34fbf90`) is the parent setter; `+0x138`
  (`0x34f6640`) returns the world transform times the view offset. The game keeps one such camera for its flyover
  system (`*(image + 0x7bc7df8)`, made at `0x3643114`, fetched by `0x3642550`) and pushes it unparented on the player's
  stack at `0x2f11dd5` (after `0x34f5790` copies the shown camera's transform and field of view into it) and pops it at
  `0x2f11f3a`. The path it flies is driven by that system, not by the camera. So the mod makes its own
  `FlyoverCameraEntity` from this resource (only with no component resources; the camera must be a
  `FlyoverCameraEntity` with mode 0, no parent, no third-person id) and pushes and writes it like the stack route's
  other cameras. **Unknown until live:** the field of view (the game copies it in `0x34f5790`, the mod does not: the
  constructor's 70 degrees, or the flyover sub-object's), and whether the pop's `+0x240` flag does anything beyond what
  the game's own flyover end does.
- **Suspending the porter camera's third-person update instead (static, 2026-11-22): no gate found.**
  - `component + 0x211` is not an enable flag: the component's compute step `0x36e52b0` sets it to 1 on every run
    (first instruction after the prologue) and the next update `0x36d5f20` commits the computed transform through
    `0x36c3010`, which clears it. A cleared byte is set again on the next frame.
  - `0x36d4480(component, bool)` is Photo Mode's hook, not the per-frame write: Photo Mode's script methods (a table
    at `0x4e69aa8`: `Enable` `0x36228a0` → `0x3630bb0` → `0x362a7a0(this, enable, 0)`, `SetCameraControlsEnabledByMenu`,
    `SetSelectedFOV`, depth of field, rule of thirds, body pose...) call it from `0x362a7a0` with true on entry (it
    then drives the same component's angles at `+0x380`/`+0x388` through `0x36b9ec0`/`0x36e9df0`) and from
    `0x362ab4d..` on exit (false: reset and commit through `0x22dff80`). Photo Mode moves the porter's camera through
    the third-person component while the world is paused; it does not stop the component for a running world.
  - The bool member `IsGameCameraUpdateEnabled` (member offset `0x1ee`, a separate table at `0x4b4b6b8` next to
    `HasMasterSequenceCounter` `0x1e9`) is not read by the camera code (`0x3680000..0x3700000`, `0x2420000..0x2440000`,
    `0x23c0000..0x23d0000` have no `+0x1ee` access); its owner and reader were not found.
  - So the game's own way to take the view from the porter's camera is still another camera on top of the stack.
- **Unknown until a live run:** whether any plain camera is ever on the stack in play (not in the first run), that the copied resource brings no component that moves the
  camera, how the view, audio listener and streaming follow a camera away from the porter, and whether the game pushes
  its own cameras over the mod's (then the watch ends with "game camera took the view").
## Other players' death animation and Photo Mode

**Evidence:** Static (2026-11-21).

Read from the pinned executable and the mod's own code only (build 13300582); nothing here has been run in a game yet.

### Death animation on shown bodies (`others_death_pose`)

- **Established (previous sections):** Shown bodies for other players are `DSPlayerAKukanEntity` (`0x3d7de48`, 0x7a0
  bytes) created from the resident double's resource with the porter's `MorphemeAnimationManager` network definition.
  They carry no ragdoll component: the porter's 0.3 s ragdoll impulse at `0x2858a6e` applies only to the player's own
  entity.
- **Established (porter death state 9, `0x28fd717..0x28fd86b`):** When the porter dies (`Is_Dead` enum `0x0c`), the
  game sets `Is_Dead = 1`, clears `Temporary_Bool0`, `Temporary_Bool1` and `Temporary_Bool2` to 0, and pulses
  `Action_Rewind` to enter the collapse sub-state; once collapsed/lying it sets `Temporary_Bool0 = 1`.
- **Previous mod behaviour:** `mod/double.cpp` wrote `Temporary_Bool0 = 1` *before* pulsing `Action_Rewind`, jumping
  straight past the collapse sub-state, while `mod/others.cpp` snapped the transform to `puppet::laidDown` in a single
  frame and snapped back upright the instant `ds::Down` cleared.
- **New opt-in path (`mod/death_pose.h`, `others_death_pose`, no new wire kinds):**
  1. On `ds::Down` rising, lock the collapse anchor at the body's last upright transform and drive
     `DeadPoseBit | DeadCollapseBit` (`1u<<28`, internal only). `double.cpp` writes `Is_Dead = 1, Temporary_Bool0 = 0`
     with a single `Action_Rewind` pulse while `laidProgress` smoothly pitches the orthonormal transform from upright
     to `laidDown` over 1.2 s after a 0.3 s hold (`CollapseDelayMs = 300`, `CollapseMs = 1200`).
  2. Once collapsed (`Lying`), `DeadCollapseBit` clears; `double.cpp` sets `Temporary_Bool0 = 1` without firing a
     second `Action_Rewind`.
  3. When `ds::Down` clears, the body hides (`goal = nullptr`) for `RespawnHideMs = 500` ms (counting any Seam
     invisibility already elapsed) and then respawns upright at the player's live position.
  4. A player first seen already dead starts directly in `Lying` without replaying a collapse.
- **Unknown until live:** Whether `Is_Dead = 1, Temporary_Bool0 = 0` + `Action_Rewind` on `DSPlayerAKukanEntity` plays
  a full collapse clip before settling or holds a still pose until `Temporary_Bool0 = 1`, and whether `laidProgress`'s
  pitch and `0.18 m` lift match or over-rotate the Morpheme clip on uneven terrain.

### Photo Mode with other players (`photo_mode.h`)

- **Established — menu page:** `EDSUIMenuPageId` (descriptor `0x4d0d048`, `DSUIMenuResource +0x1e8`) slot **16** is
  `PhotoModeMenu` (slot 13 is `PrivateRoomPhotoMenu`). `mod::ui::read` reads `*(image+0x57965f8)` -> page manager
  `+0xb0` -> open page `+0x10` and matches it against the 19 slots at `+0x1e8`.
- **Established — game-state stopping mask:** `DSGameState_sExportedIsStoppingGameEvent` (`0x2dd3760`) tests mask
  `0x184f407fec7f7f` on `*(image+0x7bf6e88)+0x8/+0x10`, which includes `PauseMenu` (bit 2) and `SystemPause` (bit 28).
  Which exact bit(s) Photo Mode sets in `+0x8` is **unknown** until read live.
- **Established — tick and network cadence:** `mod_game_thread_tick` runs on `hook_PeekMessageA` (`0x1a19381` ->
  `FrameReturn 0x263d2ae`, 20 Hz) and the network worker (`Runtime::loop()`) runs on its own thread (2 ms cadence,
  sending relay `HELLO` every 500 ms against the relay's 10 s timeout). Both remain active while gameplay simulation is
  paused, so the relay does not time out during Photo Mode as long as local position is not cleared.
- **Three static failure modes fixed by `mod::photomode::Guard`:**
  1. If `IsStoppingGameEvent` returns true while Photo Mode is open, `tickOthers` previously passed `show = !event = false`
     (hiding every other player's body), `tickStack` passed `!inEvent = false` (stripping carried case meshes), and
     `tickOnce` tagged local presence with `ds::PrivateRoom`.
  2. If `Double::drive()` keeps writing new `anchor` targets while Photo Mode pauses `FixedPositionMover`, the next
     tick's `atTarget(p, placed_)` check fails and permanently drops the body into `Stage::Yielded` (stripping its
     animation network).
  3. If `PoseReader` flickers unavailable while Photo Mode is open, `Crowd::local()` would call `clearPosition()`,
     causing the relay to emit `LEAVE` to/from every nearby player and removing their bodies.
- **Behaviour:** While `mod::photomode::active(ui)` is true (open page slot 16, not Loading/Cutscene/PrivateRoom),
  `Guard` freezes all existing other bodies in their current poses (`Want::freeze = true`, skipping `Double::drive()`,
  gear/case/vehicle/cart mutations, and body removal), suppresses `ds::PrivateRoom` from `inEvent`, and holds the last
  valid local pose for relay `HELLO` if `PoseReader` flickers. On Photo Mode exit, a 3 s resume grace
  (`ResumeGraceMs = 3000`) sets `Double::resumeGrace(true)` (suppressing false `Yielded` on the first resumed ticks)
  and keeps frozen bodies and their gear until fresh presence arrives.
- **Live check list (what remains unknown until run in a game):**
  1. Read `puppet.ui` (`pageId`, `pageName`, `flags`) and `inEvent` (`IsStoppingGameEvent`) while Photo Mode is open
     and after closing it; verify `pageId == 16` and record the exact state bit(s) set.
  2. Verify `FRAMES` / `self_tick` / `mod_game_thread_tick` continue running while Photo Mode is open (and log
     `PHOTO mode on: freezing N other bodies` / `PHOTO mode off: resuming other bodies`).
  3. Observe whether other players' bodies, gear copies and carried cases stay posed and visible in the Photo Mode
     camera for 15+ s (longer than the 10 s relay timeout), and whether their `FixedPositionMover` / Morpheme animation
     freezes or keeps stepping while Photo Mode is active.
  4. Exit Photo Mode and verify zero `Yielded` transitions, zero body removals (`others.removes == 0`), zero relay
     timeouts / `LEAVE` churn, and that moving the other player immediately updates their body again.

## Debug action adapters (2026-11-23; UNVERIFIED composite actions)

The new `puppet.debug` actions in `commands.*` and `mod.cpp` combine existing
reviewed mechanisms. **No game was run for this change.** Source evidence:
`research/debug-spawners` at `779d360` (`research/debug-spawners.md`, sections
2, 3, 6), `research/boss-on-demand` at `b1327c2`
(`research/boss-on-demand.md`, sections 1, 2, 4). The earlier live evidence
recorded there is not a live verification of these adapters.

Named constants in `commands::debugoffsets` (all RVAs relative to the pinned
build 13300582 image; member offsets relative to their checked object):

| Constant | Value | Evidence and limits |
|---|---|---|
| `Definitions`, `Entries`, `Capacity` | `0x7c0dd98`, `0x158`, `0x164` | Existing `cargo_stack.cpp` guarded definition table; capacity bounded to 1..2^20. New traversal **UNVERIFIED live**. |
| `EntryStride`, `EntryKey`, `EntryDefinition`, `DefinitionName` | `0x18`, `8`, `0x10`, `0x34` | Catalogue lookup notes: original key and definition pointer; `+0x30` is ID, `+0x34` NameCode. New scan requires entry key and NameCode agreement; **UNVERIFIED live**. This is a key, never a case-type enum or row number. |

Porter heal/stamina/battery reuse the real gauges in `testmode.*`; positive blood
adjustment reuses the signature-checked `rescue::Api::set`, never zero or over
maximum. Their underlying routes were recorded live; these commands are
**UNVERIFIED live** and verify gauge readback. Materials reuse all six catalogue
keys in `testmode::Materials`; catalogue identification does not prove pickup
credit for every crate. Cargo reuses `nativeCargoCreate` (`0x2cd6b20`), with the
existing Dropper's 5 s / 20 ground-case limits. A new world record must have a new
(index, slot) identity, matching key and position, within 10 s.

Vehicles use the existing checked `parked::nativeApi` actor request
`0x2f654e0`, not the display pool. Four requests per porter/world, no retry loop;
`ydebug-` ids are excluded from the server parked planner. Actor and entity
observation is bounded to 10 s. Use Vehicle, driving, battery defaults and save
persistence remain **UNVERIFIED**. These vehicles can be saved. No debug removal
is offered: native actor release alone does not establish that all riders have
left. Use disposable save baselines for live checks.

Replay actions take codes 31..42 (or the packed 287..298) and use only the live-proven state: the private room
(GF `+0x58` bit 25 and UI bit 3 PrivateRoom), controllable once since it was entered (UI bit 39 StayPrivateRoom),
then the figures view of '4 Examine Figures', which reads PrivateRoom + Cutscene (bit 6) live (kit bosses smoke,
b171/b177: a lost figures press left the room at PrivateRoom + StayPrivateRoom and the code did nothing). The room's
entry cutscene reads the same PrivateRoom + Cutscene, so "controllable since entering" tells them apart. Loading,
pause, menus, GameOver, BossBattle, PlayerDied and PlayerFainted refuse. The porter flag call (8-byte signature
checked) comes before the code and ready writes, as legacy `replaycode 287..` does; a code asked before the figures
view waits at most 60 s. Live mapping (2026-11-22/23): 287 octopus, 288 quad, 289 titan, 290 Higgs, 291 whale, 292
Cliff WW1 (292..294 Cliff). **Not used:** remote room entry through the request `0x3411950(GF,0x3a1bb216,-1,facility)`
with a construction object picked by the nearest delivery base (`*(image+0x7bf4960)`, count `+0x56a258`, table
`+0x56a260`; object id `+0x30`, type `+0x34`, map `+0x38`, position `+0x40`, owner `+0xb2`): never run with a real
facility, so `bosses.replay` outside the room is refused as research-only and no entry is made. No unlock facts are
edited.

## Open-world spawners: the calls the lab commands make (static, 2026-11-23; UNVERIFIED live)

The lab commands `catcherat`, `catcherat_move`, `catcherat_end`, `mulereinforce` and `mulerelease` (`mod/spawners.h`,
`docs/reference/debug-menu.md` "Open-world spawners") are built on `research/open-world-spawners.md`. Nothing below has run in a
game. Each native's first 16 bytes are checked against the pinned image before it is called.

**Catcher fight at a point.** `0x29fafb0(C, &transform, u8 type, entity 0, u32 source 1)`, `C = *(image+0x7bee060)`;
the transform is 3 f64 and 9 f32 (command 0 passes the identity from `0x4591d70`). It takes the lock at `C+0xe8` and
returns the actor id, `0x1fffff` when `0x2a01b00` made no fight. Guards, in command 0's order: `0x2a15050(C)` (true
while a record at `C+0x90`, stride 0x110, has `+0xf0 == 0`) and `0x2a158e0(C, &position)` (a pure read: the position as
floats inside any sphere of `C+0xa8/+0xb0`, 4 floats each, radius in the fourth). After its request command 0
(`0x2a92b85..0x2a92c0e`) looks the actor up (`0x22fa980(M, id & 0x1fffff)`), sets bit 47 of `actor+0xe0` when the actor's
type (its `vt[0]`) is of the kind at `image+0x4c00660` (inline range check on the u16 pair there, else `0x19f4770`), sets
`C+0x112 = 1`, and `C+0x111 = 1` while `C+0x110` is set. `catcherat` does the same after a valid id. `catcherat_move`
writes the chosen territory's centre (`T+0x20`, 3 f64) to the point before the call and the saved centre back right
after it (variant A); the game's pick is logged from `C+0x328`.

**Cleared spheres, corrected (live st1 and static).** An entry of `C+0xa8/+0xb0` is 4 floats {x, y, radius, seconds
left}, not a centre and a radius: `0x2a1c526` appends the fight record's territory centre (`record+0x38/+0x40`), the
territory's encounter radius (`*(record+0x30)+0x80`) and 300.0 (`0x3db2a1c`). Live st1 (2026-11-23, BT area by 668,252):
717.3, 252.4, 230, then 286 -> 205 -> 141 -> 52 over the run: the fourth float counts down. `0x2a158e0` compares the query
point against the first three floats as a point with the radius as both z and radius (a game quirk). Taking an entry out
(`catcherat_end 101/104`) is a list write only: count `C+0xa8`, the others moved down.

**What the pick asks of a territory (static, after live st2).** `0x2a0b790(C, at, type, source)`, under `C+0x300`, takes
for each territory of `C+0x308`: the type (`res+0x58`, 8 any); `0x29fb820(T, at)`: `at` inside the sphere (centre `T+0x20`,
radius `T+0x80`; the second test on `T+0x1e0`, the BT area record, is only reached when that link is null);
**`0x2a15c00(C, T)`**: no crater (`C+0x280/+0x288`, the current area from `0x262a8c0`) on the annihilation shape `T+0x110`
placed by `0x1ae4bd0(T+0x20, out, T+0x90)`, then a spatial query `0x2e69f10(*(image+0x7bfa138), out, T+0x20, range, key
0x2e8bd95a)` around the centre with the range `*(T+0x88 or *(T+0x70)+0x60)+0x20` (else `T+0x80`) that must return at
least one catcher spawn point, and `0x1ddd0f0(*(image+0x7ae90d8), centre, farthest point, 3) == 2` (inferred: that place is
streamed); for `source 0` the parameter's byte `+0xbb` must be clear; then the nearest centre wins. Live st2: the BT area
territory by 668,252 moved 350 m east or west of its centre was refused there (the request returned id 0, `C+0x328` null,
no record): the spawn points are BT-area world data, so a moved territory only works near them.

**Where territories exist (live st1).** `catcherat_move` from Lake Knot (1145,295) was refused: `0 territories`. Territories
come and go with their BT area's scene, so a move reaches only places while some BT area's territory is streamed.

**MULE reinforcement arguments, corrected.** In `0x2b2dce0` arguments 4 and 5 are a **lifetime**, not a speed: the value
kept in the list at `image+0x7bf1050` (and in the spec's `+0x68`) is argument 5 when argument 4 is set, else -1.0
(`0x3b8f308`), and the MULE update `0x2b2a0f0` (called from `0x2b21808` with the frame time) counts each positive value
down and removes the reinforcement when it reaches 0. It counts while the actor's `+0x11c` is 3..5, or while bit 6 of
`+0x120` is clear (meaning unknown). Arguments 11 and 12 are a different timer: `actor+0x39c` = random in [a, b].
The removal, per index i, in this order: the camp map (`image+0x7bf1060`, 12-byte entries) is looked up and its camp
told (message `0x3dba070` through `0x22fb870`); `0x22fbd10(M, &ids[i])`; the id->route map (`image+0x7bf1080`, 24-byte
entries) erased with `0x1982ef0(&map, slot)`; then the id, identifier-hash and lifetime lists (`+0x7bf0fe0`,
`+0x7bf0ff0`, `+0x7bf1050`; each `{i32 count, i32 capacity, data}`) each take their last entry into slot i and shrink,
freed with `0x19d5870` when empty. Map: entries pointer `+0`, count `+8`, capacity `+0xc` (a power of two); key hash =
`crc32` instruction (CRC-32C, no inversion) from 0 over the u32 id, `| 0x80000000`; a linear probe from
`hash & (capacity - 1)` that skips entries homed further on and stops at an empty entry or one homed past its own.
A camp-less request writes no camp-map entry (that path is skipped when argument 8 finds no camp).
`mulerelease 0` does the same for the ids it made (never one with a camp entry); `mulerelease 1` writes 0.05 into their
lifetimes and leaves the removal to `0x2b2a0f0`.

**Loaded patrol paths.** As `0x2b2dce0` finds them: a query `{type image+0x4c1aa30, 0, 0, u32 1}` (built by
`0x1a8bc70`), `0x1a8fab0(*(image+0x578c120), &query, &array, 1)` fills an `Array<ptr>` (`{i32 count, i32 capacity,
data}`), freed with `0x19d5870`. The request matches its first argument's `+8/+0x10` (ObjectUUID) against them, so the
path object itself is a valid first argument. A path's nodes: count `+0x80`, pointer array `+0x88`, node position `+0x20`.

### Catcher fights anywhere: spawn points, keeping a territory, listing it again (static, 2026-11-23; UNVERIFIED live)

Why `catcherat_move` failed away from a BT area (live st2/st3: refused at 20, 60 and 120 m outside the territory), and
what `catcherkeep` / `catcherfar` / `catcherfar_drop` (spawners.h) do instead.

- **The territory check `0x2a15c00(C, T)`** is true when (1) no crater of `C+0x280/+0x288` (stride 0x60: centre `+0x18`,
  radius `+0x30`) touches the territory's annihilation shape (`T+0x110` with its transform from `T+0x20`/`T+0x90`,
  `0x1ae4bd0`/`0x1b13ae0`), (2) the spawn-point query `0x2e69f10` (jumps to `0x2e69c10`) on `Q = *(image+0x7bfa138)`
  (also reached as `**(image+0x4c83e10)`) with key `0x2e8bd95a` and range = the territory parameter's `+0x20`
  (`*(T+0x88)` or `*(*(T+0x70)+0x60)`; else `T+0x80`) around `T+0x20` finds at least one point, and (3) the streaming
  check `0x1ddd0f0(*(image+0x7ae90d8), &centre, the farthest such point's distance, 3)` returns 2.
- **The spawn-point manager Q is a plain list, no spatial tree**: groups `Q+0x8` count / `Q+0x10` array; a group's name
  String at `+0x80` (its hash cached 0xc bytes before the text by `0x190d040`: crc32c from 0 with bit 31 cleared; the
  catcher key `0x2e8bd95a` is no name string in the executable), its points `+0x88` count / `+0x90` array; a point counts
  when `|point+0x20 - centre| <= range + point+0x60` (radius). Groups come with loaded files: the loaded-objects
  dispatcher calls `Q->vt[+0x10] (collection)` (`0x366b219`) and `Q->vt[+0x18]` on removal (`0x366b622`).
- **The request uses the same points** (`0x2a01b00`, query at `0x2a01df4`): the nearest to the asked place (for sources other than 2 a point
  nearer than the parameter's `+0x24` is ranked by a changed distance: its root plus the range, through `0x3b24dbd`) gives the spec's transform from `+0x20` (3 f64) and
  `+0x38` (9 f32); none: the territory centre. The catcher actor's init `0x2a0db30` (not for the ghost, type 4) queries
  again around the spec place (`0x2a0dcd8`). Only `+0x20..+0x5c` and `+0x60` of a point are read on these paths, and
  none keeps the point. So a mod-made group of one point at the trap, in Q for the check and the request only, makes the
  check pass at any streamed, crater-free place and puts the catcher at the trap. `catcherfar` swaps Q's group array
  for a copy with that group and back around the two calls (nothing of the game's allocated or freed).
- **No territory exists away from a BT area** (st1), so one is kept: every territory and unit resource is an
  `RTTIRefObject` counted in the low 22 bits of `+0x18` (`lock xadd`; `0x19f5e50` releases and destroys at 0). The
  catcher manager's removed-objects handler `0x2a270c0(C, collection)` takes a territory out of `C+0x308` (swap with the
  last), `C+0x330`, nulls `record+0x30` of a fight on it, and when its unit was made for it (resource not in `C+0x318`)
  releases that unit with `0x22fb000(M, collection of resources)` (unit `vt[+0x50]`, `vt[+0x8] (1)`, out of `M+0x440`). Its
  loaded-objects handler `0x2a1cc50(C, collection)` lists each `DSCatcherTerritoryLocator` (type `0x4c003d0`) with a resource
  (`0x1904030` append under the lock `C+0x300`, `C+0x340 = 0`) and makes a missing unit with `0x22facd0(M, collection of
  resources)`. Both take any object collection: vtable `0x3b880f8` (`0x1906230`), `+0x8/+0x10` an index, `+0x18` count,
  `+0x1c` capacity, `+0x20` data; `0x1c17b40` adds (one reference), `0x1907da0` builds the index, `0x19064f0` destroys.
  A collection without a `DSCatcherManagerResource` skips that part of both handlers; `0x2a1cfa0` (the rest of the
  loaded handler) only queries four other types. `catcherfar` hands them a collection holding the kept territory: the
  game's own listing and unit creation, and the inverse at `catcherfar_drop`.
- **Unknowns, each a live step**: whether a kept territory and resource survive their file's unload with the extra
  reference (inferred yes; `catcherkept` checks vtable, UUID and count before any use and refuses a changed one), whether
  the unit made from a kept resource can still stream its catcher's entity data (`R+0x38`, a streaming reference into
  the gone file), what the fight needs from the rest of its file (paths of the titan and whale, the tar sea), and whether
  a later fight update reads spawn points again (the queries at `0x2a6f862`, `0x2a882fe`, `0x2a9eaa1` were not read).
- **Mission scenes** (for loading an arena without a replay): `DSMissionSceneResource` (descriptor near `0x4dd7d50`)
  holds `Scene` (`LargeSceneUUIDRef`, `+0x20`), `SceneActivationFact` (`+0x30`) and `SceneUnloadingFact` (`+0x38`): a fact
  loads or unloads a mission's scene, at the place the scene was authored; it cannot place it elsewhere. With
  `catcherkeep` that is enough: activate the arena's scene, keep its territory, unload it, `catcherfar` anywhere. Which
  mission resource holds the titan's and the whale's arenas, and how a fact is set, are not read.
- **Live sf1 (2026-11-23, laptop):** the kept quad territory outlived its BT area (references 4 -> 1, intact), and
  `0x2a1cc50` listed it again and made its catcher unit (free 4). The territory check passed with the mod's spawn point;
  then the request's pick crashed: `0x29fb820(T, at)` (called for each listed territory of the type at `0x2a0b834`, and
  for `C+0x330` at `0x2a15bad`) returns true when `at` is within `T+0x80` and `T+0x1e0` is set, and otherwise reads a
  record at that null pointer (`+0x20/+0x28/+0x30` place, `+0x22c` radius: an area's scene record): access violation
  reading 0x30 at `0x29fb885`. `T+0x1e0` is a runtime field of `DSCatcherTerritoryLocator` (size 0x200; reflected
  members end with `TarCubemapZoneList` 0x1d0 and `ActiveNavAreaUUID` 0x1e8), null once the BT area's scene is gone; its
  writer was not found. `catcherfar` now refuses such a territory (and unlists it at once) unless asked for a stand-in
  record (`catcherfar X Y Z T 1`); `catcherkeep` and `catcherkept` log the record (address, vtable, place, radius) so the
  next run shows what it is.
- **Live sf3/sf4 (2026-11-23, laptop):** sf3: a kept quad territory listed again 1 km from its BT area with the stand-in
  record, picked by the game's request, the fight at the point, `catcherat_end 101` took its sphere out, the drop put
  everything back, no fault. sf4 (titan and whale kept in their replay arenas, then far away with a stand-in): the
  request picked the kept territory and returned actor `0xe001` (the titan's actor read at 0,0,0, the whale's not readable
  yet), then the game crashed in its own code. Titan: `DSCatcherTitanDamageComponent`'s `MsgDsNotify` handler `0x2a301f0`
  (message table `0x4c03a60`) calls `0x29be0f0(r)` with `r = *(message part+0x18)` null; `0x29be0f0` picks one of `r+0x40..
  +0x58` by `0x2e1ef10` (a difficulty-like level): read of 0x48. Whale: `DSStrandObjectControllerComponent`'s
  `MsgEntityUpdate` handler `0x2ac6880` (table `0x4c0bdc0`) reads `*(*(component+0xd8)+0x28)+0x2c`/`+0x20`/`+0x24` with
  the `+0x28` reference null. Both are parameter resources of the boss entities that came with the arena's file; the
  unit resource kept alive does not keep them (its `DefaultSpecificData` at `R+0x38` is a streaming reference, which does
  not hold the file). `catcherfar` now refuses a whale or titan territory whose scene record is null (away from its
  arena) unless `S` is 2.
- **Holding a boss's body data, and mission scenes (static, after sf4).** A unit resource's `DefaultSpecificData`
  (`R+0x38`) is a streaming reference: ref -> handle h; `h+0` an entry, `h+8 >> 52` a flags byte (bit 7: loaded); the
  object is `*(entry+0x20)` (`0x1dde990` resolves it and adds a reference). The streaming manager
  `*(image+0x7ae90e0)` (set by `0x1df5970`) loads with `vt[+0x28](mgr, ref, u8 mode (1 or 3), listener or 0, 0)` and
  then `vt[+0x38](mgr, ref, 7)`; `vt[+0x38](mgr, ref, 0)` releases (the unit's teardown `0x22f7420`, when the flags byte
  is set). A hold on `R+0x38` itself would be released by the unit's own teardown when the arena goes (the same
  reference), and the sf4 nulls are parameters the boss components reach through the arena's other objects, so no
  `catcherkeep ... hold` was built: the next read (kit `bossdata_read.py` in the arena and away) shows which link is
  null first. `DSMissionSceneResource` (type getter `0x33642e0`, vtable `0x3ebe9e8`; `Scene` +0x20,
  `SceneActivationFact` +0x30, `SceneUnloadingFact` +0x38): the code that reads the facts and the call that sets one were
  not found statically; the kit scan lists the instances and their fact objects live, the first step to a set/clear
  command.
- **Live bd1 (2026-11-23, read only):** in the titan's and whale's arenas the unit resource's body-data link was loaded
  (flags 0xf9, a `GameActorSpecificData` with 2 references: a `DSControlledEntityResource`, an `EntityResource`, and for
  the titan ten `DSTacticalPoint`s of its arena); after leaving it was unloaded (flags 0, no body) while the kept unit
  resource stayed. 65 of 67 mission scene records found by the scan have a `BooleanFact` activation fact (`+0x8` its
  UUID, `+0x18` its reference count). **Fact calls (static):** the game reads a fact as `0x1afcc10(*(image+0x5794720),
  image+0x48887b0, fact)` (the current context's UUID from `0x1b0a700`) and sets it as `0x1afd260(the same two, fact, u8)`;
  `FactDatabase_sExportedGetBooleanFact` / `SetBooleanFact` (`0x1b09ba0` / `0x1b0a380`) do the same with a context
  object's UUID (`+0x8`), and do nothing with the null one. `scenefact` uses the current context.
- **Live bd5 and the start check (2026-11-23).** bd5: neither arena's `Scene` object (UUIDs 417f324c... titan,
  20c856a9... whale, at `+0x8` and `+0x98`) holds the scene UUID of any of the 55 distinct mission scene records, also
  not one pointer away; the arenas are not reached through `DSMissionSceneResource`. The start check `0x33b0bc0(S, id,
  flag)` read in full: rec = `0x333b210(S+0xa8, id, 0xff)` (none: no); without flag a kind (`res+0x46`, 2 without a
  resource) of 0..3 or 5 is refused while one of that kind runs (`0x3355ee0` / `0x3355cb0` gather them; kind 0 also asks
  `0x33cfa10` / `0x33cb020` and `rec+0x2a` == 4); then allowed when `res+0x46` >= 2 and `res+0x44` != 4, else with flag
  when bit `res+0x48` is bit 0, without flag when bit 7 of `res+0x74` (`rec+0x38` bit 62 without a resource), bit
  `res+0x48` < 2, or bit 12 of `res+0x74` (`rec+0x38` bit 61); then `*(*(rec+0x8)+0x10)+0x2c` must be 1 (`0x333e020`);
  then `0x33a1890(S, id)` (running or queued) must say no. Lab `missioncheck ID [F]` logs each and the game's answer.
- **Live mc1 and a correction (2026-11-23).** mc1 asked the check for the 17 replay ids in the world and in the room
  with flag 0: the game's answer was no for all, in both. Its "flags rule REFUSES" was the mod's misreading:
  `0x33b0d8e` `jb` (kind < 2) and `je` (`res+0x44` == 4) are the allowed branch, so the replays' kind 0 passes that rule.
  Kind 0 also skips the running-kind refusal for a replay id (`0x33cb020`; for 320/500/615/630, `0x33cfa10`, only when
  `rec+0x2a` is 4). Every caller of the check passes flag 0 (`0x33b7a23`, `0x33b80bc`, `0x33b8ce2`), and the start
  `0x33b80a0` cannot pass another, so flag 1 only tells which part refuses. The room's own start (`0x2dd28d4`, state
  0xfdc of a replay node) first resets the record with `0x3348020(rec)` (`rec+0x28` 1 or 8, `+0x29` 0, `+0x2c` 1, bits of
  `+0x30` cleared), calls `0x2dcdf80(node)` and `0x2dd38d0(id)`, then `0x33b80a0(S, id, 0, node+0x28)`. `missioncheck`
  now logs `rec+0x28/+0x29/+0x2a/+0x2c/+0x30` and the replay-id answer, so the world/room difference and the reset's
  effect show.
- **Live mc2 and the open-world start (2026-11-23).** With the rule read right, the start check says yes for 16 of the
  17 replay ids in the world and in the room, with flag 0 and 1; 25615 has no mission record in that save (`0x333b210`
  found none). The room's start state (`0x2dd28d4`) also runs `0x2dcdf80(node)` (it clears its own replay node: `+0x8`,
  `+0xc`, `+0x10`, `+0x14`, `+0x18`, `+0x20`, `+0x118`, `+0x120..+0x364`, ..., and calls `0x1da9af0(&hash, 0)` for
  `0x69a5e738`, `0x543d819f`, `0x5cd17ee9`) and `0x2dd38d0(id)` (the facility nearest the porter, `0x2c5ba60(*(image+
  0x7bf4960), &porter+0xc8, 1, 0xffff)`; when it has a graph at `+0x300`, a message object of type `0x4de6810` with the
  id is sent to it through `0x33a62a0(graph, msg, 0x60, 0, 0, 0)`). Lab `missionstart ID` does the record reset and the
  start only, from the world; which boss each id is comes from its live run.
- **The private room's exit (live bd4, bd7; static).** The mod's direct exit (`0x3411950(GF, 0x303767f9, -1, 0)`) was
  followed twice, also from a settled room (bd7), by a first-chance fault in a worker's entity update at `0x27ea61c`
  (`0x27ea5c0(obj, index, ...)` reads `*(*(image+0x7be7980)+0x207c8)+0x28`, a per-player table that was null: the
  porter's model state; its producer and the causal link to the exit are unknown) and a hung main thread. The game's
  own exit (`0x33e60a8` and `0x33e6618`) sends the event pair `{0x52015c68, 0x303767f9}` with `0x100` through the mission dispatcher
  (`0x33bac50(*(S+0x60), &event, 1)`, S = `*(image+0x7c0aff8)`), after `0x341baf0(*(image+0x7c0d6c0), 1)` and before
  `0x26b99c0(player+0x5890, ...)` or `0x33bbe50(*(S+0x8), 0)`. Lab `privateroom 0` is now refused; `privateroom 2` forces
  the old direct exit. The dispatch with argument 1 is synchronous, not queued; see "Private-room exit event" below.
- **Live ms1 and the start's queues (2026-11-23).** From the room save's facility, `missionstart` 20130 and 25640 were
  accepted (record reset, check yes, "running or queued yes") but fact 12 stayed 0 and nothing loaded. The start
  (`0x33b80a0`) appends `{id, u8 1, u8 flags}` (16 bytes) to the queue `S+0x814f0` (count, `+8` data), or, while
  `*(image+0x7c0d6c0)+0x58` bit 0 is set and the current facility (`0x2c52fe0(*(image+0x7bf4960))`) has `+0xa9` bit 0,
  to a deferred list `S+0x81530`; running missions are at `S+0x81500`. The mission update `0x33c3aa0` takes the queue
  each update (`0x33b1750`, skipped while its flag `r15b` is set). The room's replay node runs states 0x32 .. 0xfd2
  before its start (0xfdc): a menu step, `0x33b82d0` (state 0x3e8), a screen fade through `*(image+0x7be6318)+0x2a0`
  (`0x3628f60` reset, `0x362b4a0` wait), `0x3409c30`, `0x3422e60`, `0x2dce8b0`; the arena's load is in those states or
  in the mission's own graph (not read). `missioncheck` now names the list that holds the id. Menu code to replay id,
  from the room's own start in the lane logs (`REPLAYLOG room script asks a mission start`): 33 -> 20610 (titan),
  34 -> 20615 (Higgs), 36 -> 25320 (Cliff), 42 -> 25640 (whale).
- **Live ms2 (2026-11-23): a replay mission started from open ground is taken and ended at once.** From 668,252 the
  id was in no list 5 s after `missionstart`, and its record read `+0x28` 2, `+0x2a` 2, `+0x2c` 4, `+0x30` 0x14c (the
  check then refuses on that `+0x2c`). The queue's taker `0x33b1750` (each mission update, `0x33c3aa0`) starts a queued
  `{id, 1, flags}` entry whose record is at state 1 with `0x33a3e40(S, ..., rec)` and `0x33505b0(instance)` (`rec+0x30`
  `|= 0x40`); other entries set a request on the instance with `0x3344fb0(instance, 1..4)` (`0x3344f70`, `f80`, `f90`,
  `fa0`). So the mission did begin and its own graph (script data, not code) ended it within seconds: record state 4.
  The room's replay node does what that graph presumably expects first (its states 0x32 .. 0xfd2: the menu, `0x33b82d0`,
  the fade, `0x3409c30`, `0x3422e60`, `0x2dce8b0`), and `0x2dd38d0(id)` tells the room's facility graph which id
  started. Conclusion for now: a Boss Battle replay mission needs the private room's context; `missionstart` from the
  world starts and immediately ends it (no load, no fault).
- **Keeping a replay arena's data (static, 2026-11-23; measured by the kit's BOSSES_ARENAKEEP).** A kept territory's
  scene record (`T+0x1e0`) is the arena's `Scene` object (vtable `0x3d161d0`): its own UUID at `+0x8`/`+0x98` and an
  `ObjectCollection` at `+0x80`, which (like every object collection: `0x1c17b40` adds a reference) holds a reference on
  each object of the scene. At the arena's unload the loaded-objects dispatcher's removed handlers unregister those
  objects from every manager (the catcher manager's `0x2a270c0`, the actor manager's `0x22fb000`, ...); an object is
  destroyed only when its count reaches 0 (`0x19f5e50`). So one reference on the Scene and on its collection should keep
  the arena's objects in memory, unregistered and dormant (nothing to deactivate; their destructors run when the
  references are given back, as at an ordinary unload); unknown: whether the streamed file's memory is freed as a block
  regardless. The unit's body data is a separate streamed object (`R+0x38`); its load is held by the flags byte of its
  handle, which the unit's teardown clears (`0x22f7420`), so a reference on the body object keeps at most the object, not
  its link (`catcherkept` reads both). Cost: the arena's objects stay allocated until `arenadrop`.
- **Live ak1 (2026-11-23).** Titan: with `arenakeep` (scene 3 -> 4, collection 1 -> 2, body object 2 -> 3) the scene,
  its object collection and the body object were the same objects in the private room after the replay's Game Over
  (a reference keeps them; the file is not freed as a block), while the territory was unlisted, its unit gone, its scene
  record null and the body link not loaded (the unit's teardown released the stream). `arenarestore` lists it again
  with the held scene as its record (no stand-in), which makes its unit and with it asks for the body data again. The
  whale's run pressed the Game Over option during the fight (the kit took the Annihilation flag for a Game Over):
  inconclusive.
- **Live ak2 (2026-11-23).** Titan: `arenarestore` in the private room set the scene record to the held scene, listed
  the territory (1), made its unit (free 1) and the body link came back loaded (a new body object, re-streamed), stable
  20 s later; the drop was clean. `catcherfar` now refuses a whale or titan whose body link is not loaded (unless S 2).
  Whale: its Game Over menu's first option restarted the battle (`Renovation+CancelMission`, then `BossBattle` again).
- **Live ak4 (2026-11-23): a held titan arena crashed the game at the Game Over / load transition**, at the same place
  as sf4 (`0x29be135`, a read of 0x48). The stack is a live actor's per-frame update, not the unload itself: the actor
  manager's update (`0x22fc0ff`/`0x22fc10f`, unit `vt[+0x88]`/`[+0x90]`) -> the catcher unit's (`0x2a8634c`) ->
  `0x22f6e90(actor)` (`actor->vt[+0x100]` while `actor+0x20` is set) -> the actor's message to its entity (`0x2a253d1`,
  message type `0x3cfbcd0`) -> the catcher component's handler `0x2a54210`, which takes the actor by id
  (`0x22fa980`), stores `actor+0xf0` at `component+0xdc0` and sends `MsgDsNotify` 0x503d5593 with it at `+0x18`
  (`0x2a542c2`) -> the titan damage component's `0x2a301f0` -> `0x29be0f0(actor+0xf0)`, null. So the titan actor
  still updates while its parameter resource (`actor+0xf0`, set from the spawn data and the unit resource) is gone; the
  hold keeps the scene's objects, not that resource, and may delay the actor's release past its data's unload. What
  would make it safe (not built): the boss actor released (as the catcher unit's teardown does) before the arena's data
  goes, or `actor+0xf0`'s resource held as well. `arenakeep` refuses a whale or titan arena unless `arenakeep 1`.


### Releasing a held arena's boss before unload (2026-11-23, static + fake only)

**Established from the pinned executable.** The catcher unit (`0x3daf530`) inherits the manager release path:
`0x22fbd10(M, &id)` finds a unit by its virtual `+0x38` kind, calls `0x22f8df0(unit, id)`, which calls the unit's
`+0x108` callback **before** the actor's `+0xd0` cleanup. For the catcher unit that callback is `0x2a02650`: when
actor flags `+0xe0` bit 0 is set and bit 1 clear, its `0x38`-byte auxiliary slot (`unit+0x250` count / `+0x258` array)
loses its actor pointer `+0x28`, its entity `+0x8` is released, its id becomes `0x1fffff`, and its active byte `+0x30`
is cleared. The complete unit teardown `0x2a02750` first does its auxiliary cleanup `0x29ffb60`, then the base
`0x22f7420` releases body streaming and calls virtual cleanup of the actor pool. Calling the entire unit teardown
would destroy the unit we want to restore; the implementation uses the native per-id release instead.
Catcher command 4 sends force-deactivate message `0x3d4cf4a9` through `0x2a1cbc0` to the catcher's entity; the command
alone is **not** proof that its pooled actor stopped updating.

The catcher unit's `+0x38` method is `0x19be0d0`, returning **7**. Its ids therefore encode `(7 << 13) | index`,
independently of its location in the manager's unit array. The release route checks the real `0x22fa980` lookup
against the pool before and after release, instead of using the diagnostic `actorOf` array-index shortcut.

**Owning data links.** The scene's `+0x80` object has vtable `0x3ba7b40`, a refcounted ObjectCollection wrapper;
its raw collection starts at `+0x20`, so count/data are **`+0x38/+0x40`**, distinct from its reference count `+0x18`.
`0x1a44890` walks those members and passes `wrapper+0x20` to the streaming dispatcher. The body object has vtable
`0x3cfbc38` (GameActorSpecificData); its destructor `0x22f6550` releases resource pointers at `+0x38/+0x40`.
Runtime actors belong to the unit pool. `arenakeep 1` refuses if any retained root, scene-collection member or either
body-data resource is the actor, its entity (`actor+0x68` weak pointer minus `0x20`), or that entity's weak handle.
These are checks of the known owning links, not an arbitrary recursive pointer scan.

**Implemented, unverified live.** `arenakeep 1` now preflights the intact listed whale/titan territory, its original
scene, loaded body data and readable catcher pool, checks a titan's `actor+0xf0` parameter is still present, then
releases every live actor through `0x22fbd10`. A fresh, strictly readable pool must still be the same pool with
**live 0**, released ids must resolve to null, and auxiliary slots must have no pointers to its actors. Only then
are scene/collection/body references taken. Failed or unreadable verification refuses without taking arena references;
a failed hold rolls back newly verified references. Actor release cannot be undone. A repeated successful command
checks its receipt and idle pool without releasing twice. Plain `arenakeep` still refuses whale/titan.
`catcherkept` logs the release receipt. No runtime actor/entity pointers or engine references are retained by the mod.

After unload, `arenarestore` lists the territory and streams body data; its command now requires settled open-world
gameplay after `roomexit` (the earlier room-only restoration remains historical evidence). For a territory with a release receipt,
`catcherfar` requires a readable idle catcher pool, the held scene and loaded body data (even with S 2), uses the existing native `0x29fafb0` request, and verifies the
returned id is the new live actor in that pool. Pool address/id reuse is allowed. A failed post-request verification
keeps the territory borrowed for `catcherat_end` / `catcherfar_drop` cleanup rather than unloading a possibly live
actor's data. These release/recreation checks are not bypassed by the experimental `S 2` argument.

**Required live evidence (not run here).** In separate titan and whale replays, before Game Over/unload:
`catcherkeep 3` / `catcherkeep 2`, `arenakeep 1`, `catcherkept`. Require `release verified`, `unit live 0`, no native id
or catcher-slot links, all three reference increments, and `arenakeep ready` before ending the replay through the
native UI. After return/load, require no crash, intact held data; from the settled room, `roomexit`, wait for settled
open-world gameplay with replay fact 12 clear; `arenarestore`, wait for the body link loaded;
`catcherfar X Y Z T` (no stand-in/force), a verified recreated actor and active fight in that kept territory. Observe
its entity, behavior and damage for at least 60 seconds, then `catcherat_end 101`, wait until inactive,
`catcherfar_drop 0`, `arenadrop`, `catcherfar_drop 1`. Establish no active actor remains before dropping body data.
Release may stop the boss from causing Game Over; a harness that waits for death must arrange a native replay exit
only after readiness, or report a timeout. Replay completion/script consequences, asynchronous entity removal,
whale path/controller dependencies, and whether restored data suffices for a functional open-world boss remain unknown.

### Ending a boss fight that does not answer the catcher command (2026-11-23, static + fake)

**Live re4, re5.** A titan recreated away from its arena (`catcherfar` on a restored held arena) stood for 60 s at life
100 without moving; `catcherat_end 101` (catcher command 1, `ForceOrderToReturn`) changed nothing: one active record
before and after, so `catcherfar_drop` refused for good. Command 1 only sends a reason (`0x2a6cf20`, hash
`0x3dc0213f`) to the catcher, whose own behaviour then has to leave; this titan had none.

**Established: how a fight record ends.** A record (`C+0x90`, stride 0x110) is active while its byte `+0xf0` is 0.
Its writers in the catcher's code: the crater function `0x2a003d0` (every record with an entity, then `C+0x2ac = 1` and
the `0x3d4cf4a9` message: an annihilation), and `0x2a6ad30(C, id)`, which under the lock `C+0xe8` sets `+0xf0 = 1` on
the record whose `+0x20` is the id. `0x2a6ad30` is called from the catcher actor's cleanup `0x29ff390` (`vt[+0xc8]` of
`DSCatcherGameActor`, with `actor+0x8`, the actor's id) and its twin `0x2a27e80` (`vt[+0xb0]`), and from five places in
the catcher's entity code. The actor's cleanup is reached through the manager's release: `0x22fbd10(M, &id)` ->
`0x22f8df0(unit, id)` -> the unit's `vt[+0x108]` (`0x2a02650`, the catcher slot) -> the actor's `vt[+0xd0]`
(`0x22f8670`), which ends in `vt[+0xc8]`. So releasing the fight's catcher actor ends its record by the game's own
code. `0x2a1c0e0(C, id, event)` only reports fight events to the mission system; the cleared sphere is appended there
for the events `0x2fc57393` and `0x1fac9c2c`, so a release makes none.

**Implemented (fake memory only).** `catcherat_end 7` (and `107`): the catcher of the last `catcherat` / `catcherfar`
(also after a command 1 or 4 was sent to it) is released with `0x22fbd10`, after these checks: a fight was made here,
its id is a catcher unit's (kind 7 in bits 13..20), an active record carries it, and the id resolves to an actor
(`0x22fa980`). After the release the id must resolve to nothing and no active record may carry it: `release verified`,
and the fight is forgotten; otherwise `release NOT verified` and the fight is kept for another try. Not undone by
anything. **Unknown:** what stays of the boss's entity, tar and rubble after the release (the arena route released the
arena's boss the same way with no fault), and `C+0xc0` keeps naming the fight's parameter resource: keep it held until
`arenadrop`.

**Required live evidence.** After `catcherfar` and the observation: `catcherat_end 107` -> `release: catcher 0xe001
actor 0x.. through 0x22fbd10 returned 1`, `after: 1 record(s), 0 active`, `release verified`; then `catcherfar_drop 0`,
`arenadrop`, `catcherfar_drop 1` each succeed, and the game runs on for a minute.

### The boss actor's parameter resource (2026-11-23, static + one crash record + fake)

Engineering reference for the parameter guards of `arenakeep`, `arenarestore`, `catcherfar` and `catcherat`
(`mod/spawners.h`). **In development**: read from the pinned executable and one crash record; the mod's handling is
covered on fake memory only.

**Live re3 (2026-11-23).** The held-arena route ran to its end for the first time: titan replay, `arenakeep 1`, native
replay exit, room, `roomexit`, `arenarestore` in the world (listed 1, unit made, body link loaded), `catcherfar`
(`recreated boss: actor id 0xe001`, fight started). Seconds later the game faulted on its main thread: read of `0x48`
at `0x29be135`, stack `0x2a305d6 <- 0x2a542c7 <- 0x2a253d6 <- 0x22f6ea8 <- 0x2a8634c <- 0x22fc115`.

**What the crash record proves.** Registers at the fault: `rax` 2, `rbx` 0. `0x29be0f0(P)` calls `0x2e1ef10` (a level
0..4) and returns `*(P + 0x38 + 8 * level)`; level 2 reads `P+0x48`, so `P` was null. On the stack, the message built
by the catcher component's handler `0x2a54210` (vtable `0x3d603f0`, type `0x503d5593`) has a null `+0x18`: the value it
had just read from `actor+0xf0` of the actor `0x22fa980` returned for id `0xe001`. The frames of the actor's update
(`0x2a253d6`, `0x22f6ea8`) carry that id, the actor `catcherfar` logged as recreated and the unit `arenarestore` made.
So the fresh actor's `actor+0xf0` was null at its first update after creation. The record holds stacks only: no heap,
so the territory's and the resource's fields at that moment are not in it.

**Where `actor+0xf0` comes from (static).** It is the catcher's `DSCatcherParameterBaseResource` (descriptor
`0x4bf72e0`, size 0xc0): `ActiveAreaDistance` f32 `+0x20`, `MimimumSpawnDistance` f32 `+0x24`,
`StrandObjectParameterResource` `+0x28`, `HunterParameterResource` `+0x30`, `VeryEasy` / `Easy` / `Normal` / `Hard` /
`VeryHardParameter` (`DSCatcherDifficultyParameterBaseResource`, `LifeScale` f32 `+0x20`) `+0x38` .. `+0x58`,
`IsBossMode` `+0xb5`, `IsSpawnAtEvent` `+0xbb`, `TarType` `+0x90`. Two reflected references name one:
`DSCatcherTerritoryLocator.OverraideParameterResource` (`T+0x88`) and
`DSCatcherGameActorUnitResource.ParameterResource` (`R+0x60`); both are plain `Ref`s with the same flags as the
territory's unit-resource reference `T+0x70`.

- The request's spawn step `0x2a01b00` takes `P = *(T+0x88)`, else `*(*(T+0x70)+0x60)`, else null, for the territory
  its pick stored at `C+0x328` (`0x2a01d4e` .. `0x2a01d8d`). It uses `P+0x20` / `+0x24` for the spawn-point search
  (150 / 30 without `P`), puts `P` into a local `{P, u32 source, u8}` whose address is the spawn data's `+0x50`
  (`0x2a01cb8`, `0x2a01dc8`), and for the first fight record stores `P` at `C+0xc0` with `IsBossMode`,
  `IsSpawnAtEvent` and `TarType == 1` at `C+0xc8` .. `+0xca` (`0x2a022e2`); with a null `P` those stay unset.
- The catcher actor (`DSCatcherGameActor`, vtable `0x3daf3e8`, size 0x190) is initialised by its `vt[+0xb8]`
  `0x2a0db30(actor, spawn data)`: with a spawn `+0x50`, `actor+0xf0 = *that` (`0x2a0dbee`), `actor+0x174` its u32;
  when the result is null, `actor+0xf0 = *(*(*(actor+0x10)+0x80)+0x60)`, the unit's resource's `R+0x60`
  (`0x2a0dc1c`). The pointer is copied without a reference. The constructor `0x29f11d0` zeroes it; the actor's cleanup
  `0x29ff390` (`vt[+0xc8]`) does not clear it. A second setter with the same rule is at `0x2a6dbf8` .. `0x2a6dc24`.
  No other store to a catcher actor's `+0xf0` was identified: the base actor code `0x22f6000` .. `0x22fd000` has
  none, and the other `+0xf0` stores in `0x29e0000` .. `0x2ad0000` sit, by their context, in other classes'
  constructors and in entity code (not each traced to its class).
- Readers: the actor's activation `0x2a25320` (`vt[+0x100]`, called by `0x22f6e90`) sends the message whose handler
  `0x2a54210` copies `actor+0xf0` to `component+0xdc0` and into `MsgDsNotify` `0x503d5593`, unchecked; the titan's
  damage component (`0x2a305cd`) calls `0x29be0f0` with it. `0x29be0f0` has 31 call sites; the one at `0x2a305d1`
  checks the returned difficulty parameter for null, not `P`.
- The whale: `DSStrandObjectControllerComponent` stores `0x2a07b10(C)` at `component+0xd8` (`0x2a9e8c6`): the active
  fight record's territory (`rec+0x30`) by the same rule (`T+0x88`, else `R+0x60`), else a default `*(*(C+0x68)+0x20)`.
  Its update `0x2ac6880` skips a null `P` but reads `*(P+0x28)+0x2c` / `+0x20` / `+0x24` unchecked (`0x2ac6a17`). The
  earlier whale fault away from its arena (a null `+0x28`) is therefore a `P` without its strand-object parameter:
  the default one, or the whale's own with that reference gone (which of the two is unknown).

**Conclusion and what stays inferred.** Proven: at the request in the world both `T+0x88` and `R+0x60` of the kept
titan territory read null to the game (the init stores nothing else), while in the arena the original actor's
`actor+0xf0` was set (the `arenakeep 1` preflight passed). **UNVERIFIED:** which of the two references named `P` in
the arena, and what cleared it at the arena's unload while the kept territory still names its unit resource. The
released original actor did not take it (the pointer is uncounted and the cleanup leaves it). Inferred: the unload
unlinks references into another file; then `P`'s own references may be cleared the same way. The commands below log
`T+0x88`, `R+0x60`, `actor+0xf0` and each of `P`'s references before the release, after the unload, after
`arenarestore` and at the request, which settles it in the next live run. `P`'s vtable is not pinned (logged at the
hold).

**Implemented (fake memory only).**

- `arenakeep 1` reads the boss actor's `actor+0xf0` before the release (else the territory's by the rule), holds one
  reference on `P` and on each object `P` names at `+0x28` .. `+0x58`, and records the slots that named them
  (`T+0x88` or `R+0x60`, and `P`'s own). A titan without `P` is not held.
- `arenarestore` sets each recorded slot that reads null again to its held object, with one more reference for the
  slot; a slot that names another object, or whose object is no longer held, is left alone. `arenadrop` nulls those
  slots again and gives their references back while the slot's owner is still the object it was, then gives back the
  holds.
- `catcherfar`, for a whale or titan, with or without S 2: refused before the request when the territory names no `P`
  (a whale also needs `P+0x28`), unless it is a titan whose `P` `arenakeep` still holds; refused when the held `P` lost
  a reference it had in the arena. After the request and still inside the command, so before the game updates the new
  actor: `actor+0xf0` is read; a titan's null one is set to the held `P` when the territory names none (the value the
  game stored on this boss's actor in its arena); if it is still null or unreadable the new actor is released at once
  (`0x22fbd10`), the fight is refused and the territory stays borrowed for `catcherfar_drop`.
- `catcherat` / `catcherat_move` on a loaded whale or titan territory: the same refusal before the request, and the
  same release of a new actor without `P`.
- `catcherkept` logs the held `P`, both references, how many recorded slots differ from the arena and whether a
  fight would be refused.

**Required live evidence (not run here).** The held-arena route of the previous section. After `arenakeep 1`:
`parameter resource 0x... (actor+0xf0; ... T+0x88 ..., R+0x60 ...)` with one of the two equal to it, and holds for it
and its references. After the unload, `catcherkept`: which slots are null. After `arenarestore`: `was null after the
arena's unload: set to the held ...` for those, and `a fight can be made`. At `catcherfar`: `the territory names
0x...` equal to the held one and `new titan actor ... parameter resource (actor+0xf0) 0x...` non-null, then no fault
for at least 60 seconds of the fight. Unknown until then: whether the fight is functional with the restored
references, and every item listed as unknown in the previous section. A fight refused after its request leaves the
game's fight record active with no catcher; `catcherfar_drop` refuses while it is.

### Private-room exit event

Engineering reference for the `puppet.cargo` command `roomexit [X Y Z] STAMP` and the held-arena route. **In development,
2026-11-23**: static analysis of the pinned executable and fake-memory coverage. Live: the event is accepted and the
game reaches gameplay, but the event alone leaves the porter at the room's place (next section).

**Native preparation.** `0x341baf0(GF, true)`, `GF = *(image+0x7c0d6c0)`, sets byte `GF+0x4e` to 1 and clears
`GF+0x4f` when set. With false it sets `+0x4e` to 0 and `+0x4f` to 1. These are latches, not player-data allocation:
the room leave callback `0x3415500` tests `GF+0x4e` at `0x34155ba` before clearing the local player's `+0x322` byte;
`0x341a320` consumes `GF+0x4f` and clears that player byte on a later update. The preparation itself reads no player
and constructs no model table. The exit caller at `0x33e6074` also sets bit 2 of byte `control5+8` first:
`control5 = 0x2698090(0x283ebe0(), 5)`. `0x2698090` reads `*(entity+0x5370)[5]`. The entity getter resolves local player
index 0 (`0x23c60b0`: manager `*(image+0x7bc7568)`, records `+0x38/+0x40`, record index `+0x88`), then the weak pointer
`*(*(record+0x70)+0x330) - 0x20`. `roomexit` walks these fields with guarded reads and preserves the other control bits.

**Event layout and delivery.** `0x33bac50(*(S+0x60), &event, true)`, `S = *(image+0x7c0aff8)`, uses a 0x1c-byte
descriptor, not three adjacent integers:

| Offset | Size | Value |
|---|---|---|
| `+0` | u32 | `0x52015c68` |
| `+4` | u32 | `0x303767f9` |
| `+8..+0x17` | 16 bytes | zero payload |
| `+0x18` | u8 | 0 |
| `+0x19` | u8 | 1 |
| `+0x1a` | u16 | reserved; the mod initializes it to zero |

The word `0x100` in the native call sites is at **`+0x18`**: bytes 0 and 1. The dispatcher tests its third argument,
not an event count. True takes its `receiver+0x10a0` lock and calls `0x33c4ac0` when `event+0x18 <= 1`; that calls
`0x33fe7b0(GF, event)` unless the delivery byte is 1. `0x33fe7b0` broadcasts synchronously to virtual `+0x48` on the
GF listener list (`count +8`, pointer array `+0x10`). False instead calls `0x33b4c30`, which copies 0x1c bytes into a
150-entry deferred buffer at `receiver+8`, count `+0x1070`. The native exit uses **true**, not that buffer.

**Room receiver.** The constructor `0x34089a0` creates 17 flow listeners; array element 1 has vtable `0x3ed5140`,
owner GF at `+0x80`, virtual `+0x48 = 0x340d6b0`. That handler requires GF mode bit 25, listener `+0x14` bit 0,
event `+0x19 == 1`, the two hashes, and no exit already pending (`+0x90` bit 0). It sets that bit, clears its
substep `+0x8c`, and schedules state **2** at `+0xb4`. `roomexit` checks this receipt after synchronous delivery.
Its state callbacks (`0x3412950` installs table `0x4de87f0`) are `0x3419480`, `0x341aba0`, `0x3416fe0` for states
0, 1, 2. The room update enters pending states through `0x341bb10`. State 2's update calls `0x271d930(0x283ec30())`
(local-player cleanup) and changes listener scheduler bits `+0x14` from `0x400` to `0x800`, letting the flow finish
its native leave sequence. After acknowledgement the command calls `0x33bbe50(*(S+8), false)`, as `0x33e663e` does;
this clears the requested `StayPrivateRoom` state bit 39. It does not report world arrival.

**Direct-exit failure.** The old `0x3411950` exit marks byte `+3` of a flow request descriptor, scheduling removal
directly. It bypasses the room listener's exit state, its player cleanup, and the caller's control/latch preparation.
At the observed fault, `0x27ea61c` dereferences `player+0x207c8` without checking it; the next read is its `+0x28`
array indexed with a 0x20-byte stride. Unknown: which allocation/teardown produced the null table, or whether the
new route prevents that fault in every transition. The command logs the table pointer but does not fabricate it
or claim that `0x341baf0` allocates it. `privateroom 0` remains refused; `privateroom 2` remains the separate unsafe
direct-exit experiment and is not part of this route.

**Command guards and ordering.** `roomexit` requires a destination (below), `puppet_probe`, the validated game thread, no vehicle, known
current/next UI flags with `PrivateRoom` and `StayPrivateRoom`, no busy/figures/cutscene/load/pause/mission-cancel
flags and no open/unknown menu page. Fact 12 must be known and zero; no armed replay, blackboard-ready flag or replay
id in running/queued/deferred mission lists. The room listener must have its pinned vtable, owner, mode and handler,
be active in state 1 with no pending transition/exit. Native entry signatures and the necessary memory chain must
match. A restored or borrowed arena refuses the exit: keep its data dormant. Checks precede the control write and
preparation, whose latch result is checked before dispatch. A missing acknowledgement refuses without an automatic
retry or direct-exit fallback. Every guard and native receipt is logged; a partial native operation cannot be undone.

**Held-arena order.** `catcherkeep T`, `arenakeep 1` (actor release and verification are inside this command; there is
no separate `arenarelease` command), native replay exit, settled room, `roomexit X Y Z` and its `landed` line, confirmed settled open-world
gameplay with fact 12 zero, `arenarestore`, body link loaded, `catcherfar X Y Z T`. Restoration now refuses in the
room or during loading/replay/events. It resolves the **current** catcher/actor managers, checks that no borrowed
territory/fight is active, validates all held object identities/references, and refuses a foreign or unreadable scene
record before re-listing. It holds no room-specific manager pointer. The held object collection retains allocated
objects; restoration registers the territory/unit only, not every path/controller manager of the original scene.
Unknown: whether that is enough for whale paths and titan controllers in the world. A loaded body link alone does
not prove functional AI. Native listing may stream asynchronously; `catcherfar` retains its body/pool/recreation
guards. End the fight (`catcherat_end 107` for a boss that does not leave) and verify inactivity before
`catcherfar_drop 0`, `arenadrop`, `catcherfar_drop 1`.

### After the exit event: where the porter is, and the landing

Engineering reference for the landing of `roomexit [X Y Z]` and for `roomexit_state` (`mod/roomexit.h`).
**In development, 2026-11-23**: static reading of the pinned executable, two live runs of the exit without a landing,
fake-memory coverage of the landing. The landing itself has not run in a game.

**Live re4, re5 (2026-11-23): the exit event alone.** From a room entered by a boss replay's end (the room save,
`PrivateRoom+StayPrivateRoom`, listener exit flags `0x2`), the event was accepted and the game reached gameplay
(`AllowPathRecord`) with no cutscene and no load. Seconds later the porter died (the dead bit, then `PlayerDied`), went
through the seam (`Cutscene+KnotSpace`, a load) back to gameplay, died a second time, and after the second return stood
still at about (-475, 261, -15): under the terrain, in the room's outfit. A player teleport 1.6 km away then started a
load of its own and left him 382 m above the asked height, not falling. So: gameplay comes first and the deaths after
it; the seam is the game's ordinary handling of a death, not a path the exit takes. What killed him is **unknown**
(inferred: the room's floor is gone once the room unloads, at a place under the map); why he no longer fell after the
second return is **unknown**.

**Established: the event does not move the porter; its senders do, afterwards.** Both senders of the pair are states of
script nodes, and each does the move itself once the room is gone:

- `0x33e5e80(node, u8 phase)`. Phase 0 (`0x33e604d`): the facility `0x2c57350(M, node+0xbc)`, `M = *(image+0x7bf4960)`;
  the control bit, `0x341baf0(GF, 1)`, the event; then `0x26b99c0(P+0x5890, facility)`, `P = *(image+0x7be7980)`.
  Phase 2 (`0x33e5ebb`), each update: only when `GF+0x58` bit 25 is clear and the loaded-scene tree is ready
  (`0x2414450(0x33aab80(*(image+0x7c0b000), 0, 2))` and its byte `+0x2e8 == 3`): the facility's transform (`+0x40`, 3 f64
  and 9 f32) with its height replaced by the constant 70.0 (`0x3de1480`); when the facility's area (`+0x38`, u16) is the
  streaming manager's current one (`*(image+0x7ae90e8)+0x48`) the local player's entity is teleported with ground
  placement, `0x235a010(*(0x23c60b0(*(image+0x7bc7568), 0)+0x70), &transform, 1, 0)`; otherwise `0x32c86c0(streaming,
  &transform)`, byte `streaming+0x98 = 1` and the area change `0x341f2e0(GF, area, facility id, -1)`. Then a fact is set
  and the node moves on.
- `0x33e6430(node, 2)`, a state machine at `node+0x88`. State 0: the current area and the current facility's id
  (`0x2c52fe0(M)+0x30`) are saved, the control bit, the event, `0x33bbe50(*(S+8), 0)`. State 1 waits for `P+0x206d3`
  bit 2 clear, `GF+0x58` bit 25 clear and the same scene-tree test, then teleports the same entity to the locator
  `*(node+0xc0)+0x20` with ground placement, or (another area) calls `0x33cb320`. State 2 waits for the fade and the
  streaming (`0x26303b0`, `0x33dfb90`).

`0x2414450(n)`: byte `n+0x2e8 == 3` and the same for every child (`n+0x1e8` count, `n+0x1f0` array).
`0x33aab80(X, 0, 2)` is `**(*(X+0x28)+0x38)` when the count at `*(X+0x28)+0x30` is above 0. The room listener's own
exit state (2, `0x3416fe0`) clears player state only (`0x271d930`): no position, no load. The command sent the event
and nothing else, so the porter stayed where the room was.

**Established: the room's facility.** `0x26b99c0(P+0x5890, facility)` stores the facility's id (`+0x30`) at `P+0xfeb0`
and its actor handle (`+0xc0`) at `P+0xfeb4`; with no facility, `0xffffffff` and `0x1fffff`. Callers: the delivery
terminal's entry into the room (`0x289d165`, beside `0x3411950(GF, 0x3a1bb216, -1, facility)`), the first script node,
a player action (`0x27da9bf`, hash `0x48ad13a5`) and `0x2762f94`. `0x2c57350(M, id)` finds it by a hash table at
`M+0x572e28`, else by a walk of the construction list (`M+0x56a258` count, `M+0x56a260` pointers, id `+0x30`).

**Established: other receivers of the action hash.** `0x303767f9` is also a player action (the action filter
`0x26a1ea0`, the action table at `0x26c3c2c`). The terminal mode (flow listener vtable `0x3ed5290`: its enter
`0x341f110` sets `GF+0x58` bit 0 and game state `TerminalOperation`; its handler `0x340d7f0`) takes it with event kind
`0x123f3226` and goes to its state `0x27`; a third listener (handler `0x33e2830`, `GF+0x58` bit 28) takes it with kind
`0x7f493027`. The private-room listener answers kind `0x52015c68` only. Both the room's and the terminal's enter set
byte `+0x322` of the local player's entity (`0x283ec30()`); the room's leave clears it unless `GF+0x4e` is set, and
otherwise a per-frame check (`0x339f750`) asks `0x341baf0(GF, 0)` once `PrivateRoom` and `TerminalOperation` are both
off, which clears it on the next flow update (`0x341a320`).

**Inferred, not read to the end:** the door's own exit (the player action) leads through the terminal mode at the
room's facility, which is where the game restores the porter's field outfit, equipment and control state; the event
route skips that. The functions that dress the porter for the room and for the field were not found. The porter's
control states are an array at `holder+0x5370` (the holder is `*(entity+0x330) - 0x20`, also `entity+0x5460`); the
current index is `holder+0x54b8` and entry 5 is the one whose bit 2 of `+8` the exit's senders set (its `+0x164` bit 0
is set by the room-entry action). Which index is field play is **unknown**: `roomexit_state` logs it.

**Implemented (fake memory only).**

- `roomexit X Y Z STAMP` or `roomexit STAMP`. The destination is the point given, else the transform of the room's
  facility (`P+0xfeb0` found in the construction list: guarded reads, no call). No destination, or one outside
  `|x|, |y| <= 16000`, `-500 <= z <= 3000`: refused before anything is written. That a facility's own place is walkable
  ground is **not established** (the script node replaces its height by a constant): give a point.
- After an accepted exit the landing waits, each tick on the game thread, for the game's own three conditions (`GF+0x58`
  bit 25 clear, `P+0x206d3` bit 2 clear, the scene tree ready; all read, none called) and for a UI without
  `PrivateRoom`, `StayPrivateRoom`, a load, `GameOver`, `PlayerDied` or `PlayerFainted`; then moves the porter once with
  the game's player teleport and ground placement (`0x2634f00(player, &transform, 2)`: `MsgDismount`, then the entity
  teleport the nodes call). 90 s without the conditions: `landing expired`, nothing moved. Another area is not handled
  (the nodes change area with `0x341f2e0` / `0x33cb320`): the teleport's own load did come up live for 1.6 km.
- 4 s after the move, and after any load: `ROOMEXIT landed: porter at ..` with the distance from the destination and
  one of `at the destination`, `NOT at the destination`, `NOT on the ground (lifted or hanging)` (more than 2.5 m above
  it), `below the asked height`; then the `roomexit_state` lines.
- `roomexit_state STAMP`, read only, in the room or the world: the flow's modes and latches and the room listener; the
  room's facility (ids, object, type, area, place); the player data's busy byte, `+0x560e`, `+0x560f`, `+0x10380` and
  model table; the porter's entity, its room/terminal flag (`+0x322`), `player+0x16c`, the control state index, entry
  5's `+8` and `+0x164`, his place; the streaming manager's area, `+0x98`, `+0xa0`, the scene tree's root; and whether
  the landing would fire.

**Required live evidence (not run here).** In the settled room: `roomexit_state` (the facility line names the facility
the room belongs to; note the control state index and the porter's place: the room's physical place). Then
`roomexit X Y Z` with a point on open ground in the same area: `ROOMEXIT destination`, `accepted`, `landing armed`,
within seconds `ROOMEXIT landing: room mode off, the porter at .. goes to ..`, no `PlayerDied`, no dead bit, and
`ROOMEXIT landed: .. at the destination`. In the state lines after it: flag `+0x322` 0, the control state index
different from the room's, modes without bit 25 and bit 0. A picture then shows him on the ground; whether he wears
the field outfit is the open question this run answers. If he hangs, or the flag or the index stay at their room
values, the field state is not restored by the event route and the terminal-mode exit has to be read next.

### A held arena across a save load (2026-11-23, static + fake; UNVERIFIED live)

The room exit lands the porter in the room's outfit without equipment, so the other way to the world from the settled
room is a save load: the save's own place and state. What the mod's code does with a held arena at a load, what was
added, and what only a live run can tell.

**What a load does to the held set, by the code.** Nothing. `FarState` (the kept territories and unit resources of
`catcherkeep`, the arena objects of `arenakeep`, the parameter references, the listings `arenarestore` made, a far
fight's borrowed territory) is the mod's own, and a load forgets none of it: the "another world" handling only forgets
the MULE ids and the last catcher fight (`Made`) and the warrior ids. No territory is looked up by a key after a load:
every entry is the address of an object the mod holds an engine reference on (`+0x18`), and each use first checks that
it is still that object (`intact`: the vtable, the UUID at `T+0x8`, the resource at `T+0x70`, its vtable and UUID, both
counts above 0; an arena object: its vtable and a count above 0). The arena's territory is part of the replay's arena
file, not of the open world, so a world load makes no new one to find; if the held one is gone there is nothing to
list, and `arenarestore` leaves it alone with the reason. What a load does change is around the held objects: the
catcher manager's list (`C+0x308`) and the actor manager's units belong to the new world, so a listing made before a
load and a far fight are the old world's.

**Added.**

- `farWorld`: while something is kept or held, the mod follows the world (the load and Game Over flags, the porter
  entity, the catcher manager) and at each new world logs `SPAWN held set after world change N (a load)` with
  `catcherkept`'s census: every kept territory intact or why not, every held object the same or not, listings that
  went with the old world. A load that reuses the old addresses is still seen (the flags). It writes nothing.
- `arenarestore` after a load: the same held territory is listed in the new world's manager. A listing receipt from
  before a load is used again, not doubled (one cleanup at `arenadrop`). A territory of the new world's own list with
  the kept UUID (another object: that arena is loaded here) refuses the listing: never two of one.
- `catcherfar` on a whale or titan takes the body data only as an object: the link loaded and what it names a
  `GameActorSpecificData` (vtable `0x3cfbc38`) with a count above 0 (live re6: the re-streamed body read so, 2
  references). A handle that only reads as loaded is refused.
- `roomload N` (lab, `roomexit.h`): the game's own load of a save while a game runs (`0x3668f00` after `0x26376e0`,
  "Saving and loading on request"), asked from the settled room. `puppet.story load N` refuses there (it needs the
  porter in the world). Guards: the room exit's (lab, game thread, no replay running or armed, settled UI with
  PrivateRoom and StayPrivateRoom now and next frame, no menu page), nothing of a held arena listed or borrowed, the
  save system readable and idle, a named type (1, 2, 4) and a numbered slot (0..22). No landing: the save's own place.

**Established live elsewhere.** Objects held with one extra reference each were the same objects, references 1, after a
replay was left through the pause menu, Return to Title and the title's load of a world save (live ww1, ww2: a warrior
unit resource, its config objects and body data). The titan's held arena was the same after the replay's Game Over and
the room (ak1), was listed again and re-streamed its body (ak2), and fought in the open world after the room exit (re6).
In re6 the titan's replay was itself left through Return to Title and the title's first row, a save load (it loaded the
replay's own checkpoint, then Game Over and the room): the kept territory, its unit resource and the held arena objects
were the same objects after it. So the held set crossing a title load is measured for the titan too; a load that ends
in the open world, and the restore there, are not.

**Assumed, each for the live run.** (1) The kept territory and its unit resource survive a load asked while a game
runs (`roomload`, `puppet.story load`) as they survive the title's; `catcherkept` after the load says so before anything
is used. (2) The restore
request made in the room is taken: `0x362d750` refuses silently unless the module is in a running state, and the
private room has no load menu of its own; when no loading screen follows, the way is `roomexit` and then `puppet.story
load N` from the world. (3) The body-data link of the kept unit resource (`R+0x38`, a handle of the streaming manager
`*(image+0x7ae90e0)`) is still a valid handle after a load and streams again when the territory is listed. (4) Nothing
the held scene's objects point at without a reference went with the old world (the same risk the room exit carried and
passed in re6). (5) The new world's catcher manager takes the old territory (`0x2a1cc50` lists any
`DSCatcherTerritoryLocator` with a resource; nothing of the manager is kept by the territory).

**Required live evidence.** Titan replay, `catcherkeep 3`, `arenakeep 1`, the replay's end, the settled room,
`roomload N` of a world save (`ROOMLOAD asked`, a loading screen), world gameplay with the porter standing at the save's
place in his field outfit; `SPAWN held set after world change`, `catcherkept` intact with the same addresses,
`arenarestore` (listed 1, unit free 1, the parameter references set), the body link loaded, `catcherfar`, the fight
observed, `catcherat_end 107`, `catcherfar_drop 0`, `arenadrop`, `catcherfar_drop 1`, no fault record.

## A catcher fight left running when its area unloads

**Evidence:** one crash dump of a live two-player run (2026-11-23; registers and stacks only, no heap) and static reading
of the executable. The cause below is the reading that fits both; the freed object itself was not seen.

The crash: a visitor's game showed another player's catcher fight with a fight of its own (fights.h), the visit ended
as lost, the copy stayed active, and about 15 s later the porter was moved 620 m away by a lab command, which started a
loading screen. Access violation reading `0x4325ecd0` at `0x2ac8457` on a worker thread (entity update job: `0x2402797`
-> `0x234d9a8` -> the message call at `0x237c5c0`), the main thread waiting for the job. One run in five with the same
steps.

From the dump: `rax = 0x4325ec38` (the faulting read is `[rax+0x98]`), `rcx = rdx = 0`. The value is not a heap
pointer of that process (heap objects in the same registers are `0x497........`); as a float it is 165.9.

From the executable:

- `0x2ac8457` is in `0x2ac7fb0`, the update handler of `DSStrandingRubbleEntity` (type record `0x4c0ab00`: name at
  `+0x40`, message table at `+0x78` -> `0x4c0ad40`; the entry `0x4c0ad68` is the thunk `0x2ae7870` to the handler). The
  rubble is, by its name, the debris a catcher fight raises.
- `0x2ac8439..0x2ac845f`: `r = 0x29be0f0(*(C+0xc0))` with `C = *(image+0x7bee060)` (the catcher manager); when `r` is
  not null it reads the float `r+0x98`. `0x29be0f0(P)` returns one of `P+0x38..+0x58` by the level `0x2e1ef10` returns
  (0..4) and dereferences `P` without a check. It is the only reader of `C+0xc0` through the global.
- `C+0xc0` has two writers in the catcher manager's code (`0x29f12c0..0x2a2ffff`): the constructor (`0x29f1333`, null)
  and the fight request `0x2a01b00` at `0x2a022e2`, only when no fight record exists yet (`C+0x88 == 0`): the picked
  territory's parameter object, `T+0x88` or else `*(*(T+0x70)+0x60)` with `T = C+0x328` (also copied: its bytes `+0xb5`,
  `+0xbb` and `+0x90 == 1` to `C+0xc8..+0xca`). The store takes no reference. Correction (2026-11-24,
  [several bosses](../research/multiple-bosses.md)): it has a third writer, `0x2a6dd3c` in `0x2a6d920` (a catcher
  entity registering its own record, same first-record rule, from `actor+0xf0`), and it **is** cleared: the manager
  update (`0x2a726be..0x2a726d5`) zeroes `C+0xa0`, `C+0xc0` and `C+0xc8..+0xca` once the last record is removed and
  `C+0x268` is 0. With several fights it stays the FIRST fight's parameter until every record is gone, so the first
  fight's boss data must stay loaded that long (the mod's `multiboss::firstData` refuses its give-back until then).
- `C+0x328` is the territory the last request picked (one field, overwritten by every request); each record keeps its
  own at `+0x30`.

Read together (**inferred**): `C+0xc0` points into the data of the territory the running fight was started on. The game
keeps that data loaded while its fight runs, because the porter cannot leave the area without the fight ending. Moved
out by a command with the fight still active, the area's data is unloaded while the fight's rubble entities still
update; one of them read the parameter object's level slot from freed and reused memory. Whether a rubble entity
updates in that window is a race (the same steps passed four times in five).

**Unknown:** what freed the object and when (the dump has no heap); how long rubble lives after a fight ends by the
catcher command 1; whether the other player being moved at the same moment matters (in the crashing run both were moved
together; in the passing runs the visitor alone or second).

What the mod does: a fight it started as a copy never outlives the visit. `fights.cpp` sends the copy back (catcher
command 1, the new cleared sphere taken out by the keep-clear window) when a visit ends without a clear, at the first
look with the porter in play; and a convoy trap's `catcherat_end` for a visitor ends the copy (it was refused before:
"no catcher fight made here", because the copy was not started by `catcherat`). Not covered: a porter moved out of an
area by a lab command while a fight of any kind is still active there. End the fight first and wait for its end.

## Vehicle body promotion

Target: Steam Director's Cut build **13300582**, executable SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
Static disassembly of that image, following the research branch's `research/vehicle-spawn.md` lead.
Live evidence and remaining checks: [Debug menu](../docs/verification/tools.md#debug-menu).

| RVA / member | Static evidence and use |
|---|---|
| `0x22f6e90`, `void(actor*)` | Complete 41-byte routine: checks live `+0x20`, calls actor virtual `+0x100`, tests AL, writes native LOD `+0x24=2`. Vehicle update calls it at `0x2f97dfa` and `0x2f98315`, with actor in RCX and EDX zero; the callee does not consume EDX. |
| `0x2f72cc0`, actor virtual `+0x100` | Reads `actor+0x68`; when null, RCX=actor and `call 0x2f68b70` at `0x2f72ce6`, no other arguments prepared. Reads the entity again and clears entity `+0x560` bit `0x80` if present. Returns AL=1 even with no entity. **Calling the LOD wrapper before checking body creation can therefore publish LOD 2 with no body.** |
| `0x2f68b70`, `void(actor*)` | Saves RCX as actor; no incoming RDX/R8/R9 or stack argument is consumed. Other direct caller `0x2f72f16` and tail caller `0x2fa88b3` also pass just actor in RCX. At `0x2f69005..0x2f69051`, RCX=`actor+0x10` unit, RDX=`actor+0xc`, R8=EntityResource, R9=constructed transform, call unit virtual `+0xc0`. Entity back-link at `0x2f6905a`; actor reference assigned by `0x22f8a10` at `0x2f6922a`. The existing creator completes the native activation; no separate display creator is called. |
| `0x3e26070` / `0x3e26a48` | Bike/truck actor vtables, respectively; both `+0x100=0x2f72cc0`. Resource selector `+0x148=0x2f6c740` / `0x2f6c780`. For source 2 and ordinary variants both select the default resource route. Variant 7 is excluded from this probe. |
| `0x3e261c0` / `0x3e26b98` | Bike/truck unit vtables; `+0xc0=0x22f71e0` (registered body creation), `+0x118=0x22f72d0` (resource factory/transform). Actor must still belong to this unit and its bounded `+0x40/+0x48` pool. |
| `0x1dde990`, `resource*(reference*)` | Reads header `*reference`; header `+0` gives owner, header `+8` bit 59 means loaded, owner `+0x20` gives resolved data. The probe checks those reads before calling this existing resolver. No loader or resource UUID is fabricated. |
| unit resource `+0x38` / data `+0x38` | DefaultSpecificData reference / EntityResource pointer. Body resource vtables `0x3e246b8` bike and `0x3e266b8` truck. These are class tables, not asset ids. Model/collision dependency readiness beyond this native resource chain remains unknown. |
| `0x262a860`, `u16(sceneManager*)` | Vehicle creator at `0x2f68c19..0x2f68c2c` passes `*image+0x7be6318` and compares AX with actor `+0x1a4`, returning early on mismatch. Probe checks equality and refuses scene `0xffff`. Getter first uses the override at `*image+0x7ae90e8`, otherwise manager `+0x420` through `0x1ddda50`/`0x32ca670`. |
| entity `+0x8a8` / `+0x898` | Must equal actor / actor `+0xb0`; check both and the typed entity vtable before finishing LOD, then read back again. |

`vehiclebody.cpp` fingerprints the complete LOD wrapper, the vehicle virtual entry through its direct creator call,
the creator entry and unit `+0xc0` call/back-link store, scene getter and reference resolver. The existing sampler
already requires the supported image identity; actor/unit vtables and indirect slots are also checked here.

The experimental sequence is: observe the request's **new**, exact-id actor within 3 m; validate live, body-less
LOD 0/1, source 2 and unused, ordinary resource selection; validate the pending spawn record below; refuse locators,
other state, parking controllers,
attachments and release-pending actors; validate loaded resources and current scene; call `0x2f68b70(actor)` once;
read a typed entity and both back-links; only then call `0x22f6e90(actor)` to finish the game's transition; read LOD,
reference, class, links and source bits again. The wrapper now sees an existing entity and does not create a second one.
Missing preconditions or a failed body creation cause refusal, without another attempt or a raw LOD store.
There are no explicit save, strand, garage/list or cleanup writes in this addition. Native construction can change
vehicle state and trigger the game's existing persistence behavior; the original online request can already be saved
within 150 m. An allocation failure inside the game's creator, partially constructed body lifetime, streaming/LOD
reversal and driving remain unknown.

The existing debug gate additionally requires `puppet_probe`; ongoing promotion checks the independently verified
game-thread context, healthy porter, loaded world, no ride, menu or event. The opt-in parked path uses the same
sequence only with `puppet_probe`. Each request has at most one body attempt and one LOD finish. `VEHICLEBODY` logs
native steps immediately and sampled LOD, entity/reference, source bits and id every second through 20 s, even when
a body appears early. Porter changes discard requests; gate loss permanently cancels promotion while observing.
Fake-memory tests cover guards, exact-id/new-actor selection, call order, failure without promotion, readbacks,
cadence and deadline; each protection family has a `MUTANT_VBODY_*` mutant in the focused `vehiclebody-test` target.

### Pending spawn record and refusal diagnostics

Static inspection of the same hash establishes that refusing every non-null `actor+0x140` rejects the normal
spawn path:

- Actor spawn virtual `+0xb8` is `0x2f6ccc0` for bike, `0x2f6d730` for truck. Both call shared spawn
  `0x2f6da80`, then allocate `actor+0x140` if absent: `0x2cd4c80(4)` at `0x2f6cce5` for bike,
  `0x2cd4c80(3)` at `0x2f6d755` for truck. Neither requires an existing body.
- The allocator zeroes a `0xc8`-byte record, sets its type byte `+0`, initializes the entity reference at `+0x20`
  null, and sets `+0x88` bit `0x20` for type 4 (not type 3). Spawn copies the actor's numeric id to record `+0x38`,
  request position/rotation to `+0x40..+0x7b`, and calls `0x2cb27a0(record, false, 2)`, which **sets** `+0x8c`
  bit 2 (`0x2cb27bb..0x2cb27cd`). The direction of this boolean matters: true clears the bit.
- Truck spawn creates component entries with counts `0x100` and 10 (`0x2f6d7a4..0x2f6d7c7`); bike creates 12,
  or 44 for variant 8 (`0x2f6cd42..0x2f6cdab`). `0x2c4b340` adds these to record `+8`. Variant 8 also sets
  record `+0x88` bit 3. Used count `+0xc` stays zero in this fresh path.
- Body creation **consumes/binds** this record rather than clearing the actor pointer: `0x2f69061` reads
  `actor+0x140`, `0x2f69086` binds it to the entity component, `0x2f6908b..0x2f690ae` assigns record `+0x20`
  the entity reference, and `0x2f690ba..0x2f690d0` calls `0x2cb27a0(record, true, 2)` then `0x2c47b60(record, 0)`.

The guard now requires a readable, aligned pending record, the bike/truck type and initial component count,
zero used count, null entity reference, matching actor id and full transform, the exact initial `+0x88` flags,
and pending mask `+0x8c == 4`. Other records still refuse. No record field is written by the guard; the native
creator owns the transition. Locator `actor+0x18`, parking `+0x148`, attachments count `+0x160`, attachment id
`+0x158` (empty `0x1fffff`) and release `+0x19e` bit 3 retain their checks. All raw fields/offsets are logged before
validation, and a refusal lists **every active condition**, including mismatching record fields. Focused fake-memory
tests cover the pending record with LOD 0, null entity/reference and source `0x20001000`;
`VBODY_STATE` and `VBODY_DIAGNOSTICS` extend the existing mutant family.

## Human inventory and warrior reinforcement commands

Engineering reference for the game-thread commands in `puppet.cargo`. The implementation follows steps 1 and 2
of [Higgs and Cliff in the open world](../research/human-bosses-open-world.md). Live creation, warrior AI and
resource availability outside the battlefield remain unknown. No human boss or warrior trap is enabled for jobs.

| Command (append the current command stamp) | Operation | Refusal |
|---|---|---|
| `humaninv` | One line per registered human/warrior resource, pool actor and readable mission/scene item | Requires the lab command interface, validated game thread and a loaded world; private room is allowed |
| `warriorat N X Y Z [0xRESOURCE]` | Request 1..8 battle warriors, then move them around the point | Requires one unambiguous loaded `Warriors_Battle` resource/unit, body data, capacity and a valid patrol path |
| `warriorrelease` | Release only actors recorded by `warriorat`, then remove their reinforcement bookkeeping | Refuses stale identity, camp ownership, unreadable/inconsistent lists/maps or unconfirmed native release |

The F7 **Enemies (MULEs, BTs, terrorists)** table has all three commands. With no resource address, `warriorat`
requires exactly one candidate; otherwise copy the full resource address from `humaninv`. A particle warrior
(`MuleType 3`), ordinary MULE, friendly porter or terrorist resource is refused. Counts are exact requests:
insufficient space refuses the request rather than silently reducing it. The command owns at most eight actors.

### Read and request contracts

The host sampler retains the supported-executable hash check. Native adapters check the existing reinforcement,
lookup, release, registry, free, map-erase and teleport signatures. Reflected class checks read the eight-byte
`lea rax,[rip+descriptor]; ret` getter through the object's vtable; they do not execute arbitrary virtual methods.
The warrior unit is exactly `DSMuleGameActorUnit` (`0x3db71b8`); its resource descriptor is `0x4c0dc60`, type byte
`+0x58` is 4, pool actors have vtable `0x3db7078`. Human unit tables are `0x3e2b878` (Higgs) and `0x3e2a8b0` (Cliff).

IDs encode kind, not manager-array position. Inventory and warrior movement/cleanup use native `0x22fa980`,
checked against the selected unit's actual pool pointers and each actor's stored ID. The fake world deliberately
puts a kind-1 warrior unit at array position 2. Inventory runs independently of `storyboss::readLocal`, including
when `BossBattle` and replay fact 12 are absent. It neither changes global game-state bits nor starts sharing an
encounter. Group identity and the ordinary MULE reader's locator requirement remain outside these commands.

Preflight requires a nonzero, unique full resource UUID; readable config (`+0x60`), unit config (`+0x68`) and
variation pointer (`+0x80`, null means the native default); nonnull config objects must have readable type getters.
The body-stream handle at `resource+0x38` must resolve through its loaded flag to exact `GameActorSpecificData`
(`0x3cfbc38`) with a readable entity resource at `data+0x38`. Every pool slot must be readable, have the exact
actor class and consistent kind/index/ID, and report its live byte. Capacity includes both free pool slots and
`ReinforceMaxCount +0x78` less `unit+0x250`. An unreadable slot never counts as free.

Both the planner and native boundary check the selected resource's pool/capacity and patrol path. The path must
be exact `DSPatrolPath` (descriptor `0x4c1aa30`) with 1..4096 readable nodes and finite positions. Native
`0x2b2dce0` receives the selected resource as argument 6, its config as argument 7, null camp as argument 8,
identifier `coop-warrior`, and its variation as argument 10. Lifetime is disabled; timers remain 5..10 s. The output
is a real writable `IdList`, copied and freed through `0x19d5870`. The native request creates at patrol node 0
before the mod moves the actor; this is not an atomic creation at X Y Z.

New IDs must name slots that were free before the request. Ownership is recorded before movement, so a movement
exception leaves an actor available to `warriorrelease`. The ledger is separate from `mulerelease` and all job
keys. Cleanup validates the unit/resource UUID, pool pointer and native actor identity, rejects camp associations,
checks every list/map, releases the actor and confirms both native lookup and the live byte are gone. It then
erases the route entry and compacts IDs, identifier hashes and lifetimes together, as `mulerelease 0` does.
Loading/Game Over or a changed porter/actor manager invalidates the ledger without releasing old IDs in the new
world. Cleanup is allowed while riding or in an event, provided the world is loaded. Release before leaving the
battlefield; invalidation is not a resource-lifetime mechanism.

`humaninv` reports full resource UUIDs, type/actor tables, pool slot and encoded kind, native lookup, live/LOD,
body handle/flags/data/class, locator, human config/life/phase/battle points and reinforcement map slots. It asks
the existing read-only `missioncheck` adapter about 20615 and 25320 and reads replay fact 12. Mission scene registry
queries derive the descriptor from the known `DSMissionSceneResource` table (`0x3ebe9e8`); they do not use the
older approximate descriptor address. Scene references and activation/unloading fact pointers are reported;
`scenefact 0xSCENE 2` reads the activation value separately. Unregistered resources, scene ownership, navigation,
weapon/target state and warrior component identities are explicitly unknown. The registry's completeness for
mission-scene resources is unknown; an empty result does not prove no scene exists.

### Live acceptance sequence

Run on one disposable copy with enforced network policy and isolated saves. Append its current stamp to each
line. Use `pad.script` for all room/menu input. The sequence below is a proposed test, not live evidence.

1. In settled ordinary terrain, send `humaninv` to `puppet.cargo`, followed by `missioncheck 20615` and
   `missioncheck 25320`. Save the resource/actor inventory, flags, fact 12 and mission gates. Send
   `warriorat 1 X Y Z` using a measured nearby ground point: if no exact loaded battle resource exists, it must
   refuse before the native request. Record that result; do not turn a normal MULE resource into a warrior.
2. Enter a private room normally and wait until controllable (`StayPrivateRoom` observed since room entry).
   Open **4 Examine Figures** through `pad.script`. Send `bosses.replay_here 36` to `puppet.debug`; this sends
   packed code **292**, Cliff WW1, mission **25320**. Wait for the introduction to end and a loaded, controllable
   battlefield. Code 292 previously contained soldiers and `BossBattle` + `WW1`; the exact battle resource UUID,
   config and variation still must be established by `humaninv`. Do not use `missionstart` as a substitute for the
   room preparation. If there is no loaded type-4 resource/body or no usable patrol path, stop at the refusal.
3. Send `humaninv`. Select the resource of a real battlefield soldier with `MuleType 4`, confirm its full UUID,
   config/variation/body-data chain and at least one free slot. Choose a safe ground point from measured process
   state in the same battlefield. Send `warriorat 1 X Y Z 0xRESOURCE`. Expect one new ID in that exact unit,
   native lookup equal to its pool actor, live byte 1, and ID/hash/lifetime/route entries. Confirm from process
   state that its LOD-2 body realizes with warrior components and the expected weapon. Then measure movement,
   target and direct attacks independently. A returned ID or a normal MULE body alone is not a pass.
4. Send `warriorrelease` before ending the replay. Assert native lookup null, live byte 0, absence from ID/hash/
   lifetime arrays and camp/route maps, and a free slot. Repeat one creation/release to establish pool reuse.
   A failed release must preserve bookkeeping and report refusal. Also check `mulerelease 0` leaves the warrior
   ledger untouched, and `warriorrelease` leaves mission-owned soldiers and ordinary MULE reinforcements untouched.
5. Return normally, wait for settled ordinary terrain, and send `humaninv` again. Record which unit/resource/body
   data disappeared. Attempt ordinary-terrain creation only if the same exact resource is independently loaded;
   otherwise require refusal and stop. No streaming hold/restore is implemented here.
6. For the human inventory control, repeat the settled-room/figures route with `bosses.replay_here 34` (packed
   **290**, Higgs, mission **20615**). After the introduction, `humaninv` must enumerate kind 20 from the actual
   pool and native lookup, even if its unit-array position differs. Cliff is kind 23. Additional Cliff controls
   are menu codes 37/38, packed **293/294**. Capture each inventory and its normal-return inventory separately.

Crash paths still requiring live gates are resource-dependent warrior body/component initialization, navigation
at the chosen patrol path and destination, and AI requests for Cliff/camp data. The known loaded-data checks do
not prove every streamed dependency remains resident or that a soldier fights without Cliff. Do not retain a
human arena, synthesize a locator, invoke Cliff summoning, force global boss/WW flags or test resource unload with
owned warriors still active. Higgs/Cliff creation, resource retention and group encounter identity are later steps.

## Warriors in the open world

Engineering reference for the `puppet.cargo` lab commands `warriorkeep`, `warriorkept`, `warriorrestore`,
`warriordrop` and `warriorbody` (`mod/spawners.h`), step 3 of
[Higgs and Cliff in the open world](../research/human-bosses-open-world.md). **In development, 2026-11-23.** Target:
Steam build 13300582. "Binary" below means read instruction by instruction in the pinned executable; "inferred"
means deduced and not read or run.
`warriorkeep`, `warriorkept`, `warriorrestore` and `warriorat` in the world ran in a game (2026-11-23): the unit was
made from the kept resource, its body data streamed again as a new object, the request returned an id, and the game
faulted when it realized that actor (see "The weapon ids a body needs"). The guard and the repair for that fault,
`warriorbody` and `warriordrop`'s undo of a restore have not run.

### What a warrior needs (binary)

| Item | Where | Evidence |
|---|---|---|
| Unit resource `DSMuleGameActorUnitResource` (vtable `0x3db4f58`) | `unit+0x80`; argument 6 of `0x2b2dce0` | Its destructor `0x2a9a920` releases `+0x80`, `+0x70`, `+0x68`, `+0x60` with `0x19f5e50` and tears down the stream reference `+0x38` (`0x1dda190`): the four are reference-counted objects the resource owns |
| Config `+0x60` | `actor+0xb8` | Setup `0x2aae2d0` takes it from the setup's `+0x58` or the resource and reads its `+0x20/+0x28` at once for every type but 2; no null test |
| Unit config `+0x68` | `actor+0xc0` | Setup reads its `+0x20`, `+0x24`, `+0x50` unconditionally (`0x2aae50c..0x2aae525`); a locator's `+0x108` would replace it, a reinforcement has no locator |
| Variation `+0x80` | `actor+0xc8` | May be null (it was null for the battle warriors seen live; the first 400 instructions of the setup store it untested and do not read it, the rest was not read) |
| Low-LOD data `+0x70` (`DSMuleGameActorLowLODResource`: two particle system references `+0x20`, `+0x28`) | not read by the setup | `0x2aa42e0(actor)` (called from the actor function `0x2aa2230`; a necrosis effect kept at `actor+0x3a8`) reads `*(*(unit+0x80)+0x70)+0x28` with no test of the low-LOD data (`0x2aa47fe..0x2aa480e`); a null `+0x28` is tolerated (`0x1bc7fe0` returns null). `0x2b385fa` tests it. So a warrior needs it non-null: `warriorat` refuses a resource without it |
| Body stream `+0x38` (`DefaultSpecificData`, a `StreamingRef`) | `actor+0xb0 = &resource+0x38` | `0x1dde990` resolves it: handle `h = *ref`, entry `*h`, loaded while bit 7 of byte `*(h+8) >> 52`, data `*(entry+0x20)`. `0x1de1350` says "no link" while the entry is null or both its `+0x10` and `+0x18` are null. The handle is a 16-byte block the reference owns (made by the type's constructor `0x1dd55f0`, freed by `0x1dda190`); the code reads it with no test, so it is never null in a live object |
| Body data `GameActorSpecificData` (`0x3cfbc38`) | resolved from the stream | Its `+0x38` EntityResource is what the body is made from; `+0x40` a second resource |
| Pending spawn record | `actor+0xe58` | Allocated by the setup (`0x2cd4c80(8)`), as for vehicles |
| Patrol path | argument 1 of `0x2b2dce0` | Used three ways only: matched by ObjectUUID against the loaded `DSPatrolPath`s of the world registry, node 0 (and 1) for the spawn transform, and its UUID copied into the id->route map (`0x2b2e642..0x2b2e653`). The other reader of that map, `0x2b2c8f0`, compares UUIDs to remove a path's reinforcements. So a warrior needs **no path of its own unit**: any loaded patrol path with a node serves the request. Whether the warrior's AI later wants patrol data of its own is not established |
| Camp | argument 8, null here | With a type of 3 or more the setup leaves `actor+0x350` null (`0x2aae3e8..0x2aae483`); real battlefield soldiers are reinforcements with a camp-map entry (live inventory) |

The actor's per-frame update `0x2acc610` reads none of these pointers (the MULE manager `*(image+0x7bf09d8)+0x7a8`
and actor flags only). The body's components read them once the body exists; that code was not read.

### What the replay's unload leaves (one live run, and binary)

Live (2026-11-23): `warriorkeep` inside the Cliff replay held six objects (unit resource, config, unit config, low-LOD
data, body data, body entity resource; variation and the body's second resource were null). After the replay was quit
and the save loaded, every one was still the same object with one reference, the mod's. The unit was gone, no unit
carried the UUID, and the resource's `+0x60` and `+0x68` read null: `warriorrestore` refused. The stream's state was
not read in that run (the old `warriorkept` printed "no link" whenever its first check failed).

- The cleared slots are the resource's reflected references: `MuleConfig` `+0x60`, `MuleUnitConfig` `+0x68`,
  `LowLODResources` `+0x70` (all `Ref`, flags 0x20), `VariationSetting` `+0x80` (`Ref`), and in the base class
  `DefaultSpecificData` `+0x38` (`StreamingRef<GameActorSpecificData>`). The count of 1 on each held object says each
  slot gave its reference back, as the destructor `0x2a9a920` would. The code that clears them at an unload was not
  found (the same happened to the titan's parameter references).
- Live, second run (2026-11-23): `+0x60`, `+0x68` and `+0x70` read null with their objects held, the stream was still
  linked, and the held objects' **own** references were null too: the low-LOD data's `+0x20` and `+0x28` and the held
  body data's `+0x38` (all set inside the replay). So an unload clears the references of every object of the file,
  whoever holds the object. The reflected references one level down:

  | Held object | References (binary: reflection data) |
  |---|---|
  | `DSMuleConfig` (0x38) | none (`InitWeaponIds` is an array of enum values) |
  | `DSMuleUnitConfig` (0x68, descriptor `0x4c11560`) | none |
  | `DSMuleGameActorLowLODResource` | `AnnihilationEffectParticleSystem` `+0x20`, `NecrosisEffectParticleSystemResource` `+0x28` (`ParticleSystemResource`) |
  | `GameActorSpecificData` | `EntityResource` `+0x38`, `ImpostorResource` `+0x40` |
  | Body entity resource, `DSControlledEntityResource` (vtable `0x3def7a8`, 0x158) | `ActivationPolicy` `+0x48`, `ModelResource` `+0x58`, `DefaultFaction` `+0x68`, `EntityComponentResources` `+0x90` (array of references: count, capacity, data at `+0x98`), `AimResource` `+0x138`, `ImpactEffectResource` `+0x140`, `Updater` `+0x148`; also `InitialAction` `+0x80` and `ContactAction` `+0x88`, typed `cptr<EntityAction>` |

  `warriorkeep` holds each of these objects and records its slot; `warriorrestore` sets the ones that read null again;
  the two `cptr` members are not held (not known to be counted objects). Nothing two levels down is held: a
  `ParticleSystemResource` alone has seven references and two arrays of them, a component resource its own. A held
  object set back into its slot is therefore itself hollow if the unload cleared it. For the effects that matters:
  `0x2aa42e0` tolerates a null `+0x28` (`0x1bc7fe0` returns null for a null resource) and no reader of `+0x20` was
  found in `0x2a90000..0x2b40000`, while what a particle system made from a hollow resource does was not read.
- What reads them untested: the actor setup `0x2aae2d0` reads the config and the unit config (plain values:
  unit config `+0x20`, `+0x24`, `+0x50` are 32-bit numbers, config `+0x20/+0x28` an array of weapon ids), and
  `0x2aa42e0` the low-LOD data. A null variation is allowed.
- The stream. The streaming manager is `*(image+0x7ae90e0)` (vtable `0x3c1dec8`; made by `0x1dd9310`). An entry is
  `{+0x0 Location string, +0x8 its hash, +0x10 the target's ObjectUUID (16 bytes), +0x20 the object while loaded,
  +0x28 number of references linked}`; "no link" is a null entry or a zero UUID. `h+8` holds the manager in its low 52
  bits and the flags byte above them.
  - `vt[+0x10]` `0x1de3f30(mgr, ref, location, uuid)` links: finds the entry of that Location and UUID or makes one
    (0x30 bytes), counts it and stores it in the handle.
  - `vt[+0x18]` `0x1ddb370(mgr, ref, object, u8 mode)` links a reference **to a given object**: it takes the object's
    `StreamingRefTarget` part (descriptor `0x4a77460`, `Location` string at its `+0x8`) and the object's ObjectUUID
    (`object+0x8`), unlinks a different entry first, calls `vt[+0x10]`, and only for a mode of 3 or more asks for the
    load (`vt[+0x40]`). `GameActorSpecificData` derives from `StreamingRefTarget`.
  - `vt[+0x20]` `0x1de6930(mgr, ref)` unlinks: clears `*h`, and at the entry's last reference removes it from the
    manager's table, releases its object and frees it. `0x1de4320(ref)` (used by the reference's destructor and by its
    reflected setter `0x1dd56c0`) releases the load when the flags byte is set, then calls it.
  - `vt[+0x38]` `0x1ddf0f0(mgr, ref, level)`, the request the unit's start makes, returns at once for a reference
    without a link. So a unit made from a resource whose stream lost its link never gets a body, and nothing faults.
  - The unit's start `0x22f70c0` reads `*(resource+0x38)` and its `+0x8` with no test and makes the request while the
    flags byte is 0.
  **Not established:** whether the unload unlinks the stream. The titan's kept unit resource kept its link (live:
  re-streamed after `arenarestore`), and the reflected setter leaves a linked, unloaded reference alone when it is set
  to null, so a link that survives is the expected case.

`warriorrestore` therefore sets each reference recorded at the keep (the resource's and the held objects') that reads
null again to its held object, with one more reference for the slot; refuses, before any write, when a slot names
another object, when a cleared slot's object is no longer held, or when the stream's handle is null; leaves the
elements of a component array whose count or storage changed alone (no refusal); links a stream without a link again
from the held body data with `vt[+0x18]` (mode 0); and only then hands the resource to `0x22facd0`. `warriordrop`
takes the unit away, nulls the slots it set and gives their references back, then gives back the holds. A link made by
`warriorrestore` is not undone: the resource's destructor unlinks it.

### Unit lifetime (binary)

- `0x22facd0(M, collection)`, the actor manager's loaded-objects handler: for each `GameActorUnitResource`
  (`0x4af0e20`) of the collection it skips a resource some unit of the same class already names **by address**
  (`unit+0x80`), computes the first id as the highest `first + MaxInstanceCount` of that class, skips when it would pass
  `0x2000`, otherwise makes the unit (`0x22f73e0`), sets `unit+0x30` and calls unit `vt[+0x48]`. For the MULE unit
  that is `0x2aa7200`: the base `0x22f70c0` allocates the pool (`vt[+0xb0]`) and, when the stream's flags byte is 0,
  asks the streamer for the body data (`(*(image+0x7ae90e0))->vt[+0x38](ref, 7)`), then the unit registers with the
  MULE manager. The catcher manager's handler hands its collection to the same function (`0x2a1cf47`), which is how
  `arenarestore` already made a unit live.
- `0x22fb000(M, collection)`, the removed-objects handler: the unit whose `+0x80` is the resource gets `vt[+0x50]`
  (teardown, which releases the stream) and is deleted. The replay's own unload does this to the warrior unit
  whatever the mod holds.
- `0x22fac00(M, resource)`, the request's lookup, matches by OriginalUUID. Two units with one UUID (the kept
  resource restored and the replay loaded again) would be ambiguous: `warriorrestore` refuses then.

### Realization (binary, and one live observation)

The MULE unit's `vt[+0x90]` (`0x2ae2040`) returns at once unless the unit resource's body stream has no link or is
loaded. Otherwise `0x2ad13b0` gives every live actor its squared distance to the position at
`*(image+0x7bc4e70)+0xa0`: an actor at LOD 0 counts within 680 m and one at LOD 2 within 700 m (236 m / 256 m while a
catcher fight runs or the bytes `+0x238/+0x239` of `*(image+0x7bebec0)` are set), unless bit 0 or 12 of `actor+0xea4`
or the byte `actor+0x1086` is set; `0x22f9300` then moves LODs. Actors with bit 14 of `+0xea4` at LOD 0 are promoted
directly with `0x22f6e90(actor)` (`0x2ae2218`).

`0x22f6e90` calls actor `vt[+0x100]` and writes LOD 2 when it returns true. For the MULE actor that is `0x2ab4db0`,
which guards itself: with a body it returns true; otherwise it needs `actor+0xb0`, a link, a loaded stream and a
non-null EntityResource, then makes the entity (`0x2dc8060`, else unit `vt[+0xc0]` while the unit's count is under
`0x22f78f0()`), and returns **false** when no body was made. Unlike the vehicle's `0x2f72cc0` it cannot publish LOD 2
without a body.

Live (2026-11-23, inside the Cliff replay): a warrior made by `warriorat` read LOD 0 with no body right after the
request and LOD 2 with a body of class `0x3def9b0` at the next inventory, with no promotion by the mod. So the game
realizes a reinforcement warrior by itself while its stream is loaded. `warriorbody` reads the same fields; it
calls `0x22f6e90` only for an owned, live actor at LOD 0 with no body whose stream is loaded and which the LOD pass
does not exclude, and logs before and after.

### The weapon ids a body needs (crash, 2026-11-23)

**Evidence:** one crash record and minidump of a run in a disposable copy (registers and the faulting thread's stack;
the dump holds no heap), and the pinned executable. "Dump" marks what the dump shows, "binary" what the code shows,
"inferred" what neither shows.

The run: `warriorkeep` in the Cliff replay (50 objects held), replay ended, save loaded, `warriorrestore` (eight null
references set, unit made, pool 8), body stream loaded with a **new** body data object whose entity resource is a new
object too, `warriorat 1` near a MULE camp returned one id at LOD 0. About 3 s later a worker thread read address
`0x20` at `0x293a5c1`; the main thread then waited for that job forever (`0x22fc247` -> `0x22f9c44`).

| Frame (return address) | Function | What it does (binary) |
|---|---|---|
| `0x22fc4a3`, `0x2ade048`, `0x22f925c` | actor manager update job, MULE unit update, LOD mover | Promote the actor |
| `0x2add7c3`, `0x22f6842` | `0x2add790` -> base `0x22f8f50`; `call [actor vt+0x108]` at `0x22f683c` | Runs after the body entity exists (the entity pointer is tested at `0x22f67d0`). So the body **was made** from the new entity resource |
| `0x2ac08f9` | MULE actor `vt[+0x108]` = `0x2ac07c0` | Finds the body's `DSMuleWeaponComponent` (descriptor `0x4c12540`) with `0x22b2a60` and calls its `vt[+0x60](component, &actor+0x378, u8 actor+0x388)` |
| `0x2afcb2e` | `0x2afcb20` | Calls `0x2bafaa0` |
| `0x2bafb9e` | `0x2bafaa0(component, ids, ...)` | For each weapon slot `i` of the component (`vt[+0x58]` slots, objects at `+0x68`): when `i < ids.count` and the slot's id byte (`+0x12`) is not `ids[i]`, `0x293adb0(*(image+0x7beb0f8), slot, ids[i])`; past the list it asks for id 0 (`0x2bafb21`) |
| (tail call) | `0x293adb0(system, slot, u8 id)` | Walks the system's table (`i32` count `+0x10`, pointers `+0x18`) for the entry whose byte `+0x20` is the id and jumps to `0x293a580(slot, entry)` with **null when none matches** |
| fault `0x293a5c1` | `0x293a580(slot, parameter)` | Resets the slot (`0x29156e0`, id `0x5d`), stores the parameter at `slot+0x18` and reads `parameter+0x20` with no test |

- Dump: `rbx` (the parameter) is 0; the saved loop index is 0 (first slot); `r14` is the actor `+0x378`; the actor on
  the stack is the one `warriorat` made. So the lookup of the **first** id of that actor's list found no entry.
- Binary: `*(image+0x7beb0f8)` is the `DSWeaponSystem` (descriptor `0x4bdfca0`, made by `0x29198c0`, torn down by
  `0x291bbd0`). Its init `0x2925410` fills the table at `+0x10` with every `DSWeaponParameter` (descriptor `0x4bde4f0`,
  0x178 bytes, id byte `+0x20`) of the collection at `*(*(image+0x7c309a8)+0x270)` (`0x29094d0`, its only callers are
  the init and itself). `image+0x7c309a8` is set once at start (`0x2630a0b`). The other writers are the system's
  loaded and removed objects handlers
  ([Weapon parameters in the open world](#weapon-parameters-in-the-open-world)).
- Binary: `actor+0x378` is an `Array<u8>` (`i32` count, `i32` capacity, data at `+8`). The actor setup copies the
  config's `InitWeaponIds` into it (`0x2aae58e..0x2aae5fc`: count `config+0x20`, data `config+0x28`, appended with
  `0x26b53e0`); a type-2 unit gets the single id `0x4f` instead. The config is the kept `DSMuleConfig`.
- Binary: the config's destructor `0x2af0c80` frees `config+0x28` with the array free `0x19d5870`, so the id storage is
  the config's own allocation.
- **Inferred:** the same table served the replay, where the same config gave a warrior a body; so the kept config's
  ids did not read in the world as they did in the replay (a count of at least 1 and a first byte that is no weapon
  id). How the unload does that to a held config was not found; a destructor run on an object that is still
  referenced would leave exactly this (count kept, storage freed) and would also explain the nulled references. **Not
  excluded:** a table that differs between the replay and the world. Live (2026-11-24): that was the cause. The
  config's ids read `[0x40]` on both sides and the world's table has no parameter with that id; the inference above
  is wrong.
- Not the cause (live): the body was not made from a held, hollow object; the stream supplied new body data and a new
  entity resource, and the entity was created from them.

The rest of `0x2ac07c0` (binary, `0x2ac08f9..0x2ac1080`) reads untested: the unit config at `actor+0xc0` (plain
numbers `+0x20..+0x5c`), the unit resource's byte `+0x88`, and the pending record at `actor+0xe58` (`0x2ac0d52`). The
locator `actor+0x18` is tested. The components it looks up with `0x22b2a60` belong to the new body entity, which is
made from the re-streamed entity resource as in the replay; most results are tested for null, the one at `0x2ac0dae`
(descriptor `0x4c116f0`) is used at `0x2ac0de4` whenever the component `0x4c15b60` exists. `warriorat` already
required the unit config and the pending record; of the inputs that come from kept objects the weapon ids were the
one that was not checked.

What the mod does about it (`spawners.h`, fake-world tests, not run in a game):

- `warriorkeep` records the config's weapon ids while the replay is loaded.
- `warriorat` reads the config's ids and the weapon system's table (each entry an exact `DSWeaponParameter`) before
  the request and refuses when an id has no parameter. For a kept config whose ids read differently from the record:
  when the recorded ids all have a parameter and the list has the same length, each new actor's own list is set to
  the recorded ids in place (the actor owns that storage; the config's storage is never written); otherwise refusal.
- After the request, in the same game-thread call and before the actor is moved, every id of each new actor's list
  must have a parameter. An actor that fails is released at once; when the release fails, the byte `actor+0x1086` is
  set, which the LOD pass `0x2ad13b0` honours, so the unit's update makes no body for it.
- `warriorbody` prints the same reads and never promotes an actor whose list fails; it holds it the same way.
- `warriorkept` ends with `SPAWN warrior realization needs: ...`, the weapon ids line and
  `SPAWN warrior realization ready` or `NOT ready: ...` with every missing item.

The check runs on the main thread from the mod's game-thread hook; the dump shows the main thread blocked inside the
actor manager's update while the worker realizes actors, so the two do not overlap (inferred from that one stack).

### Commands

| Command | Does | Refuses |
|---|---|---|
| `warriorkeep [0xR]` | Inside the replay: after the same strict read as `warriorat` (exact classes, type 4, config, unit config, loaded body data, readable pool), one reference each on the resource, config, unit config, low-LOD data and variation when set, the body data and its two resources. Every object is checked before the first reference; each increment is read back; a failure gives the new ones back | No loaded Warriors_Battle unit, a missing or unreferenced object, something kept already |
| `warriorkept` | Reads: resource `intact`, `restorable: ...` (references null after the unload, their objects held; those of the held objects counted) or what changed; each held object the same object with its count; each recorded reference of the resource and of the held objects (as kept, null with its object held, another object, set by `warriorrestore`); the unit (pool, live), units carrying the UUID, the body stream (loaded with the held or a new object, linked, no link); the loaded body data's entity resource and whether it is the held object | none (read only) |
| `warriorrestore` | Settled open world (the gate of `arenarestore`): each cleared reference, of the resource and of the held objects, set to its held object with a reference (write and count read back); a stream without a link linked again from the held body data; then the kept resource in a collection of its own to `0x22facd0`; verifies a MULE unit now names it; logs the stream | Nothing kept, a changed object, a reference naming another object, a cleared reference whose object is no longer held, a null stream handle, an unreadable unit list, another unit with the UUID. With the resource's unit loaded it only sets references and the link |
| `warriorat N X Y Z [0xR]` | Unchanged request. A resource needs config, unit config and low-LOD data; a kept resource must be intact, which includes every recorded reference of the held objects (a restorable one is refused: `warriorrestore` first); each new actor must carry the unit, `&resource+0x38`, the resource's config and unit config, a pending record and a weapon id list whose every id has a weapon parameter, else it is released at once (held without a LOD when the release fails) | As before, plus those, and a config weapon id without a weapon parameter |
| `warriorbody` | Realization check and promotion as above; prints the weapon ids of the config, of the keep and of the actor | Stream not loaded, an actor the game keeps without a LOD, a changed identity, an actor weapon id without a weapon parameter |
| `warriordrop` | A unit `warriorrestore` made is taken away with `0x22fb000` (only as the kept object, with no live actor); each reference `warriorrestore` set that still names its object is nulled and its reference given back; then each held object that is still the same object is released | Owned warriors, a live actor in the restored unit, an unreadable unit list |

Weapons: `warriorkeep [0xR] [weapon=0xNN]`, `warriorrestore` (twice: stream, then register) and `warriorat ... [weapon=0xNN]` also hold, register
and check the weapon parameters, and `warriordrop` unregisters them: see
[Weapon parameters in the open world](#weapon-parameters-in-the-open-world).

`roomexit` refuses while a restored warrior unit is listed. A load does not release the references. When the actor
manager's address changes the mod forgets that it listed the unit and says so.

`humaninv` now adds a second line per live MULE-family actor: `+0x11c`, `+0x120`, config, unit config, variation,
stream, camp entry `+0x350`, camp actor id `+0x374`, timer `+0x39c`, lifetime `+0x3a0`, LOD rank `+0x36c`, the
no-LOD byte, the pending record and whether `warriorat` owns it. No actor offset for the AI target or the weapon was
established: both live in the entity's AI components and stay unread.

### Live sequence to run

Inside the Cliff replay (menu code 36), controllable: `humaninv`; `warriorkeep` (expect one `references N -> N+1` line
per object, now also for the low-LOD data's two effects and the entity resource's model, policy, faction, aim, impact
effect, updater and components, and `warriorkeep ready: ... N objects held, M references recorded`); `warriorkept`
(`intact`, `body stream loaded ... (the held object)`). Optionally `warriorat 1 X Y Z`, `warriorbody`,
`warriorrelease` as a control. No owned warrior may remain. End the replay through the game.

In the settled open world, near a MULE camp (the request needs one loaded patrol path): `warriorkept` (expect
`restorable: config (+0x60), unit config (+0x68), low-LOD data (+0x70) null after the unload ...; N reference(s) of the
held objects null as well`, `unit not loaded`,
stream `linked, not loaded` or `no link (warriorrestore links it again from the held body data)`, one
`warrior reference ... is null and its object 0x... is held` line per slot); `warriorrestore` (expect one
`... was null after the replay's unload: set to the held 0x..., references 1 -> 2` line per slot (among them
`low-LOD data's necrosis effect (+0x28)` and `body entity resource (+0x38)`), `linked again from
the held body data` only if there was no link, then `unit ... made from the kept resource`); `warriorkept` (expect
`intact` and `(set by warriorrestore)`) every few seconds until `body stream loaded ... (a new object)` and
`warrior loaded body data 0x...: entity resource (+0x38) 0x... (a new object)` (`the held object` means the body would
be made from the held, partly hollow entity resource; `NULL` means no body can be made);
the last `warriorkept` lines must be `SPAWN warrior realization: weapon ids of config 0x... [...], at the keep [...]
(the same) or (CHANGED), weapon parameters N; ...` and `SPAWN warrior realization ready`;
`warriorat 1 X Y Z` within
680 m of the porter (expect `SPAWN warriorat realization: ... nothing missing`, an id of kind 1 with
`weapon ids [...]` (`(set to the kept ids)` when the config's changed) and no `bad state` line; a refusal names the
weapon id that has no parameter and makes no request); after 3 s `warriorbody` (expect `realized by
the game`, or `before`/`after ...; promoted`); `humaninv`; watch for 60 s; `warriorrelease`; `warriordrop` (expect
`restored unit ... taken away`, one `null again, its reference on 0x... given back` per slot and one `given back` per
object).

### Not established

- The code that clears a kept object's references at its file's unload.
- Whether an effect made from a held object whose own references the unload cleared works or faults: only one level
  is held. (The re-streamed body data named a new entity resource, live 2026-11-23, so the body is not made from one.)
- Settled live (2026-11-24): the kept config's weapon ids read the same in the world; the weapon system's table
  differs (89 parameters in the replay, 69 in the world). See
  [Weapon parameters in the open world](#weapon-parameters-in-the-open-world).
- Whether `actor+0x1086` keeps an actor without a body in every case: read in `0x2ad13b0` only, never set by the mod
  in a game.
- Whether the unload empties the entity resource's component array or nulls its elements, and what the two
  `cptr<EntityAction>` members hold afterwards.
- Whether a link made from the held body data loads: it needs the body data's Location to name a stream that is
  still mounted outside the replay.
- Whether the body data streams again outside the replay (the titan's did in the private room; a warrior's needs
  whatever file its stream links to), and whether its entity resource's own dependencies (model, weapon, AI
  resources) come with it.
- Whether a warrior fights with no Cliff, no camp and no battlefield navigation: the AI script function
  `DsWarriorsGetCliffPosition` and the warrior components' handlers were not read.
- A restored unit across a load, a Game Over or a private-room entry: nothing unloads a unit the mod listed, and a
  live warrior's entity would go with the world while its actor stays. Release and drop before any of them.
- Whether a second Cliff replay reuses the kept resource object or loads a second one with the same UUID.


## Weapon parameters in the open world

Engineering reference for the weapon handling shared by the warrior and Higgs lab commands (`mod/spawners.h`:
`weaponsKeep`, `weaponsRestore`, `weaponsDrop`, `weaponsReport`, `weaponIncomplete`). **In development, 2026-11-24.**
Target: Steam build 13300582. **Evidence:** the pinned executable ("binary": read instruction by instruction), two
live observations (2026-11-24) and two crash records. Live (2026-11-24): the keep, the registration through
`0x29281f0`, `higgsat` and the drop's unregistration ran for Higgs without a fault; the soldiers' registration ran
and their realization faulted for want of a weapon entity. The streamed entity resource and the default world weapon
are tested on fake memory only. "Inferred" marks what was neither read nor observed.

Live (2026-11-24): the config of Cliff's soldiers read the same weapon id list `[0x40]` in the replay and in the open
world; the weapon system held 89 weapon parameters in the replay and 69 in the world, and none of the 69 has the id
`0x40`. So the replay's data brings 20 weapon parameters and takes them away again. A Higgs made in the open world
faulted at the same instruction (`0x293a5c1`, main thread, return address `0x2bafb9e` called from `0x2fcfa06`).

### How parameters reach the weapon system (binary)

- `DSWeaponSystem` (`*(image+0x7beb0f8)`, 0x5d760 bytes) keeps arrays of pointers (`i32` count, `i32` capacity, data
  at `+8`), each entry's id at `entry+0x20`:

  | Array | Entry | Id | Filled by |
  |---|---|---|---|
  | `+0x10` | `DSWeaponParameter` (`0x4bde4f0`, 0x178) | `u8` `EDSWeaponId` | init, loaded-objects handler |
  | `+0x20` | `DSMagazineParameter` (`0x4bde5b0`, 0x1a0) | `u8` | init only |
  | `+0x30` | `DSProjectileParameter` (`0x4bde670`, 0x80) | `u8` | init, loaded-objects handler |
  | `+0x40` | `DSWeaponPartsParameter` (`0x4bde730`, 0x40) | `u8` | init only |
  | `+0x60` | `DSAttackParameter` (`0x4bde8b0`, 0x98) | `u16` | init only |

- Init `0x2925410` walks the collection `*(*(image+0x7c309a8)+0x270)` and its nested collections once per type
  (`0x29094d0`, `0x2909160`, `0x2909210`, `0x2909580`, `0x2908d40`, ...).
- **Registration** is the system's loaded-objects handler `0x29281f0(system, collection)`: every `DSWeaponParameter`
  of the collection (typed query `0x1907360`, the one the actor manager's handler uses) is appended to `+0x10` with
  `0x1904030` (which grows the storage through the game's reallocation when the capacity is reached), every
  `DSProjectileParameter` to `+0x30`, and every `DSPrivateRoomObject` (`0x4be8440`) as a 0x60-byte record at
  `+0x5d6c8`. It takes no lock. Its one caller is `0x366b38b`, in the function that hands a loaded collection to
  every system in turn.
- **Unregistration** is the removed-objects handler `0x292b820(system, collection)` (one caller, `0x366b75a`): each
  weapon and projectile parameter of the collection is looked up by address (`0x1904230`) and taken out
  (`0x1904420(array, index, 1)`, which moves the tail down); private-room records are flagged.
- So a weapon or projectile parameter is in the table exactly while a file that contains it is loaded. Which file
  holds the soldiers' or Higgs's parameters was not determined (inferred: one streamed with the replay's mission).

### What a weapon parameter references (binary: reflection data)

| Object | References |
|---|---|
| `DSWeaponParameter` | texts `+0x28..+0x48`, `+0x58`, `+0x60`; `ListItem` `+0x70`; `EntityResource` `+0x80` and `InCaseEntityResource` `+0xf0` (`DSWeaponEntityResource`); sounds `+0xb8..+0xe0`; `BaggagedAnimation` `+0xe8`; `ExSounds` array `+0x168`. Plain values: `WeaponParts` ids `+0xa8`, `Magazine` ids `+0x148`, `SubMagazine` ids `+0x158` |
| `DSWeaponEntityResource` (`0x4bde1f0`, 0x1a0, an `EntityResource`) | the `EntityResource` part (`+0x48`, `+0x58` model, `+0x68`, components `+0x90`); `ExtraParts` array `+0x100`, `Cartridge` `+0x110`, `+0x168..+0x198` (animations, emissions, name lists, light) |
| `DSProjectileParameter` | `Name` `+0x28`, `Resource` `+0x30` (an `EntityResource`), sounds `+0x40..+0x68`, `BlastRumble` `+0x70`; `AttackId` `u16` `+0x38` |
| `DSMagazineParameter` | `ProjectileId` `u8` `+0x4a`; a fact, sounds, rumble, effects and particles from `+0x138` |

None of these members is a `StreamingRef`; `EntityResource` itself is a `StreamingRefTarget`.

### What building a weapon reads (binary)

`0x2bafaa0(component, ids, ...)` asks `0x293adb0` for `ids[i]` in each of the component's weapon slots and for id 0 in
every slot past the list (`0x2bafb21`). `0x293a580(slot, parameter)` then reads, with no test for a missing entry
(each table walk leaves the index at -1 and the code reads the pointer before the storage):

1. the parameter itself (`+0x20`; a null parameter is the fault at `0x293a5c1`);
2. for each id of `Magazine` followed by `SubMagazine` (`0x29227a0`; a slot holds 10 magazine records of 0x40 bytes):
   the magazine parameter in `+0x20` (`0x293a751`), its `ProjectileId` in `+0x30` (`0x293a79f`), that projectile's
   `AttackId` in `+0x60` (`0x293a7ec`); the projectile's `Resource` is tested for null;
3. for each id of `WeaponParts`: the parts parameter in `+0x40` (`0x293ac7c`).

The mod calls a weapon parameter **complete** when all of these exist.

The weapon entity is made later by `0x291af40(slot, mode)` (from the component's `vt[+0x1b0]` `0x2bac8d0`, skipped
for a slot whose id is 0): it returns at once while the parameter's `EntityResource` is null (`0x291af79`); otherwise
it creates an entity from it (`vt[+0x88]`), resolves that entity's resource stream (`0x1dde990(entity+0x58)`) and
reads the result at `+0x160` with no test (`0x291b0b0`). The resolve returns null while the stream is not loaded. Not
read: what the entity creation does with a resource whose own references an unload cleared, and every other reader
of a slot without a weapon entity (`0x29477fe` tests it).

### The weapon entity a MULE weapon component needs (crash, 2026-11-24)

**Evidence:** one crash record and minidump of a run in a disposable copy, and the pinned executable.

The run: the soldiers' parameter `0x40` and its projectile registered by `warriorrestore` (weapon parameters 69 -> 70),
its entity resource reference left null, `warriorat 1` returned an id with the list `[0x40]`. About 3 s later a worker
thread read address `0xa8` at `0x22b2a6f`, on the realization path of
[The weapon ids a body needs](#the-weapon-ids-a-body-needs-crash-2026-11-23) (`0x2ac08f9`, `0x2afcb2e`), then
`0x2bc0a80`, `0x2bac990`, `0x2af2915`.

- Binary: `0x2bc09e0(component, index)` (the tail of `0x2bafaa0`) equips the slot `index` through `vt[+0x1b0]`
  `0x2bac8d0(component, slot)`. That returns at once for a slot whose id is 0 or whose flag bit 1 (`slot+0x450`) is set
  (`0x2bac8e7..0x2bac8f3`); otherwise it calls `0x291af40(slot, 0)` (the weapon entity, weak pointer at `slot+0x308`),
  `0x29395d0`, `0x2911300`, and then `vt[+0x200]` (`0x2bac98a`).
- Binary: `vt[+0x200]` of `DSMuleWeaponComponent` is `0x2af2640(component, slot)`. At `0x2af28f2` it loads
  `slot+0x308` and computes the weapon entity's component list as `entity+0x70`, or the constant `0x90` when the
  pointer is null, and calls the component lookup `0x22b2a60(list, DSLaserBeamComponent 0x4db1a10)`, whose first
  instruction reads `list+0x18`.
- Dump: `rcx` is `0x90`, the fault address is `0x90+0x18`, `rsi` is the slot. So the slot had **no weapon entity**:
  the null entity resource made `0x291af40` return without one, and the MULE weapon component has no state for a slot
  with a weapon id and no entity. Proven by the dump and the code together.
- Live (2026-11-24): Higgs, whose weapon parameters were registered the same way with null entity resources, got a
  body and lived 45 s. His component class does not take this path (the stack of his earlier fault enters `0x2bafaa0`
  from `0x2fcfa06`); which of its virtuals differ was not read.
- Binary: with an entity resource, `0x291af40` creates the entity (`vt[+0x88]` `0x22b74b0` -> `vt[+0x80]`) and reads
  the resolved resource stream of the new entity (`entity+0x58`) at `+0x160` untested (`0x291b0b0`). A load request
  (`vt[+0x40]` `0x1de5070`) looks the target up by ObjectUUID among the loaded objects (`0x1a8f650` on
  `manager+0x90`) and stores what it finds, possibly null, in the entry's `+0x20` (`0x1de5740`). **Inferred:** a held
  entity resource whose file was unloaded is not found there, so an entity made from it would fault at `0x291b0b0`;
  how an entity links and requests its own reference was not read.
- Binary: a streaming reference is an 8-byte cell naming a 16-byte handle (`0x1dd55f0`: allocated with `0x1a0d9d0`,
  zeroed). Linking stores the entry and the manager in the handle (`0x1de3f30`); `vt[+0x38]` `0x1ddf0f0(manager, ref,
  level)` requests the load for a level other than 0 (a unit's start asks for its body with 7); `0x1dda190(ref)`
  releases the load, unlinks and frees the handle.

What the mod does about it (fake-world tests, not run in a game):

- `warriorrestore` does not register a weapon parameter without a loaded entity resource. For each one the table
  lacks it opens a streaming reference of its own, linked to the held entity resource (mode 0) and requested at level
  7, the way a restored unit's body data streamed again as a new object. It registers the projectiles and makes the
  unit as before and reports `waiting for the weapon entity resource stream(s)`.
- `warriorkept` shows per parameter `stream requested, not loaded` or `stream loaded 0x... (a new object)`. A second
  `warriorrestore` then writes the loaded object into the parameter's `+0x80` with a reference (a held object the
  unload left there is taken out first) when it is a counted object of the held entity resource's class with its
  ObjectUUID and sound component resources (`+0x90`: no element null or uncounted), and registers the parameter.
- `warriorat` and `warriorbody` refuse a weapon id (other than 0) whose parameter has no entity resource, one that is
  not a counted object, one with an unsound component array, or, for a parameter the restore registered, one that is
  not the object its stream has loaded. `warriorkept` prints the same verdict per parameter (`weapon entity can be made` or
  `NO weapon entity: ...`) and lists only such ids as usable for `weapon=0xNN`.
- When a kept unit's own weapon ids fail these checks and no `weapon=0xNN` was given here or at the keep, `warriorat`
  arms the warrior with the first of `0x3b`, `0x4f`, `0x3f` (EnemyAssaultRifle, DemensAssaultRifle,
  EnemyRubberAssaultRifle) that the world's table holds complete with such an entity resource, and says so.
  `weapon=0x0` gives a warrior no weapon: the equip does nothing for id 0.
- `warriordrop` takes the streamed objects out of the parameters, gives their references back and closes the streams
  (`0x1dda190`) after the unregistration.
- Higgs is unchanged: his entity resources stay null (`higgsrestore entity` sets the held objects back).

Live (2026-11-24, second run): the stream opened by `warriorrestore` loaded an object at a new address within the
polls that followed, and the close at `warriordrop` ran without a fault. The mod then refused that object and every
world weapon, because it required a model reference (`+0x58`) that weapon entity resources do not have: the soldiers'
rifle read `+0x48`, `+0x58` and `+0x68` null **inside the replay**, with six component resources (`+0x90`) and a
cartridge (`+0x110`). That check is replaced as described above; the class of the streamed object was not printed in
that run, so whether it is the entity resource is still to be seen (`warriorkept` now prints its vtable, references,
components and the verdict). `warriorkept` also prints one `weapon entry` line per table entry with the same data
and `usable` or the reason. The world's table held `0x3b`, `0x3f` and `0x4f` in that run.

Where the ids come from:

- MULE-family actors (Cliff's soldiers): the actor's own list at `actor+0x378`, copied from the config's
  `InitWeaponIds` (see [The weapon ids a body needs](#the-weapon-ids-a-body-needs-crash-2026-11-23)).
- Higgs: his weapon component's `0x2fcf7e0` builds the list `{0x3c, 0x4e, 0x00}` in code (`0x2fcf8fb`, `0x2fcf973`,
  `0x2fcf9eb`) and calls its own `vt[+0x60]` (return address `0x2fcfa06`). No object holds his ids, so they cannot
  be replaced by data.

`EDSWeaponId` (binary, the enum's reflection data at `0x4bd70c8`, 0x5d values): `0x3b` EnemyAssaultRifle, `0x3c`
HiggsAssaultRifle, `0x3f` EnemyRubberAssaultRifle, `0x40` Ww1Rifle, `0x41` Ww1ShotGun, `0x42` Ww1Grenade, `0x43`
Ww1MachineGun, `0x4c` CliffRifle, `0x4e` HiggsKnife, `0x4f` DemensAssaultRifle, `0x50` DemensShotGun, `0x5b`
CliffHandGun; `weaponName` in `spawners.cpp` has all of them. Which ids the open world's table holds is not known
statically: `warriorkept` and `higgskept` print the table.

### What the mod does (fake-world tests only)

- **Keep** (`warriorkeep`, `higgskeep`, inside the replay): for each weapon id (the config's and 0; Higgs's three) the
  parameter in the table is held with one reference, as are the objects it references, the objects its two entity
  resources reference, and the projectile parameters of its magazines with theirs. Every reference slot is recorded
  apart from the unit's own slots. A parameter that is not a counted object is left out; the keep is never refused
  for a weapon.
- **Restore** (`warriorrestore`, `higgsrestore`, settled open world), before the unit is made: recorded references
  that read null with their object still held are set again with a reference. A held parameter whose id the table
  lacks is registered through `0x29281f0` on a collection holding exactly those objects, but only when it will be
  complete (with the projectiles registered beside it); the table is read back and a parameter that is not in it
  exactly once is reported as not registered. A parameter whose id the table already has is left to the game. For a
  parameter registered here the two entity resource references stay null, or are taken out with the reference kept
  by the mod, so that `0x291af40` makes no weapon entity from an unloaded resource; `higgsrestore entity` sets and
  leaves them instead. For soldiers see
  [The weapon entity a MULE weapon component needs](#the-weapon-entity-a-mule-weapon-component-needs-crash-2026-11-24).
- **Guard** (`warriorat`, `warriorbody`, `higgsat`): a weapon id counts only with a complete parameter. `warriorat`
  also requires a parameter for id 0 when the keep saw one. `higgsat` checks his three ids before the insertion and
  again after it, where a failure releases the new actor at once.
- **A world weapon instead** (`warriorat ... weapon=0xNN`, or `warriorkeep weapon=0xNN` as a fallback used only when
  the unit's own ids fail the check): every slot of each new actor's own list is set to that id in place after the
  same check; the config is never written. Not possible for Higgs (his ids are code).
- **Drop** (`warriordrop`, `higgsdrop`): the parameters the restore registered, and no others, are unregistered
  through `0x292b820` and the table read back, before any reference is given back; references set are nulled and
  given back, references taken out are put back.
- **Readout** (`warriorkept`, `higgskept`): the table's ids with names and sizes of the other four tables, the ids
  with a complete parameter, and per held parameter: same object and count, in the table (registered by the restore,
  registered by the game, another object, missing), complete or what is missing, its entity resource, its null and
  taken-out references.

### Not established

- Whether the unload clears a held parameter's references (inferred from the unit resource's: it clears those).
- Whether a weapon entity resource streams again outside the replay through a reference linked to the held object
  (a unit's body data did), and whether the object it loads has everything the weapon entity needs (parts, effects,
  animations): only its class, ObjectUUID and component resources are checked.
- Whether a world weapon's entity resource, reached through a parameter the game registered, always resolves for a
  new entity: the mod takes a registered parameter as proof that its file is loaded and does not ask the streaming
  manager.
- Whether an entity made from the streamed resource resolves its own resource stream at once (`0x291b0b0`): the
  entity's link and request were not read.
- What else the MULE weapon component reads of a weapon entity after `0x2af28f2` (the rest of `0x2af2640`, the
  callers of `0x2911300`).
- Whether a world weapon's parameter stays registered while a warrior armed with it lives: its file can unload.
- Whether a soldier's body animates and fires a weapon of another family set with `weapon=0xNN`.
- Whether the weapon system or its tables are rebuilt at a load; the drop only unregisters what it still finds.
- Thread safety of a registration from the mod's game-thread hook: the game's own handler takes no lock, and its
  caller's thread was not determined.


## Boss state outside a replay

Engineering reference for contributors diagnosing catcher fights with `bossstate` and `bosshit` (`bossstate.h`).
**In development — 2026-11-24.** Layouts have static evidence in build 13300582; these commands have no live validation.

`bossstate <stamp>` in `puppet.cargo` reads every active actor of `DSCatcherGameActorUnit`, independently of replay,
`BossBattle`, territory proximity and the presence of a fight record. It logs `BOSSSTATE` followed by JSON. With
`puppet_probe`, the game thread samples the same object once per second into status JSON `bossstate`, with monotonic
`bossstate_sample_ms`. The value is null outside a readable, settled world; the last sample time must advance before
comparing observations. Actor and record lists have independent `actors_known` and `records_known` flags. A partially
unreadable list cannot establish that a boss disappeared. Reads make no game calls or memory writes.

| Data | Source on build 13300582 | Evidence and limits |
|---|---|---|
| Actor identity and kind | Unit vtable `0x3daf530`; actor vtable `0x3daf3e8`, id `+8`, live `+0x20`; unit resource `+0x58` type | Exact class checks; pool id `(7 << 13) \| (unit.first + slot)` must agree. Includes catcher, quad, whale, titan and ghost. |
| Position | Actor `+0x28`, three doubles, native x/y/z-up | Actor transform setter `0x22f8aa0` copies to `+0x28/+0x38`. Never the territory centre or spawn point. |
| Realization | Actor `+0x24` LOD, raw `+0xe0` flags; weak body `+0x68 - 0x20` | A live actor with no body remains in the list with null life. LOD 2 is required for a hit. Raw flags are not decoded into AI state. |
| Catcher, quad and whale life | Owned `DSCatcherBaseComponent`, vtable `0x3daf340`, full `+0x138`, current `+0x13c` | Same life layout as the story-boss reader. Component owner `+0x48` and actor id `+0x58` must agree. |
| Titan life | Owned `DSCatcherTitanDamageComponent`, vtable `0x3dac080`; `S = *(comp+0x880)`; current `S+0x50`, full `S+0x54` | Init `0x2a3f6dd`, ratio `0x2a609ca`. Same state block as the replay writer. |
| Titan part lives | 18 entries, current `S+0x5c+12*i`, full `S+0x60+12*i` | Init `0x2a3f730`..`0x2a3f75a`. `part_lives` keeps the native index, with null for an unreadable or invalid pair. These are part lives; active weak-point exposure is unknown. |
| Titan phase flags | Raw u32 `S+0x134` | Read at `0x2a5ecca`; damage handler tests bit 16 at `0x2a26a3a`, among other conditions. No complete invulnerability predicate has been established. |
| Base catcher actions | Two slots at base component `+0x160`, `+0x178`: u32 action hash, result pointer `+8`, float wait timer `+0x10` | `0x2a6d110` stores `MsgDsAiAction+0x10` and its result pointer; `0x2a287e0` cancels matching ids. The timer has a -1 sentinel and is not established as an attack cooldown. |
| Porter blood | `S = *(porter+0x54e0)`, current `S+0xc0`, maximum `S+0xc4` | Blood setter `0x27400f0`, reads `0x2740144/0x2740150`, write `0x274019b`. Read independently of generic destructibility. |
| Porter destructibility | Optional pointer `*(porter+0xc0)`, damage `D+0x68`, extra life `D+0x6c`, full `*(D+0x30)+0x24` | Generic setter `0x23ec3f0`. Null pointer is reported as **absent**, separately from an unreadable pointer; blood remains available. |
| Fight lifecycle | Catcher manager `+0x88/+0x90`, records stride `0x110`, id `+0x20`, type `+0x28`, active while `+0xf0 == 0`, percent `+0xf4` | Active and inactive records are listed separately from actors. |

**Unknown:** the titan's current behavior-node/state id, the target identity for every kind, whether the target is the
porter, attack cooldown/last-attack time, exposed weak points, complete whale/titan damage-acceptance conditions.
Those fields are explicitly null, with a reason for the missing AI layout. Component vtable RVAs are included to
support further tracing. A changing action hash, life field, or visible body alone does not prove functional combat.
`bossstate_static.py /path/to/ds.exe` checks the executable hash and 15 instruction assertions for the fields above
and the hit's prologue pins. Fake memory establishes reader/writer behavior, not live functionality.

### The owned far-boss health probe

`bosshit N <stamp>` takes **N percentage points** (integer 1..100) off the boss made by the most recent `catcherfar`.
It requires the lab command gate, game thread, settled open-world play, the same porter and catcher manager as the
ownership receipt, a unique realized actor and an active record with matching id, body, type and borrowed territory.
The actor-init (`0x2a0db30`), titan-update (`0x2a5ec50`) and base-damage (`0x2a68da0`) prologues are pinned before any
write. Actor, body, health component, state pointer, life address/value and active record are rechecked before use.
Every refusal writes nothing. No replay flag is required. It logs life before/after and whether a decrease was read.

The command uses the existing `storybosshit`/sharing writer (`storyboss::nativeHurt`): a lower nonzero titan main-life
store, or the base component's lower nonzero current-life store. It keeps the sharing floor of 0.05 percent and never
heals or writes zero. **This is a health-writer probe, not a `MsgDamage` combat injection.** The existing replay command
also uses field stores. Consequently a successful `bosshit` cannot establish that invulnerability permits a weapon
hit, that a weak point is exposed, or that an attack's damage message is accepted. Death/clear must be tested through
ordinary combat or the game's script; `bosshit` deliberately cannot force death.

For a live acceptance probe, sample `bossstate` through the replay, hold/release, arena restore and far spawn. Outside
the replay, require stable actor identity, advancing sample times, finite actor positions that move over time and
native life/full life. Run `bosshit 10`, then sample again: current life must decrease by ten percent of full life,
with the nonzero floor, and remain decreased on later updates. Then deliver a normal weapon hit and verify its own
life decrease. Separately prove that the boss targets the porter and that direct attacks lower the porter's blood,
with other damage sources excluded. The target layout is still unknown here, so this readout alone cannot pass that
assertion. Follow a real kill or scripted clear until the same record becomes inactive and its live actor leaves.
Use `catcherat_end 107` for a stalled owned boss, then `catcherfar_drop`, `arenadrop` and reference cleanup as required;
cleanup is not evidence of combat death. No claim of a functional open-world boss follows until all those checks pass.

## Higgs lab creation in the open world

Engineering reference for contributors testing step 4 of
[Higgs and Cliff in the open world](../research/human-bosses-open-world.md). **In development, 2026-11-24.**
The commands below have game-free tests; their native calls, retention across replay unload and combat have not
been verified live. They are available only through the stamped lab command interface, including F7's Enemies
category. They do not enable Higgs job traps or group encounter sharing. No game files or assets are included.

Weapons: Higgs's weapon component asks the weapon system for the ids `0x3c`, `0x4e` and 0. `higgskeep` holds their
parameters, `higgsrestore [entity]` registers them, `higgsat` refuses without them and `higgsdrop` unregisters them: see
[Weapon parameters in the open world](#weapon-parameters-in-the-open-world).

### Binary contract and implementation choice

Target: Steam Director's Cut build 13300582, preferred base `0x140000000`, executable SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. Addresses below are RVAs.
Fresh static inspection confirmed these paths in the hash-matching executable:

- Unit `0x3e2b878`, actor `0x3e2b738`, unit-resource descriptor `0x4cac490`, config descriptor `0x4cac550`,
  config vtable `0x3e2ba00`. The unit has one actor, of kind 20. Lookup is `0x22fa980`, independently of the
  unit's position in the manager array; creation is virtual `+0x28 = 0x2dcff20`, with a real out-ID pointer.
- The base setup is `0x58` bytes: position (three doubles) `+8`, rotation (nine floats) `+0x20`, locator `+0x48`.
  `0x22f7ba0` stores the locator at actor `+0x18`. `0x2dc9210` then calls unit virtual `+0x130 = 0x2dc9f40`;
  that function reads unit `+0x220/+0x230`, and can call actor `+0x48/+0x50`. These slots and their prologues
  are pinned, together with insertion, initialization, lookup, cleanup, allocation and update entry points.
- Higgs initialization `0x2fc2610` accepts a null locator. It creates a counted default config through
  `0x19f12f0` at `0x2fc28d2..0x2fc29a3`, then writes the pointer at actor `+0x180`. The supplied-locator path
  copies candidates and stage marks, copies phase lives, and queries player data (`0x2b7e290/0x2b7e470`).
  A held locator can belong to an unloaded scene, so the lab creator uses the null-locator path. The old
  locator is inventoried, never passed to a new actor or released by this command.
- Before returning to the game, the creator attaches the held arena config at actor `+0x180` with its own
  counted reference, and releases the temporary default config. It copies held config lives `+0x40/+0x44/+0x48`
  to actor `+0x160/+0x164/+0x168`. Full stamina `+0x16c` is an integer: the supplied-config initializer uses
  `vcvttss2si` at `0x2fc28b5`; the keeper snapshots it from the real replay actor.
- `0x2fe3320` writes phase `+0x154`, clears `+0x172`, and copies the selected full life to `+0x158`; phase 0
  also copies full stamina `+0x16c` to `+0x15c`. The creator reproduces those scalar writes for phases 0/1,
  sets pending phase `+0x188` to sentinel 3, and never changes global initial phase `0x7bff310`.
- Update `0x2ff0010` applies the global only for phase 3 and may apply a pending phase through the game-state
  object at `0x7bf6e88`. Unit update `0x2ff01a0` dereferences loaded specific data's entity-resource `+0x38`
  without a null test. `higgsat` checks this chain and the entity's required dependencies before insertion.
  Actor cleanup `0x2fc90d0` releases and nulls `+0x180`. Actor arrays remain pool-owned until reinitialization
  or destruction; `higgsrelease` does not free storage still owned by the pool.

**Implemented, based on that contract:** both actor arrays (`+0x130/+0x138` candidates and `+0x140/+0x148` marks)
receive eight positions on a 12 m ring around X/Y, all at the requested Z. Their storage comes from pinned engine
reallocation `0x19d5770(nullptr, bytes)` and is handed to the actor; old storage is freed through `0x19d5870`.
No stack locator or C++ vector address escapes. The original config's authored node coordinates are unchanged.
It is inferred that the copied actor arrays are sufficient arena-position inputs for the selected segment;
serialized AI/mission graphs have not been proven independent of their original scene.

### Retention and refusal rules

| Command | Behavior | Refusal |
|---|---|---|
| `higgsinv` | Read-only `humaninv` plus config lives, arrays, locator config and candidate positions | Lab/thread/loaded-world gates; unknown fields stay unknown |
| `higgskeep` | Hold the replay's resource/config/body roots and record reference slots and arrays | Requires replay fact 12 = 1 and mission 20615 busy, one exact native live Higgs |
| `higgskept` | Log identity, each count/slot, stream/body and ownership | Read-only; also available when native pins differ |
| `higgsrestore` | Restore slots/arrays, relink the body stream, list the exact resource with `0x22facd0` | Settled world only, replay idle/unarmed, mission 20615 known idle, no duplicate UUID |
| `higgsat X Y Z [phase]` | Create one actor with rebased copied arrays and held lives; phase defaults to 0 | Only phase 0/1, free exact pool, intact holds, fresh loaded body/entity |
| `higgsrelease` | Release only the recorded actor through `0x22fbd10` | Stale identity or unconfirmed lookup/live/body cleanup keeps ownership |
| `higgsdrop` | Unlist the restored idle unit, undo restored references/arrays, return holds | Any live actor using that resource, owned actor, changed data or failed unlist |

The held set contains the unit resource, arena config, loaded `GameActorSpecificData`, its entity and optional
second resource, entity activation/model/faction/aim/impact/updater references and component resources. Config
candidate, mark and fact objects are held as counted objects; its tar-rate and tar-attack arrays are saved as
scalar data. Counts are bounded to 96 per array. Shared objects take one hold, while each restored reference
slot/array element takes its own increment. A missing, uncounted or unreadable required object refuses the keep;
partial holds are returned. The mission-owned actor is never released to obtain pool room.

An unload can null reference slots or free an array's storage. A slot naming another object refuses restoration.
Unchanged array storage may have cleared elements restored with counted references. A fully cleared array gets
new engine storage populated from its snapshot, with one reference per pointer element. Changed nonempty storage
refuses; the code never writes through the old freed address. Scalar array changes and phase-life changes refuse.
The body stream handle must still exist; if its link is gone, streaming-manager virtual `+0x18` links the held body
again in mode 0. Listing the resource then requests streaming. Relinking does not itself prove a body loaded.

**Deliberate conservative gate:** deeper model/component dependencies are not recursively retained. An old held
body can be counted while those dependencies were cleared by the unload. `higgsat` therefore requires both a new
streamed body-data object and a new entity-resource object, as well as readable required dependencies. It refuses
creation from the retained old body, even after its first-level slots were restored. The stream may reuse that
object indefinitely; in that case creation remains refused pending further lifetime research.

A load forgets actor ownership, including when manager addresses are reused, while references stay held. A restored
listing belongs to its actor manager and is checked before removal. Room exit/load commands refuse with a restored
Higgs unit or owned Higgs present. Creation records the known free slot before the native call; exceptions and bad
output/setup trigger immediate cleanup, with mandatory config-root repair before releasing a partially made actor.
Failed release retains ownership and reports refusal. Reference writes and increments are read back.

### Phases and remaining crash risks

**Plausible, not verified:** initial phase 0 or 1, selected per actor, for a bounded combat segment. The inspected
setter uses scalar life/stamina writes for these values. The phase-to-weapon/combat-style mapping is unknown;
phase 0 must not be described as the gun phase on numbering alone.

**Gated:** initial phase 2, phase -1/3, explicit phase changes, cutscene/sequence transitions, scripted mission
commands and final completion. Phase 2 normally floors damage at 1 until a scripted finish. A successful phase
0/1 spawn does not authorize crossing a boundary: release before life reaches zero or a phase/pending-phase change.
The command does not prevent the game's own AI from asking for a transition.

Residual risks are native allocation failure, asynchronous body/component realization, deeper streamed asset
references, local navigation, weapon/tar effects, graph accesses to arena facts or stage sequences, and cleanup
callbacks that may still assume mission state. Prologue pins establish code identity, not these runtime contracts.
A release refusal after partial creation is a stop condition: do not keep driving the actor or drop its resources.
Retained objects are not transferable across a process exit or hot reload; keep and restore must use one process.

### Required live probe sequence (not run)

Use one disposable copy, isolated saves and enforced network policy. Append the process's current stamp to every
command-file line. Read the assertions below from process state as well as the log; logs alone are not proof.
Drive all menu input through `pad.script`.

1. In the settled private room open **4 Examine Figures**, then send `bosses.replay_here 34` to `puppet.debug`
   (packed code 290). Wait for replay 34/mission 20615 and controllable gameplay. Send `higgsinv` to
   `puppet.cargo`: require `HUMANINV` kind 20, native lookup matching the pool, live 1, and `HIGGSINV` config type
   `0x4cac550` with readable positive P1/P2/P3 lives. Record phase, locator, resource UUID, config address, body and arrays.
2. Send `higgskeep`, then `higgskept`. Require `SPAWN higgskeep: ready: N objects held, M reference slots, A arrays;
   mission actor untouched`, `SPAWN higgskept: intact`, each held object with a positive reference count and body
   stream `loaded`. A refusal means no authorization to rely on the held data after unload. Do not release the
   replay's mission actor or clear its live byte.
3. Leave the replay through a game save load (including title then Load Game, staying in the same process).
   In settled ordinary terrain send `higgskept` and `higgsinv`. Require mission 20615 idle, replay fact 12 = 0,
   old actor ownership absent and held identities/counts intact. Null recorded slots and an unloaded stream are
   expected candidates for restoration, not evidence that restored combat will work.
4. Send `higgsrestore`. Require a `... restored` line per cleared slot; for freed arrays require
   `SPAWN higgsrestore: array 0xOFFSET rebuilt in engine storage, count N`; then
   `SPAWN higgsrestore: unit 0x... pool 1 live 0 body stream ...; higgskept until loaded`.
   Poll `higgskept`/`higgsinv` until body stream is `loaded` with body and entity addresses different from those
   retained in step 2. Stop if identities differ unexpectedly, a duplicate UUID is reported or the old body persists.
5. At a measured walkable point near the porter send `higgsat X Y Z 0`. Require
   `SPAWN higgsat: created id 0x... actor 0x... phase 0 life ... ring 8 radius 12 Z ...`.
   Confirm the exact unit/actor/native lookup, config pointer, life/full lives, pending byte 3, both copied arrays
   (count 8, radius 12, caller Z), realized body/components and local positions. Record ordinary hit damage to
   `+0x158`, autonomous movement/target/attack for 60 s and every teleport destination. Release before a boundary.
6. Send `higgsrelease`: require `SPAWN higgsrelease: native lookup gone, live 0, body null (or no owned actor)` and
   independently confirm those fields. Repeat `higgsat X Y Z 1` and release as a separate segment only after the
   creation/cleanup control passes. Phase 2 must refuse before insertion. Never test a transition implicitly.
7. Send `higgsdrop`: require `SPAWN higgsdrop: unit removed, restored references/arrays undone, holds returned`;
   `higgskept` must say `nothing kept`. Confirm no restored unit or actor remains, pool reuse succeeded before
   drop, no fault record, and continued ordinary gameplay. Compare the required save hashes.

Game-free coverage lives in `mod/higgs_test.cpp` (`make -C mod -j3 higgs-test`), with a mutant for each protection
family, including pin tampering, load identity, fresh streams, array storage, references, ownership and cleanup.

## Direct arena loading inventory

Engineering reference for contributors tracing titan/whale arena loading without a private-room replay or save load.
**In development, 2026-11-24.** Static inspection of the pinned build and fake-memory checks only. `arenaplan
titan|whale STAMP` in `puppet.cargo` (`arenaplan.*`) reads what a replay's mission references and loads nothing. What
reads the activation facts, and the load built on it, are in
[Arena scenes](#arena-scenes-the-scene-tree-and-loading-one-where-the-player-is).

### Binary-proven entry points and keys

All addresses are RVAs in executable SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b` (build 13300582). The findings below were checked
against that file's instructions and vtables, rather than inferred from an export name.

| Entry | Signature or key | Behavior |
|---|---|---|
| `0x333b210` | `record*(S+0xa8, u64 missionId, u8 kinds)` | Existing read-only lookup, kinds `0xff`; used by `arenaplan` for 20610/25640. |
| `0x333b0a0` | `resource*(S+0xa8, UUID*)` | Looks up a free-mission resource in the map at records `+0x66658` (32-byte entries, value `+0x18`). |
| `0x333b970` | `resource*(S+0xa8, UUID*)` | Corresponding lookup in records `+0x66648`, used by large-scene activation. |
| `0x33c6e50` | `void(UUID*, u8 enable, u8 allowDifferentRegion)` | `ActivateFreeMissionScene`: resolves the mission resource, then sets scene facts. |
| `0x33c7010` | `void(UUID*, u8 enable)` | `ActivateMissionLargeScene`: resolves the mission resource, then sets scene facts. |
| `0x33c98d0` / `0x33c98e0` | Export thunks | Tail jumps to the two activation functions above. |
| `0x1afd260` | `void(database, contextUUID*, BooleanFact*, u8)` | Both activation functions use database `*(image+0x5794720)`, context `image+0x4dd95f0`. |

The registration at `0x3367818` pairs `DSMissionLargeSceneCommand_sActivateFreeMissionScene` with `0x33c98d0`;
`0x336789f` pairs `DSMissionLargeSceneCommand_sActivateMissionLargeScene` with `0x33c98e0`. The first argument is
**the mission resource's UUID**, not its numeric id, scene UUID, catcher territory UUID or file hash. The fixed fact
context's 16 raw bytes are `ef9a2b1857624daf9840e1f426c1a1c2`. Existing `scenefact` uses the *current* context
(`0x48887b0`), so it does not reproduce these exports merely by setting the same BooleanFact.

`0x33c6e50` refuses a missing resource. When enabling with `allowDifferentRegion == 0`, a resource region
(`resource+0x88`, u16) other than `0xffff` must equal `0x262a860(*(image+0x7be6318))`; the mismatch branch is at
`0x33c6ef0..0x33c6f54`. This is an actual region gate; no bypass is exposed. Both activation functions then read the
resource's virtual getters `+0x148` (activation), `+0x150` (unloading) and `+0x158` (scene UUID address). They do
nothing when activation and unloading pointers are equal, the scene UUID is zero, or activation is null. Otherwise
they set activation to `enable`, and a non-null unloading fact to `!enable`. This is a fact operation: neither
function returns a request handle or proves that a scene is streaming or loaded.

The getter bodies establish the resource-to-scene references without invoking any virtual function:

| Resource vtable | Scene reference | Getter bodies |
|---|---|---|
| `DSFreeMissionResource` `0x3ebf308` | `resource+0xb8` | `+0x148 -> 0x3365b10` reads scene `+0x30`; `+0x150 -> 0x18f5a20` returns null; `+0x158 -> 0x3365b30` returns scene `+0x20`, or the zero UUID. |
| `DSMainMissionResource` `0x3ec7ad0` | `resource+0x128` | `0x336baf0`, `0x336bb10`, `0x336bb30` read scene `+0x30`, `+0x38`, `+0x20`. |
| `DSSubMissionResource` `0x3ec7f28` | `resource+0x128` | Same three getter bodies as the main resource. |

The referenced `DSMissionSceneResource` has vtable `0x3ebe9e8`; `+0x20` is its 16-byte large-scene UUID,
`+0x30/+0x38` its activation/unloading references. These facts, when present, must be `BooleanFact` (`0x3bbaf58`)
for the new inventory to describe them. The numeric mission id is at resource `+0x38` (also used by the reverse
resource-to-record lookup `0x333b890`); the resource's object UUID is at `+8`. `arenaplan` logs full raw-byte UUIDs.

### Replay preparation and lifetime boundaries

The native replay node (`0x2dd24e0`) does more than enqueue a mission. In state `0x3e8`, `0x2dd25c6` calls
`0x33b82d0(S, node+0x18, 0, 0)`. Reading that function shows a **mission stop/cancel queue**, not a scene loader:
it searches existing requests/running records and appends request kind `0x10` (or `0x18` with its fourth argument)
to `S+0x814f0`. Do not reuse it as a load request.

At `0x2dd274b` the node calls `0x339d2f0(*(image+0x7c0b000))`: that resolves a resource through object
`[manager+0x28]+0x160`, virtual `+0x68` with the registry, calls `0x1ba2340` on the result, then releases its temporary
reference. This sequence is not proof of an arena request. Later states invoke `0x3422e60` and `0x2dce8b0`, submit
transition requests, reset/wait for the screen fade, and only at `0xfdc` reset the mission record and start the
mission. Calling that preparation from ordinary terrain would also change player/transition state.

For data already loaded, the existing established lifetime path remains: the catcher's loaded-objects handler
`0x2a1cc50(C, collection)` also invokes actor-manager load `0x22facd0`; removal dispatch invokes `0x2a270c0` and
`0x22fb000`. Unit teardown releases its body stream. Streaming manager `*(image+0x7ae90e0)` virtual `+0x10`
(`0x1de3f30`) links a streaming reference by **Location and ObjectUUID**; virtual `+0x38` (`0x1ddf0f0`) requests the
already linked body reference at unit resource `+0x38`. Neither supplies the missing arena Scene, collection or
territory from a numeric mission id. Existing `arenarestore` rejects a second listed territory with the same UUID;
a future direct loader must also avoid registering a second actor unit with the same OriginalUUID.

### The inventory command

`arenaplan` accepts only `titan` (20610) or `whale` (25640) and the current process stamp. It requires
`puppet_probe`, the game thread and a readable world/room outside loading/Game Over. The sole native call is the
read-only mission lookup; its first 16 bytes must be
`48 89 5c 24 18 57 48 83 ec 40 48 8b 05 0f 5e c2`. It validates the resource id/class, scene/fact classes and every
required guarded read, then rechecks the manager/resource/scene roots. Refusals produce no partial success
inventory. A null reference is `absent`; an unreadable reference refuses. It logs the record, the resource (class,
full UUID, area: the u16 at `+0x88`), the mission scene's UUID and both facts. It never calls an activation export,
changes a fact, creates a stream, adds a reference or registers objects. F7's Bosses category has both inventories.

## Arena scenes: the scene tree, and loading one where the player is

Engineering reference for contributors: how the engine streams a `Scene`, what a mission's scene activation does, and
the lab commands `arenascene`, `arenaload`, `arenaloaded` and `arenaunload` (`mod/arenaload.*`, `puppet.cargo`).
**In development, 2026-11-24.** Read in the pinned executable (RVAs of build 13300582) and tested on fake memory.
Live so far: the read-only `arenascene` in the open world and inside both replays; no load command has run in a
game.

### Established from the pinned executable

**The classes.** The held arena object (vtable `0x3d161d0`) is the engine's `Scene` (descriptor `0x4b297f0`, 0x3a0
bytes, bases `PrefabBaseInstance` and `SceneEventListener`); `SceneResource` (vtable `0x3d15558`) derives from it and
shares its update. Reflected members the streaming uses: `ActivateCondition` `+0x118`, `SubScenes` `+0x120`,
`SubScenesNonPrefab` `+0x130`, `NonStreamingObjectCollection` `+0x140`, `ObjectCollection` `+0x158` (a
`StreamingRef<ObjectCollection>`), `GraphProgramResource` `+0x160`, `AutoStart` `+0x208`, `NeedsCollision` `+0x221`,
`NeedsLoadingScreen` `+0x222`, `IgnoreHeight` `+0x223`, `BoostStreamingPriority` `+0x224`, `EncounterRadius` `+0x228`,
`ActivationRadius` `+0x22c`, `ActivationType` `+0x240` (`ESceneActivationType`: 0 Normal, 1 Large, 2 OwnedByParent, 3
Global), `StreamingCondition` `+0x258`, `IsEnabled` `+0x298`, `ExtensionParameter` `+0x2e0`, `ForceUnloadFact` `+0x370`,
`ForceDeactivateFact` `+0x378`, `ForceHintFact` `+0x380`, `ForceFactContext` `+0x388`, `OverrideHintRadius` `+0x390`;
from `PrefabBaseInstance`: `OriginalUUID` `+0x98`. A `DSSceneExtensionParameter` has `DSSceneType` at `+0x28`
(`EDSSceneType`: 0 Default, 1 GlobalForMission, 2 GlobalForFreeMission, 3 GlobalForNormalScene, 4 MissionScene, 5
FreeMissionScene, 6 NormalSceneForMissionSceneEvent; read by `0x3458730`).

**Runtime fields** (not reflected): parent `+0x1e0`, children `+0x1e8` count / `+0x1f0` array, streaming state
`+0x220` (0 unloaded, 1 load asked, 2 loaded), the cached result of the streaming condition `+0x260` (of the activate
conditions `+0x270`, `+0x271`), "updates its children" `+0x299`, started `+0x29a`, activation state `+0x2e8` (3 at
construction and when everything is down, 1 while it runs: `0x33cfce0` and `0x2414450` test exactly these), the
forced state `+0x330` (`ESceneForcedActiveState`: 0 NoForcedState, 1 ForcedActive, 2 ForcedInactive), a load step
`+0x331`, the three force facts as last read `+0x39c` (unload), `+0x39d` (deactivate), `+0x39e` (hint) and their
dirty flag `+0x39f`.

**The scene manager** is `M = *(image+0x7bc9218)` (`SceneManagerGame`, vtable `0x3d5d318`, made at `0x262d60c`):
`+0x8` a state (3: no scene may load), `+0x10` count / `+0x18` array of the top-level scenes it updates itself
(`0x24161b0` adds a scene that has no owner; the global ones are among them), `+0x20` / `+0x28` every registered
scene (`0x2414de0` adds, `0x2416100` removes), `+0x40` the set of scenes updated every frame, `+0x50` a spatial
structure of the others (a box of the hint radius around each scene's place). Its update `0x241bf60` takes the set
and the scenes whose box holds the streaming focus, calls each one's `vt[+0x128]` (`0x2405610`) and goes down into
the children of a scene whose `+0x299` or `+0x2e9` is set. `+0x299` is set when a scene's own load is asked
(`0x241284e`) and cleared at its unload (`0x241b589`). So a child scene is updated every frame while its parent is
loaded, wherever the player is; a top-level scene only while the player is inside its box.

**A scene's load is a generic streaming request owned by the scene.** The update's load step `0x24124e0` calls the
streaming manager `*(image+0x7ae90e0)` `vt[+0x38](ref, level)` on the scene's own references (`+0x158` and the
entries of `+0x1c0`), and its unload `0x241b520` calls the same with level 0. When the objects arrive, `0x241a040`
swaps them into the scene's collection (`+0x80`) and hands them to the loaded-objects dispatcher
(`0x1ddab10(*(image+0x7ae90f0), scene+0xc8, ..)`), which is what lists a catcher territory and makes its unit. No
other owner exists: a scene that stays registered and wanted keeps its objects, and its own update gives them back.

**The update's decision**, state 0 (`0x2405d9d`): nothing while the scene or an ancestor reads its
`ForceUnloadFact` as set (`+0x39c`, `0x24144c0`). With forced state 0: `IsEnabled`, and an `ActivationRadius` of 0 or
less or the focus inside the hint radius or `ForceHintFact` set; with forced state 1 no distance and no `IsEnabled`
test; with 2 nothing. Then `0x240f8c0`: the manager's state is not 3, and either `+0x2e8` is 1, or (unless
`BoostStreamingPriority`) the parent updates its children, and the streaming condition's cached result is true (no
condition: `0x240f870`). `0x2414200` always passes in this build (its first test is a constant false). While loaded,
`0x2413cb0` / `0x2413e10` keep a scene with forced state 1 whatever the distance, unless `ForceDeactivateFact` or an
ancestor's `ForceUnloadFact` is set. An `OwnedByParent` scene takes radius, forced state and `IsEnabled` from its
first ancestor of another type (`0x2411ac0`, `0x2411b00`).

**What reads the facts.** The force facts are read by `0x241c6f0` with `0x1afcc10(*(image+0x5794720), context,
fact)`, the context being `ForceFactContext`'s UUID (`+0x388`, object `+0x8`) or the current one. The conditions are
listened to: the scene registers as listener (`scene+0xb8`) at `0x2404fa0`, and the handler `0x24062e0` stores a
changed condition's value (`+0x260` for `StreamingCondition`) and re-evaluates the scene (`0x241c790`). The mission
scene exports `0x33c6e50` / `0x33c7010` and the deferred-mission pass `0x339a680` are the only code that sets a
mission scene's facts, all in the context `image+0x4dd95f0`; the mission system creates that context persistent
(`0x33ab4c5`). No code "loads a mission scene": the facts change, and the scene's own update does the rest.

**How the game finds a mission's large scene.** `0x33a84b0(*(S+0x8), kind, UUID*)` (S = `*(image+0x7c0aff8)`): among
the manager's top-level scenes of `ActivationType` 3 whose `DSSceneType` is 1 (kind 1) or 2 (kind 2) (`0x33a6f30`),
a direct child whose `OriginalUUID` is the mission scene resource's `LargeSceneUUIDRef`, whose `DSSceneType` is 4 or
5 and whose `ActivationType` is 1. So a mission's large scene is a registered child of a global scene whether or not
it is loaded.

**The script's own switch.** `Scene_ExportedSetForcedActivation` is `0x241dec0(scene, u8 state)`: it writes `+0x330`
and jumps to `0x241c790` (registered at `0x24046be` as `SetForcedActivation`; the prefab-instance form `0x241ddb0`
does the same on the instantiated scene).

**Areas.** A mission resource has an area at `+0x88` (u16; `EDSArea`: 100 Area01, 200 Area02, 400 Area04, 500..520
Warrior01..03, 600 Beach01, 0xffff none). The current area is `0x262a860(*(image+0x7be6318))`: `*(image+0x7ae90e8)`
`+0x48` when its byte `+0xa8` is set. `ActivateFreeMissionScene` refuses another area ("FreeMissionResource area !=
current_area"); `ActivateMissionLargeScene` has no area test. `EDSAreaChangeReason` has `M620`, `M640` and
`Area02ToArea04`, and the script command `DSMissionLogicCommand_sChangeArea` exists: a mission can change the area.

**The replay node's calls before its start** are screen and flow requests, not loads: `0x3422e60` and `0x2dce8b0`
queue game-flow requests (`0x3411590` / `0x3411580` with hashes `0x15ae641c` and `0x11e5a456`), `0x3409c30` waits for
the fade. The arena's load therefore comes from the mission's own graph (data): a scene activation, a forced state,
an area change, or several.

**The streaming manager's calls** (`SM = *(image+0x7ae90e0)`, vtable `0x3c1dec8`). A streaming reference is a
pointer to a 16-byte handle the reference's owner allocates: `h+0` the entry, `h+8` the manager in the low 52 bits
and a flags byte above.

- `vt[+0x10]` `0x1de3f30(SM, ref, location, uuid)`: `location` is `{String, u32 hash}` (hash `0xffffffff`: computed
  from the text with `0x190fe10` and stored back). It finds the Location in the map at `SM+0xa0` (`0x1de0440`: hash,
  length, then text) or adds it, finds the entry with that UUID in the Location's list or allocates one (0x30 bytes:
  `+0x0` the String, `+0x8` its hash, `+0x10` the UUID, `+0x20` the object, `+0x28` links, `+0x2c` loads), copies the
  String into a new entry (`0x190adf0`: one more reference on the caller's text), counts the link and writes the
  entry and the manager into the handle. Nothing is loaded.
- An engine String is a pointer to its text; 0x10 before it: a reference count (`lock xadd`; the release frees when
  the low 31 bits were 1), a cached hash (`0xffffffff`: not computed, `0x190d040`), the length. The shared empty
  String (header `image+0x4562ca0`) is never counted.
- `vt[+0x38]` `0x1ddf0f0(SM, ref, level)` returns for a reference without a link; level 0 goes to the release
  `0x1de6240` (only when the flags byte is set: one load less, the object released at the last), any other level to
  the request `0x1ddf180`, which does nothing while `SM+0x99` (shutting down) is set, and for an object that is
  already there only writes the flags byte: the negated level (level 7: `0xf9`, level 8: `0xf8`). `0x1dde990` gives
  the object (`entry+0x20`) only while bit 7 of the flags byte is set.
- A scene's own request is exactly this: `0x2412880` calls `vt[+0x38](&scene+0x158, level)` when the reference has a
  link (`0x1de1350`) and no object yet (`0x1de12e0`), with no listener.
- `vt[+0x20]` `0x1de6930(SM, ref)` unlinks: clears the handle's entry and, at the entry's last link, takes it out of
  the map, releases its object and its String and frees it.

**An ObjectCollection** (vtable `0x3ba7b40`) lists its objects at `+0x38` count / `+0x40` array.

**A scene instantiates its objects file; it does not use the file's objects.** Once the reference at `+0x158` has its
object, the load step `0x24130d0` queues a job (`+0x331` 1) that runs `0x2413250(scene)`:

- `0x1e06ba0(scene, I, begin, end, 0, &scene+0x338, 0)` over the file collection's objects, `I = 0x2411380(scene)`
  (the scene's `vt[+0xa0]`: the object whose UUID, at `+0x8`, is the base of the new UUIDs; for a scene that is no
  prefab instance, the scene). For each object that `I`'s virtual `+0xc8` does not exclude by UUID: a nested collection is walked
  the same way; any other object is created again from its type (`0x19f4830`) and copied (`0x19f1840`), gets the
  UUID `0x1919d60(I+0x8, original UUID)` (a name-based UUID: version 3), and, when it is a world node (type
  `0x4a81ce0`), the scene as its parent (its virtual `+0x90`); the pair {copy, original} is appended to
  `scene+0x338`.
- A new `ObjectCollection` is made at `scene+0x348`, filled by `0x1a44b30(scene, &scene+0x338, collection)` (the
  prefab overrides of `scene+0x70` are applied there) and `0x2412e60`, which instantiates nested prefab instances
  (`0x1a437c0`) and sends each the scene. `+0x331` becomes 2.
- At activation `0x241a040` swaps that collection's lists into the scene's own collection (`scene+0x80`), hands it to
  the loaded-objects dispatcher (`0x1ddab10(*(image+0x7ae90f0), collection, scene+0xc8, 0)`: a queued "objects
  loaded" for every manager, the catcher manager's `0x2a1cc50` among them) and sends the scene to the objects.

So `scene+0x80` holds copies in the file's order, each with a UUID derived from the scene's; the file's objects stay
templates. Every step is a member of the scene (its parent node, its UUID, its overrides, its pair list): there is no
free-standing instantiate over a collection. Child scenes are made the same way from `ScenePrefabInstance` objects
of the collection (`0x2412bb6` registers each with the manager); none is made from a Location.

**The territory's scene record.** Its writer is the territory's handler of that message, `0x2a1d640(T, message)`:
`T+0x1e0 = *(message+0x10)` (the scene), then `0x240fcd0(scene, T+0x1e8)` (the active nav area, by UUID). Its readers
in the catcher code (`0x29f0000..0x2ad0000`) are two: the pick `0x29fb820`, which only tests it for null, and
`0x2a1cb10(C, fight id, message)`, which hands a fight's message to `0x2415bf0(scene, ..)`; that returns at once
unless the scene's activation state (`+0x2e8`) is 1. So a record with `+0x2e8` 0 is never used as a scene by the
catcher code: a zeroed mod-owned record, like a held scene after its unload (`+0x2e8` 3), is safe there.

### Read live (2026-11-24, `arenascene`)

| | Open world | Titan replay | Whale replay |
|---|---|---|---|
| Current area | 200 | 1400 | 1100 |
| Scenes registered / top-level | 2930 / 1003 | 313 / 33 | 877 / 306 |
| Arena scene registered | no (both) | once, `Normal`, top-level, radius 280 | once, `Normal`, top-level, radius 300 |
| Mission's large scene registered | no (both) | once, `MissionScene`; not an ancestor of the arena's | the same |
| Mission resource's area | 1400 (20610), 100 (25640) | | |

The replays run in worlds of their own (their global scenes have other UUIDs than the open world's), so neither
`SetForcedActivation` nor the mission's activation fact can load an arena from the open world: there is no scene to
ask. The streaming keys read inside the replays:

| | Location | UUID |
|---|---|---|
| Titan arena objects (`scene+0x158`) | `levels/worlds/_l400_area04/leveldata/gl_ld/gl_ld_mission/00610/enemy/scenes/scn_00610_titan_resource` | `7d6fe06cd3b14947a8323d3cd9601fd5` |
| Titan arena graph (`+0x160`) | `levels/worlds/_l400_area04/leveldata/gl_ld/gl_ld_mission/00610/enemy/enemy_script` | `2e717022d7a54b858724094ce9e9cd48` |
| Titan body data (`R+0x38`) | `ds/entities/npc/catchers/pe_ctt_titan` | `18cd7617…` |
| Whale arena objects | `levels/worlds/_l100_area01/leveldata/gl_ld/gl_ld_mission/00640/enemy/scenes/scn_00640_bt_catcher_objects` | `6569475c572d451f8d696a35d4f178b3` |
| Whale arena graph | `…/00640/enemy/scenes/scn_00640_bt_catcher_script` | `66c6f2ed…` |
| Whale body data | `ds/entities/npc/catchers/pe_ctw_whale` | `505f5b51…` |

In both replays the territory's scene record is the arena's scene and the territory is object 25 (titan) / 47
(whale) of the scene's own collection (`+0x80`); its unit resource is in none of the scene's collections. The
titan's scene has two prefab child scenes (a cutscene's objects and a wall's, each with an objects file of its
own), the whale's none; the whale's scene has a non-streaming collection (`+0x140`: objects that come with the
scene's own file).

**The by-Location request in the open world (area 200):** the link and the request were accepted, the titan's file
loaded (33 objects) and `arenaunload` released and unlinked it without a fault. Its objects by class: 7
`PhysicsCollisionInstance`, 1 `CollisionTrigger`, 2 `DSRuledNameCollisionTrigger`, 15 `DSLocator`, 1
`DSCatcherTerritoryLocator` (vtable `0x3daf128`, object 25: the index of the territory in the replay's instance
collection), 6 `DSTacticalPointGroup`, 1 `DSCatcherTitanPath`. None carries the territory UUID a replay shows
(`25077d01…`, a version-3 UUID): that one is the scene's copy.

### Inferred, each for a live read

- The file's own `DSCatcherTerritoryLocator` is a complete territory: the copy is made from it field by field, so it
  names the same unit resource (`+0x70`) and parameter. What the copy has and the template lacks: the derived UUID,
  the scene as parent node, whatever the scene's message set (`T+0x1e0`, the nav area) and a world transform composed
  with the scene's. `arenascene` inside a replay prints the qwords in which the two differ.
- The catcher manager lists a template as it lists a copy (`0x2a1cc50` takes any `DSCatcherTerritoryLocator` with a
  resource), and a fight runs on it once `catcherfar` has moved it.
- The arena's `Scene` object comes with a file of its area; `arenascene` inside a replay searches the streaming
  manager's loaded collections for the scene and the unit resource and prints the Location and UUID of each file.
  With the scene's own file streamed and handed to the loaded-objects dispatcher, the scene would register in the
  current tree and `arenaload .. scene` (the forced state) would let the engine instantiate, list and record by
  itself. Not built: the scene's file is not known yet.

### Commands

`arenascene titan|whale|UUID32 STAMP` reads and writes nothing: the manager (state, counts, each global scene), every
registered scene carrying the UUID with each ancestor and each child (all fields above; for objects, graph and
override graph references the handle, entry, flags byte, loaded object, link count, Location and target UUID), the
mission's resource, area, large scene and facts, the catcher territory and its body link. For each such scene: every
object (index, class, UUID, address) of its instance collection, of its objects file and of its non-streaming
collection; which of them lists the territory and its unit resource; the qwords of the first 0x200 bytes in which
the territory differs from the file's object at its index; and the loaded collections of the streaming manager
(the map at `SM+0xa0`) that list the scene or the unit resource, with Location and UUID. Also the mod's own
reference and file when `arenaload` made one, and what `arenaload .. scene` would do.

`arenaload titan|whale STAMP` (by Location). Checked before anything is written: lab, game thread, no load or Game
Over; no earlier `arenaload` outstanding; the streaming manager is the pinned class with its three slots, the five
prologues match and it is not shutting down; this world does not register the arena's scene; a catcher manager
exists and does not list the territory; the mod's handle is clean, its Location reads the arena's and its record's
`+0x2e8` is 0. Then `vt[+0x10]` links the mod's handle to the arena's Location and UUID; the entry is read back (its
UUID, the manager in the handle) and unlinked again when it is not that; then `vt[+0x38]` with level 8, the level the
arena's own scene used. The mod's storage is static: the handle, the Location as an engine String with a reference
count the engine's releases never exhaust, and a zeroed 0x400-byte record.

`arenaload titan|whale template STAMP` makes the same request and lets `arenaloaded` take the file's own territory
object.

`arenaloaded STAMP`, by Location: waits while the reference has no object. Refuses when the manager or the link
changed, when the object is not an `ObjectCollection`, when the territory names no unit resource, and when the
world lists another territory with that UUID. The territory is the object with the UUID a replay shows; a file has
none, and then the `DSCatcherTerritoryLocator` objects of the file are logged (index, UUID, unit resource, place)
and the command refuses, unless `template` was asked and the file holds exactly one: that object is taken, under
its own UUID. Otherwise, once: the mod's record gets the territory's centre and radius and is set at `T+0x1e0`
when that is null, and the territory is listed the game's way (`0x2a1cc50` on a collection holding it: the catcher
unit is made and asks for the body data). When the body data is loaded it reports complete and the mod asks
`catcherkeep` of the boss's type once. `catcherfar X Y Z T` then finds a kept, listed territory with a scene record,
a loaded body and the parameter resource the file itself names. No `arenakeep` and no `arenarestore`: the mod's
request keeps the file's objects, so nothing was unloaded and nothing needs restoring.

`arenaunload STAMP`, by Location: refused while a far fight borrows a territory or `catcherkeep` still holds this
one (`catcherfar_drop 1` first). A changed manager or link clears the receipt and calls nothing. Otherwise: the
territory unlisted when this world still lists it (`0x2a270c0`, which takes its unit away), `T+0x1e0` nulled when it
still reads the mod's record, `vt[+0x38]` with level 0, `vt[+0x20]`.

`arenaload titan|whale scene [MODE] STAMP` is the route for a world that registers the arena's scene unloaded
(none seen): it asks for the arena scene's highest ancestor below a global scene (the scene itself when it has
none), after checking that exactly one registered scene carries the UUID, every scene on the way up is a `Scene`,
the scenes are unloaded, the parent updates its children, the forced state is 0, no `ForceUnloadFact` on the way
reads set (except the mission's own unloading fact when the fact is used), the territory is not listed and the
prologues match. MODE 0 sets the mission's activation fact when the mission's large scene is the scene to load, then
`SetForcedActivation(scene, 1)`; 1 the fact only; 2 the forced state only. Its `arenaloaded` is read only and asks
`catcherkeep` and `arenakeep 1`; its `arenaunload` sets the forced state back to 0 when it still reads 1 and the
fact to false when it was set.

Pinned prologues: `0x1de3f30` `48 89 5c 24 20 55 56 57 41 54 41 55 41 56 41 57`, `0x1ddf0f0` `48 8b 02 4c 8b 08 4d 85
c9 74 20 49 83 79 10 00`, `0x1ddf180` `40 55 56 57 41 56 48 83 ec 58 48 8b 05 9f 1e 18`, `0x1de6240` `40 56 41 54 48 81
ec 88 00 00 00 80 b9 99 00 00`, `0x1de6930` `40 56 57 48 83 ec 28 80 b9 99 00 00 00 00 48 8b`; scene route: `0x241dec0`
`48 85 c9 74 0b 88 91 30 03 00 00 e9 c0 e8 ff ff`, `0x241c790` `48 89 5c 24 10 48 89 74 24 18 57 48 83 ec 50 48`,
`0x33c7010` `40 53 57 41 56 48 83 ec 40 48 8b 05 10 a0 b9 01`, `0x33c6e50` `48 89 5c 24 18 55 56 57 48 83 ec 50 48 8b 05
cd`.

### Live sequence to run

1. Inside the titan replay and the whale replay, before any keep: `arenascene titan` (`whale`). Lines that decide
   the next step: `instance ..` and `file ..` (the copies beside the templates, index by index); `territory instance
   .. against the file's object N .., differing qwords of 0x200:` with `instance/template +0x.. a/b` rows (what a
   template lacks); `the arena's scene .. is object N of collection .. Location ".." UUID ..` and `the unit resource
   .. Location ..` (the files to stream for a real scene); `streaming map: ..`.
2. Open world, settled: `arenaload titan template`, then `arenaloaded` every few seconds. Expect `taking the file's
   own territory object (a template ..): index 25 .. UUID .. unit resource 0x.. at ..`, `collection .. loaded with
   33 objects; territory .. radius .., unit resource .., scene record 0x0`, `scene record (T+0x1e0) set to the mod's
   record`, `listed the game's way (0x2a1cc50): listed 1`, `waiting: the unit resource's body data is not loaded
   yet`, then `loaded: ..` and `ARENALOAD holds: asking catcherkeep 3` with the keep's `SPAWN` lines. A unit resource
   of `0x0` in the first line means the template names none here: `arenaunload`.
3. `catcherkept`, `catcherfar X Y Z 3` on open ground, the fight, `catcherat_end 107`, `catcherfar_drop 0`,
   `catcherfar_drop 1`, `arenaunload`.
4. The same with `whale` (type 2).

### Crash risks

The streaming calls ran live in the open world without a fault (link, request, release, unlink). A template
territory was never a scene's object: no parent node, a place relative to its scene until `catcherfar` moves it, and
whatever else the differing qwords show; the game may read a field only a copy has. A file of another area may pull in
objects that expect their area. Listing the territory makes a catcher unit whose data the file's other objects
reference; objects that only a scene's activation registers stay unregistered. The record at `T+0x1e0` is not a
scene: safe for the two readers in the catcher code, unknown for a reader elsewhere that was not found. Until
`arenaunload` the territory and its unit are the open world's as far as the catcher manager knows; a save load in
between leaves the request in place and the listing gone (`arenaloaded` says so; `arenaunload` gives the request
back). `catcherfar`'s own checks (parameter resource, body data, free actor) still decide the fight. The scene route
carries the risks of a scene activated far from the player: its objects at their authored place, its graph program
starting by itself, and an activation fact that a save made in between carries.

### After a Game Over (job traps, 2026-11-24)

Live: after the titan killed the porter, `arenaunload` and `bosshit` were refused during the Game Over ("world/room
unavailable or loading"), so the request, the listing, the record and `catcherkeep`'s references stayed across the
Game Over and the reload. What the reload does to the mod's streaming reference is unknown. A job's titan or whale trap
(`mod/bosstrap.h`) therefore calls nothing while the game's loading or Game Over flags are set, forgets the fight it
made once the world is back (its actor id names another actor there), and then gives back the rest in order:
`catcherfar_drop 0`, the kept references of the boss's type, `arenaunload`. `arenaunload` (and `arenaloaded`) now also
check that the engine's entry the mod linked still names the arena's Location and UUID; when it does not (a load
dropped it), the receipt is cleared and nothing is called, and the mod's handle is left as it is (a new `arenaload` is
refused until the game restarts). Not run live yet.

### Two bosses of one type: the catcher unit's entity slots (2026-11-24, static + one live run)

**Evidence:** static (build 13300582), and the live two-titan run that showed the problem.

Live: `arenaload titan template pool 2` made the titan unit with two actors, and two keyed `catcherfar` fights
started on the one territory. The first titan had an entity, moved and had life; the second actor stayed at its spawn
place with LOD 0, no entity (`realization_flags` bit 47 only) and a fight record whose entity was 0. `multiboss`
printed `running 1` with two active records: `C+0xa0` is a 0/1 flag (`max(C+0xa0, 1)` in the request, cleared with
the last record), not a count of running fights.

Static:

- `0x22facd0` (the unit creation of the listing) calls the new unit's `vt[+0x48]` at `0x22fae08`. For the catcher
  unit (vtable `0x3daf530`) that is `0x2a00260`: it allocates the actor pool (`0x22f70c0` -> `vt[+0xb0]` `0x22f7110`,
  `R+0x20` MaxInstanceCount), then sizes the entity slots from `R+0x24` (`GameActorUnitResource.MaxEntityCount`, read
  at `0x2a00280`): count `unit+0x250`, array `unit+0x258` (0x38 bytes each: `+0x0` actor id, `+0x8` the entity being
  made, `+0x10` the entity, `+0x28` the actor, `+0x30` a state byte), free slot indices `unit+0x260` / `+0x268`.
- The catcher unit's update `vt[+0x90]` `0x2a85f30` runs each slot by its state (jump table `0x2a8652c`): 0 free; 1
  the entity is made from the body data (`R+0x38` -> `+0x38` EntityResource, `0x2380920`), state 2; 3 the actor is
  handed its entity (`0x22f6e90`), state 4 (in use); 5 the actor is taken back (`0x22f6ec0`), the slot freed. Then it
  measures every live actor not excluded (bit 1 of `actor+0xe0`) against the position the actor manager reports
  (`M->vt[+0x48]()->vt[+0x18]()`): with an actor without an entity (bit 0 of `+0xe0` clear), a free slot and no slot
  in states 1 or 2, the nearest such actor takes a free slot; with every slot in use and the farthest realized actor
  farther than the nearest unrealized one (and bit 2 of its `+0xe0` clear), the farthest one's slot goes to state 5.
  `0x22f9300` then moves LODs.
- So a unit has at most `R+0x24` entities whatever its pool. The titan's resource gives one slot: the nearer titan has
  the entity, the other actor waits without one (its record's entity stays 0) until it is the nearer one.

The mod: `arenaload BOSS template pool N` raises `R+0x24` to N as well when it is lower, before the listing makes the
unit, reads it back, and writes the original back at `arenaunload`. `multiboss` prints each catcher unit's entity
slots (`entity slots S used U (R+0x24 E)`), and its rules refuse one more fight of a type whose unit has no entity
slot beyond its live actors.

More than four catcher fights (2026-11-24, static): nothing in the binary limits keyed fights to four. The request
(`0x2a01b00`) and the self-registering path (`0x2a6d920`) append to a growing record array (capacity
`n + n/8 + 2`, `0x2a023fd..0x2a02499`); both make the four effect slots once (`0x2f26d30(.., 4)`, the loop at
`0x2a02374` / `0x2a6ddf3`) and take one only while the free count `C+0xd8` is above 0, else `record+0x104 = -1`. Every
use of the index checks `-1`: the record update (`0x2a02e43`) and the removal (`0x2a72536`) are the only other sites
that index `C+0xd0` with it in the catcher code (`0x29a0000..0x2b20000`). The unit init (`0x2a00260`) grows the entity slot array to `R+0x24` with no bound of its
own, and its update (`0x2a85f30`) loops over `unit+0x250`. A unit is not made only when its ids would pass `0x2000`
(`first + R+0x20`), far above a pool of 16. Several far fights on one territory are the mod's sharing path (the first
moves it, the others share it "not moved" and must start inside its radius), with no count of its own. So
`multiboss cap N STAMP` (lab gate, 1..64 since 2026-11-24, see [Titans and whales at will](#titans-and-whales-at-will-bossapi)) raises the keyed-fight limit of the lab's spawner lines, and
`arenaload titan template pool N` takes N up to that limit (8 without it); fights beyond the fourth have no effect slot
(the record's slot `-1`: the slot's `+0x30`/`+0x34` fight values are not written for them; what the slots drive is not
traced). The limit goes back to 4 with `multiboss cap STAMP` and at any world change; the job runner keeps its own 2.

### A titan far from its arena walks to the arena's path (2026-11-24, static + live positions)

**Evidence:** static (build 13300582); the titan's places in three live runs.

Live: a titan made by `catcherfar` (direct, job trap, two titans) moved towards the world's origin. From the samples:
1163,312.6 -> 1145.3,307.9 (direction -0.966,-0.257; towards 0,0 -0.966,-0.259) killed a porter standing 12 m off
that line; 1078,395 -> 1029,378 (-0.945,-0.330; towards 0,0 -0.939,-0.344) went past a porter inside a building; a
job's titan with the porter 35 m and 45 m east of it (the origin's other side) never reached him in three minutes.

Static:

- The arena's file (`scn_00610_titan_resource`, 33 objects) holds a `DSCatcherTitanPath` (vtable `0x3db4d88`, a
  `Route`), beside the template territory at 0,0,0, `DSLocator`s and `DSTacticalPointGroup`s. Its message table
  (`0x4c09fc0`) has one handler, `MsgInit` `0x2ae6ee0`, a jump to `0x2aba090`, which stores `path+0x90` (its
  `WeakPtrRTTITarget`) into the weak slot `*(image+0x7befe48)`: the last path initialised is the titan path.
- `DSCatcherTitanComponent`'s `MsgUpdateAIFact` (`0x2a67990`) sets the titan's AI facts: `disturbed_ai` (an
  animation tag of `component+0x268`, or the Cutscene game-state bit), and while the slot names a path `has_path`,
  `player_position_on_path` (`0x2aabf20(path, out, &porter+0x270)`: the nearest point of the path to the porter) and
  `to_player_on_path_distance` (from the titan's entity place `entity+0xc8`); then `player_position`,
  `to_player_distance` and `to_player_heading` from the porter (`0x283ec70()+0x270`).
- The path's geometry: `Route` nodes at `+0x70` (count) / `+0x78` (array of node pointers); `0x2aabc90` and
  `0x2aacb70` read each node's world place from `node+0x20` (3 doubles) as it is, with no transform of the route's.
- The fight request's spawn transform (`0x2a03d8f`) and the catcher actor's init (`0x2a0e0f4`, `actor+0x80`) also
  take the titan path.
- `DSCatcherTitanParameter` (`DSCatcherTitanComponentResource+0x30`): `PhaseParameters`, `RangeParameters`,
  `DefaultStartMoveDistance` `+0x40`, `DefaultEndMoveDistance` `+0x44`, `NoMovePumpTarLevel` `+0x48`, rapid move
  `+0x4c..+0x54`.

Inferred here, established in the next section from the move action's code: the titan moves along its path towards
the porter's nearest point on it. The template's path lies around the template territory's own centre, so far from the
arena that point is near the origin whatever the porter does, and the titan walks off unless the porter happens to
stand on that line.

The mod: `catcherfar` of a titan moves every node of the titan path by the territory's move when all nodes lie within
the territory's radius (+50 m) of its own centre and no other far fight moved it; `catcherfar_drop` (and a refusal
after the move) puts each node back while the slot still names that path with the same nodes where the move put
them. `multiboss` prints the path (`MULTIBOSS titan path ADDRESS nodes N from X,Y,Z to X,Y,Z`) and the move
(`MULTIBOSS mod titan path ... moved by ...`). Not established: whether the tactical points and locators of the same
file (also around 0,0,0) steer the titan too; the live check is the titan's direction with the porter on the far side.

### How a titan picks where to go (2026-11-24, static)

**Evidence:** static (build 13300582), read from the titan's move action; checked against the places of three live runs
(dtitan, ate1, mb5). What the AI planner asks for and when (its domain is game data) is not in the executable.

The move action:

- `DSCatcherTitanComponent` (type `0x4c02a30`, vtable `0x3dae7a0`, made by `0x29f2db0`) makes, in its `MsgEntityInit`
  (`0x2a3be60`), a helper (0xb0 bytes, vtable `0x3db1c50`): `+0x8` the entity, `+0x80` the titan path's weak
  reference (copied from `*(image+0x7befe48)` by the helper's init `0x2a0e010`), and through the notify `0x3dee0fdc`
  (`DSCatcherTitanMessageHandler` `0x2a92380`) `+0x98` = component `+0xe0`, `+0x78` = component `+0x250` (the
  animation variables), `+0xa0` = component `+0xdb8` (the `DSCatcherTitanParameter`, `resource+0x30`).
- The helper's init registers the AI action `0x13a484e0` with the callback `0x2a931b0`: an update with the frame time
  goes to `0x2a4ad40`, a start or end to `0x2a47850`. At the start, with no path (`+0x80` null), the action reports
  done at once (`*result = 1`): without a titan path the titan does not walk at all. At the end it clears the move
  variables.
- Component `+0xe0` (3 doubles) is the place the titan follows: the porter's (`0x283ec70()+0x270`) at `MsgEntityInit`
  (`0x2a3f335`), then each update through the player's position binding (`0x2a86550`, called at `0x2a5eb1c`), with
  `+0x22c` its distance from the entity's place (`entity+0xc8`) and `+0x120` its velocity.
- The update `0x2a4ad40`: the steer point is `0x2aac560(path, titan place, target)`: `0x2aabc90` gives each place's
  nearest point on the path as a parameter t (segment index + fraction, 3D), and `0x2aab2b0` walks from the titan's t
  towards the target's t for at most 30 m of path (`0x3b88e88`), returning the point reached. The heading to it (in
  the entity's frame) goes to animation variables 6 and 7 (`0x29b1850`).
- Not moving: it starts when the target is farther than `DefaultStartMoveDistance` (`parameter+0x40`) AND the target's
  nearest path point (`0x2aabf20`) is more than 15 m from the titan (225 at `0x3d84d20`, squared). Moving: it stops when
  the target is within `DefaultEndMoveDistance` (`+0x44`), when that point comes within 15 m, or when the heading
  change exceeds 90 degrees (`0x3bd6064`: it turns first). The move flag is animation variable index `[0]` of the
  component's table (`+0x250`: `+0x8` indices, `+0x40` graph, values at `graph+0x58`, 0x30 apart, value `+0x20`).
- Component `+0x214` flags: bit 3 (no move) skips all of it; the update sets it (`0x2a5d4f2`) while the tar level
  (component `+0x9c`) is at or above `NoMovePumpTarLevel` (`+0x48`) or an animation tag holds the titan. `MsgEntityInit`
  sets bits 3-6 (`0x2a3f44d`); the first update decides them again.
- The fight request's spawn transform (`0x2a03d67`) places the titan at the spawn point and only turns it towards the
  same steer point (`0x2aac560` from the spawn place).

So the titan never walks straight at the porter: it walks along the path towards his nearest path point and stops by
him (end distance) or by that point. Far from the path (dtitan: the template path near the origin, 1.2 km away) both
nearest points are the path's end, so it walks straight to that end, and the porter 40 m west stood 12 m off that line:
it stopped by him and killed him. Moved with the territory (ate1) the path runs in -y through the trap: the porter 35 m
east had his nearest path point within a few metres of the titan, below 15 m, so it never set off.

The mod: `catcherfar ... path=toward` (the job driver's choice, `spawners::JobPath`) lays the path's nodes on a
straight line from 30 m behind the point through the porter's place at the call to at least 60 m past him (the
template's spacing and heights kept, stretched when its line is shorter), so his nearest path point is his own place;
`path=move` (the lab default) and `path=keep` stay for comparison. `multiboss` prints each titan fight's controller
(`MULTIBOSS titan controller ...`: the place it follows, distance, flags, move flag, start and end distances) and what
the move action would do with the path now (stays, held, or walks to the steer point); `bossstate` has the same fields
in `ai.titan_controller`. Not established: the start and end distances' values (data), when the planner runs the move
action, and whether the titan attacks only once near.

### A titan must leave before its world is torn down (2026-11-24, static + live crash)

**Evidence:** static (build 13300582) from the crash's stack and the executable; one live crash (job titan trap, the
boss won, the Game Over, then the load: access violation reading `0x70` at `0x235e9ae` on the main thread, stack
`0x2a51dcf`, `0x237c5c3`, `0x237b4b1`, `0x2379fbf`, `0x2373152`, `0x357ef42`, `0x262719c`); its dump's stack names the
titan's component and entity the mod's log printed for that fight.

Established in the executable:

- `0x235e990(entity, parent, flags)` sets an entity's parent; its first read is `entity+0x70` (the parent) with no
  null check, so a null entity faults at `0x235e9ae` reading `0x70`.
- `DSCatcherTitanComponent` (type `0x4c02a30`; message table `+0x78` -> `0x4c02df0`, pairs of message type and handler)
  handles `MsgPrepareForRemoval` (`0x4b032a0`) with the thunk `0x2a92230` -> `0x2a51d90`. That handler takes three weak
  references of the component, `+0xd60`, `+0xd78`, `+0xd90` (each points at an entity's `+0x20`), detaches each entity
  (`0x235e990(child, 0, 0)`) and removes it (`0x235b8f0`: the world `*(image+0x7bc4e70)`, `vt[+0x20]`), with no null
  check. The crash's dump has the component in the handler's saved `rbp` and `rsi = component+0xd60` holding 0.
- The three are the titan's child entities: `MsgEntityInit` (`0x2a3be60`, at `0x2a3ea25..0x2a3ebfe`) makes each from
  `DSCatcherTitanComponentResource` (reflection: `AmelieResource` `+0x48`, `HiggsResource` `+0x50`, `TarBallResource`
  `+0x58`, `EntityResource`s) through `vt[+0x88]` (`0x22b74b0`, which calls `vt[+0x80]` with a default transform; inferred: a new entity),
  parents it to the titan (`0x235e990(child, titan, 0)`) and adds it to the world (`vt[+0x18]`).
- The world removes entities from a pending list (`world+0x2d8`, count `+0x2d0`), flushed by `0x2379df0` from the
  world's `vt[+0x10]` (`0x357ef30` -> `0x23730a0`); the crash's flush came from `0x2627130`, which first deletes two
  objects it owns (`+0x8f8`, `+0x900`, `vt[+0x8]` with 1) and then flushes (by its shape a teardown; inferred). Each
  removal `0x237b390(world, entity, flags)` sends the entity's components a message at `0x237b4ac` (the crash reached
  the titan's `MsgPrepareForRemoval` handler from there), detaches and removes the children still attached (`entity+0x78`), detaches the
  entity from its parent and clears every weak reference to it (`0x191c8c0` on `entity+0x20`, `0x237b778`).

So a titan whose children were removed first faults in its own `MsgPrepareForRemoval`. The titan path is not read
there. Its readers (`0x2aabc90`, `0x2aacb70`, `0x2aab2b0`, `0x2aabf20`, `0x2aac560`) use only the route's `+0x70` and
`+0x78` and each node's place `+0x20..+0x30`: nothing derived from the places is cached, so the mod's rewritten nodes
(`path=move`, `path=toward`) are consistent with what the game reads.

- The world `*(image+0x7bc4e70)` is of the class with vtable `0x3d5d140`: the crash's teardown calls its `vt[+0x10]`
  at `0x2627199` and lands in `0x357ef30` (frame `0x357ef42`), that vtable's `+0x10`; the base class's vtable
  `0x3d07ec8` (`+0x10` `0x23730a0`, `+0x20` `0x237ae10`) is not the object's (live tgo2: a check expecting it refused).
  Its `vt[+0x20]`, `0x3587110` (reached by `0x235b8f0(entity)`, which loads the world from `*(image+0x7bc4e70)`),
  returns unless bit 29 of `entity+0x88` is set, keeps a list of its own for some entity kinds (`world+0x438`), then
  calls the base removal `0x237ae10(world, entity, flags, mode)`, which does nothing unless bit 29 of
  `entity+0x88` (in the world) is set, clears it and sets bit 30, then removes the entity at once (`0x237b390`) unless
  the world is in its own update (`world+0x131`, `+0x132`, `+0x3f4`, `+0x3f5`) or the mode is 1, when it appends it to
  the pending list. A second removal of the same entity is therefore a no-op.

Live (tgo1): the job driver released the titan's actor in the Game Over (`0x22fbd10`, record inactive, "release
verified") and the load still crashed the same way, with the same titan entity and component in the dump. So the
actor's release does not take the titan's entity out of the world: the catcher unit's slot cleanup (`0x2a02650`) only
hands its slot object to `0x2372cb0` and drops a reference; `0x2372cb0` marks it (`+0x169`) in a group list
(`*(image+0x7bc4e80)`) and frees that group only once every member is marked (what the groups are: inferred, spawn groups).
Inferred, not established: which teardown step removes the children before the titan; the direct probe dtitan's
release in the Game Over proves nothing about the load (the probe stopped the game while it loaded).

The mod: the job driver ends a titan's fight (its actor released by id) once the Game Over shows while the fight's
world still stands (no load flag, the same porter entity and catcher manager since the boss won), never once a load
began (`bosstrap.h`), and after every release of a titan fight it takes the titan's entity (the fight record's) out of
the world with `0x235b8f0`: only while the entity is in the world, has one titan component naming it, and all three
children are there, attached to it and in the world (one missing is the crash itself: nothing is called), with the
function's 16 bytes, the world's vtable (`image+0x3d5d140`) and its `vt[+0x20]` (`image+0x3587110`) checked (a
refusal prints the values read and expected); the read-back (bit 31: removed, its
`MsgPrepareForRemoval` ran; the children's references cleared) is logged. The territory, path and arena are given back
in the world after it as before, each object checked again (the path only while the slot still names that
`DSCatcherTitanPath`, with the same node pointers, each node where the mod put it). The lab lines get the same: every
`catcherat_end 7|107` of a titan fight and every `catcherfar_drop 0` of a titan's far fight takes the entity of that
fight's record out afterwards (not when another active record names the same entity), and once a Game Over shows while
the world still stands each active titan fight the lab lines made is ended by its id so (`bosstrap.h` GameOverWatch;
not a job driver's). Not covered: a load that starts with no Game Over shown first (the world is going before anything
can be ended in it).

### Each titan's own path: path=hold (2026-11-24, static)

**Evidence:** static (build 13300582), read from the titan component's init, the move helper's methods and the
engine's weak references; no live run yet. The problem it answers is live: ten titans made with keyed
`catcherfar ... path=move` at points 15-20 m apart all walked the one titan path and met in one bunch.

Established in the executable:

- Each titan has its own reference to a path. `DSCatcherTitanComponent`'s `MsgEntityInit` (`0x2a3be60`) allocates the
  move helper (0xb0 bytes, vtable `0x3db1c50`, `0x2a3bec2..0x2a3bf41`) and appends it (`0x1904030`) to the helpers of
  the entity's AI agent: `0x34f0040(entity)` finds the entity's `AIIndividualComponent` (type `0x4e096b0`, vtable
  `0x3dc9c10` from its factory `0x34c5880`) and returns `*(component+0x50)`; `0x2e616a0` makes the agent there
  (0x30 bytes, vtable `0x3dc37f8`, stored at `+0x3c50`), the helpers at agent `+0x18` (count), `+0x1c` (capacity),
  `+0x20` (array). Helper `+0x8` is agent `+0x28`; the move action reads it as the titan's entity (place `+0xc8`,
  rotation `+0xe0`).
- Helper `+0x80` is a weak reference (three qwords: target, previous, next). The helper's init (`vt[+0x8]`,
  `0x2a0e010`) copies the global slot `*(image+0x7befe48)` into it at `0x2a0e0f4..0x2a0e138`: `0x191c810` (unlink),
  store, `0x191c790` (link). Link and unlink take a lock chosen by the target's address (`crc32`, 64 buckets) and keep a
  list: the target's `+0x8` is the head, a reference's `+0x8` the previous, `+0x10` the next. The helper's destructor
  (`0x29f9960`) unlinks it.
- Only the move action reads helper `+0x80`: the start (`0x2a47850`; null: done at once) and the update (`0x2a4ad40`,
  at `0x2a4adb0`, `0x2a4b324`, `0x2a4b3f8`, each `target - 0x90`). A search of the catcher code (`0x29a0000..0x2b20000`)
  for `- 0x90` conversions and for the global slot finds no other reader. The global slot itself is read by the fight
  request's spawn transform (`0x2a03d8f`), the helper's init and `MsgUpdateAIFact` (`0x2a67a50`, `0x2a67aa8`).
- The path readers it calls (`0x2aac560` -> `0x2aabc90`, `0x2aab2b0` -> `0x2aacb70`, and `0x2aabf20`) read only the
  route's `+0x70` (count) and `+0x78` (node array) and each node's place `+0x20..+0x37`; nothing of the route's class.
  `0x2aabc90` reads `+0x70` with no null check: the update must never run with a null path (the start's check is the
  only one).

So `path=hold` (lab line `catcherfar X Y Z 3 S K path=hold`): the global titan path is not moved (as `keep`); once the
fight's record has an entity and its move helper is found (the entity's `AIIndividualComponent` or derived, the agent
of vtable `0x3dc37f8`, the one helper of vtable `0x3db1c50` whose `+0x8` is the entity), the mod points the helper's
reference at a route of its own, the same way the init does (unlink, store, link). The AI component is found as
`0x34f0040` finds it, through the game's lookup by type `0x22b2a60` on `entity+0x90`: the entity's component type
ids (u16, sorted) at `entity+0xa8` (count `entity+0xa0`), the components at `entity+0x98` in the same order, the first
id `i` with `(u16)(i - id) <= range`, where `id` and `range` are the type object's u16 `+0x0` and `+0x2`
(`0x4e096b0`; `0xffff` in the file, given at start-up), so a derived class matches. Live (showcase, first run): the
titan's AI component is not vtable `0x3dc9c10` (the first version matched only that one and found nothing); the
`not found` line now lists the entity's component vtables with their type ids. The routes (16) are memory the mod
allocates once and never frees, outside the DLL's image, so a titan torn down later, or after a lab reload of the
DLL, unlinks itself from memory that is still mapped. A route: count 9, a node array, each node's place on a ring of 2 m around the fight's point at
the titan's height (the last node is the first again); the route has no class word. It is laid only while its list
head is 0 (no helper links it), so a titan of an old fight never sees it rewritten; while linked only the nodes'
height follows the titan's (on the game thread, where the readers run). It is set only on the game thread in a loaded
world (no load or Game Over) that is the fight's own (the far-fight world count and catcher manager unchanged since
`catcherfar`, the same porter entity), while the catcher manager's record of that actor is active and a titan's; it is
set again when the helper names another path (a new entity's helper takes the global path again). After a world
change it is never written again. The global path, and with it the AI facts `has_path`, `player_position_on_path` and
`to_player_on_path_distance`, stays as the game has it.

Inferred from the move action's rules above, not seen yet: with the porter's nearest point on the ring always within
2 m of the point, the titan does not set off while it is within about 15 m of the point (13-17 m by the porter's side)
and walks back along the ring's direction when farther, so each titan stays by its own point. Unknown: what the AI
planner does when the move action stays (whether the titan turns towards the porter and attacks when he comes near),
and whether another action (the rapid move,
`DSCatcherTitanParameter+0x4c..+0x54`) moves it without a path.

`multiboss` prints for each titan `move helper H path P (its own, 9 nodes)` and judges the move action with that path,
and for each held fight `MULTIBOSS mod hold key K titan ID point X,Y,Z route N ADDRESS linked yes set N time(s); titan
at X,Y,Z D m from its point, move helper H path P (its own)`; `bossstate` adds `move_helper`, `path`, `own_path` and
`path_nodes` under `ai.titan_controller` beside each actor's `position`. The live check: ten held titans 15-20 m apart,
each titan's position sampled for 30 s stays within 15 m (horizontal) of its own point, and every hold line says
`linked yes` and `(its own)`.

## Porter invulnerability for the lab (godmode)

**Evidence:** Static, 2026-11-24 (read-only disassembly of the pinned executable; nothing called, no live run).
Fake-memory tests only (`godmode_test.cpp`). The mod's use is `mod/godmode.h`; the command is in
[debug-menu.md](../docs/reference/debug-menu.md#porter-invulnerability-godmode).

How the game decides whether the porter loses blood or dies, and the switches it has for it. RVAs from `0x140000000`.

**Established - the porter's components.** `E+0x54c0` is the `DSPlayerParamComponent` (type `0x4bc89d0`, size
`0x83b0`, vtable `0x3d7cb10`), `E+0x54e0` the `DSPlayerLifeComponent` (type `0x4bc8b50`, size `0x3d0`, vtable
`0x3d7cbb0`): the porter's init looks each up with `FindComponentByType` (`0x22b2a60`) at `0x271fbf6..0x271fc64`. A
component's owner is at `+0x48` (`EntityComponent_ExportedRemove`, `0x23618c0`). The life component holds blood at
`+0xc0` of `+0xc4` (constructor `0x26f4a90`; "Blood, stamina and battery: the real values").

**Established - the action-state flags.** The reflected enum `EDSPlayerActionStateExported` (values `0x3d8fd70`, 265
names, enum record `0x4bd7150`) names bit indices into a bitset at `Params+0x5b0`. The game's helpers set and clear
one bit through a player state's owner: `0x27e3820` (set) and `0x27ed4f0` (clear) take `*(*(state+0x50)+0x428)`, the
parameter component (`P+0x428 = *(E+0x54c0)` was read live, "Assisting the BT struggle"), and write
`[Params + 4*(i>>5) + 0x5b0]`. The ones that matter here:

| Name | Index | Word, bit | Read by |
|---|---:|---|---|
| `NO_DAMAGE` | `0xd7` | `Params+0x5c8`, 23 | Blood setter `0x27400f0` (`0x2740120`): a value below the current blood is not written. The second gauge setter `0x273f680` (`0x273f69f`) the same. |
| `NO_DAMAGE_HIT` | `0xd8` | `Params+0x5c8`, 24 | The porter's damage routine `0x271c150` (`0x271c20c`): jumps past the whole hit (add-blood `0x27023c0`, hit reactions) to its end `0x271c853`. Also `0x28d4297` skips a sub-state 5 request after a height check. |
| `NEVER_DEAD` | `0xd9` | `Params+0x5c8`, 25 | Blood setter (`0x2740106`): the value is raised to at least 1.0 (`0x3b87f94`) before it is written. |
| `NO_DAMAGE_ONCE`, `NO_DAMAGE_HIT_ONCE`, `NEVER_DEAD_ONCE` | `0xf9`..`0xfb` | `Params+0x5cc`, 25..27 | The same sites; inside the `VOLATILE_START`..`VOLATILE_END` range (`0xf3`..`0x105`), so per frame. |

The blood setter reads the flags through `*(S+0x98)` (`0x27400f6`), S the life component; the damage routine through
`*(rdi+0x98)` (`0x271c1ec`), and the parameter component's `MsgDamage` handler `0x271bc60` (its message table
`0x4bc8c10`, referenced from the type at `0x4bc8a48`) calls it with `*(Params+0x2e0)`. **Inferred:** `*(S+0x98)` is the
parameter component; the mod requires it to equal `*(E+0x54c0)` before it writes. **Established - the game clears
some of them:** `0x2855818` clears `NO_DAMAGE`, `0x285c47c` and `0x28e2b28` clear `NO_DAMAGE_HIT`, `0x285cbd7` and
`0x28fe9e5` set `NO_DAMAGE_HIT` (state code). No constant-index clear of `NEVER_DEAD` was found; data-driven state lists
(`0x28c32cf` stores `0xd6`/`0xd9`/`0xd7` into one) may still change them. So a holder sets the bits again whenever they
are missing.

**Established - the game's debug god mode.** A settings object at `*(image+0x7be6a50)` has script methods (table
`0x4f10b58..`): `SaveConfig`, `IsSPAllUnlocked`, `SetMPAllUnlocked`, `SetNoInactivityCheck`, `SetGodMode` (`0x38282b0`:
clamps to 0..2 and stores `+0x24`), `GetGodMode` (`0x38282f0`), `EnableInfiniteAmmo`, ... The enum `EGodMode` (`0x3f5abb0`)
is Off 0, On 1, Invulnerable 2. `ControlledEntity` (vtable `0x3ee9140`) slot `+0x70` is `0x34f6f20`: true when the
entity's controlling player (virtual `+0xd0`) is local (`+0x78` set, `+0x79` clear) and god mode is 2, else the base
`0x2350c60` (destructibility `E+0xc0` present: its byte `+0x58`, which `Entity_ExportedSetInvulnerable` writes through
`0x23ecfd0`; absent: **true**). `0x34f6ee0` (god mode at least 1 for that local player) is called by the humanoid
lethal-damage handler `0x373d270` (`MsgLethalDamageApplied` in the humanoid table `0x4ec1830`): with god mode or
invulnerability and no forcing damage flag (`+0x18 & 6`) it only sets the message's byte `+0xc0` (inferred: its
`DeathAborted` member) and returns; also by `0x36d3c43`, `0x35373a4`
and `0x360c4c2`. `DSPlayerEntity` (vtable `0x3d7d0d8`) overrides `+0x70` with `0x3738260` (a check on `E+0x5d0`, then
`0x34f6f20`). `ControlledEntity_ExportedIsGodMode` is `0x34fd640`. `0x262a6d5` copies "god mode at least 1" into bit 2
of a player record's `+0x138` (packed like network player data; its use is **unknown**). The DS player's own damage
path (`0x271bc00` -> `0x271c150`) does not read god mode: for blood the flags above are what count. Who sets god mode
in a retail game is **unknown** (the script table is the only writer found).

**Established - deaths the switches do not reach.**

- A catcher's catch: `0x2a2cb91..0x2a2ccf6` (catcher base, on its animation text event `0x1f3aa0f8`) sets the
  annihilation point in the catcher manager (`*(image+0x7bee060)+0x2d0`) and requests game state bit 17 (`0x20000`, the
  annihilation candidate) through `0x2dce3d0`, with no check of the porter's flags, god mode or blood, **but only while
  the catcher's byte `+0x262` (it holds the porter) is set**. The catcher's update clears that byte (`0x2a573eb`) and
  sets it again (`0x2a57462`) only when `0x26eb610(*(r14+0x70))` names the catcher's own entity (`+0x48`). That query
  takes the porter's controller C (type `0x4bb2770`), slot 16 of the player state (`*(C+0x5370)+0x80`, T, the drag
  state) and asks `0x28c6770`, which reads the actor handle at `*(T+0xd8)+0x4a0+0xc` (`0x27a6320`; `0x1fffff` is none)
  and returns its body. So every catcher's annihilation through this event needs the porter's slot 16 to hold that
  catcher's handle. The live titan catch (height about 187, then Game Over) and the whale's tar (Game Over with
  Annihilation after about 46 s) are **inferred** to be this sequence.
- Ending a catch the game's way: the player state scheduler (`0x2993f00`, called from `0x2729fae` and `0x27edd4b`) runs,
  per slot, `+0x68` (blocked/active test), `+0x8` (wants to enter: sets bit 1), the update `+0x10`, and first of all, for
  any slot whose byte `+8` has bit 2, the slot's exit `+0x50` (`0x2993f4c`; for T `0x27d1ed0`: unregisters it, calls
  the state's exit `0x28e1e80`, which exits the active sub-state, whose exit releases the catcher's handle through
  `0x28d0c00`, and clears bits 0 and 2). The scheduler sets bit 2 itself when a slot's condition ends. `godmode` sets
  it while T is active (bit 0) and holds a catcher handle, after reading the chain twice the same; the catcher then no
  longer finds itself holding the porter and keeps fighting. **Unknown:** whether a catcher grabs again at once (a
  catch-and-release loop is possible), where a porter let go in mid-air lands (the fall is covered by the flags), and
  whether the scheduler may enter the slot again before the catcher's event in the same frame.
- The BT drag (player state slot 16, sub-state 4; "Assisting the BT struggle") ends at the catcher unless it is let go.
  The game lets go when the drag's progress `T+0x3c8` reaches `Params+0x1144`; at the drag path's end it adds
  `Params+0x1160 * T+0x2c8`, 100 of 100 in the live probe of 2026-11-22. The mod writes the threshold in internal phase 3
  (the same guard as `group_pull_free`), and the game's own exit cleans up. With a catcher handle in the drag
  context, the exit request above comes first.
- Blood reaching zero posts game state bit 42 (`0x27401ef`); the death state (`0x28fd5a2`) posts the same. The death
  states' own zeroing goes through the setter too (`0x28d43ce`..`0x28d46d2`, `0x28fd717`), so `NEVER_DEAD` floors it at
  1; a death state entered by another route (a script's `DSPlayerSystem_sExportedSetDeath`) is not stopped.
- Requests not tied to a catch: a game-flow class (vtable slot at `0x3ed1328`) asks Annihilation at `0x33ea460` and Game
  Over at `0x33ea500` (`0x33ea509`) from fields its mission handlers set; which missions use them (a boss fight's failure
  condition, the whale's tar after a time?) is **unknown**, and godmode does not stop them.

**What `godmode on` writes (In development, not yet run live).** The three bits `Params+0x5c8 |= 0x3800000` every tick
they are missing; god mode `*(image+0x7be6a50)+0x24` raised from 0 to 1 (On; 2 is not used, since it changes
`IsInvulnerable` for every caller, AI included); blood set to its maximum with the setter when lower and above zero;
a drag let go at its threshold; a catch ended through slot 16's exit request (`T+8 |= 4`). Pinned before any write: the setter's first 52 bytes, the `NO_DAMAGE_HIT` test at
`0x271c20c`, the flag helper `0x27ed4f0` and its `+0x5b0` store at `0x27ed519`, and the god-mode compare at `0x34f6efe`, the scheduler's exit test `0x2993f4c`, the catcher's query `0x26eb6aa`, the
context getter `0x27a6320` and the handle test `0x28c6795`.
At off: only the bits it added are cleared, and god mode is put back when it is still 1. At a world change nothing of
the old porter is written.

**Live check to run:** `godmode on`, then let a lab titan reach the porter and a whale attack and flood the area.
Expect `godmode.flags` 58720256 (`0x3800000`) and `godmode.blood` equal to `full` in the status JSON throughout, rising
`reasserts` when the game clears a flag, no Game Over from blood, and `catches_ended` rising each time a titan or the
whale grabs him, with no Annihilation. A Game Over with Annihilation and `catches_ended` unchanged would point to the
game-flow requests above (not a catch).

## Unit census

Engineering reference for the read-only lab command `unitcensus` (`mod/unitcensus.h`; use and output format in
[debug-menu.md](../docs/reference/debug-menu.md#unit-census-unitcensus)), probe 1 of the
[spawn atlas](../research/spawn-atlas.md#live-probes-that-unblock-the-most). **In development, 2026-11-24.** Read in the
pinned executable (build 13300582) and tested on fake memory; not run in a game.

**Established in the executable.**

- Every actor unit class's vtable slot 0 is its reflected type getter, `lea rax,[rip+descriptor]; ret`
  (`48 8d 05 disp32 c3`). A type object (descriptor) holds the u16 type id at `+0x0` and its range at `+0x2` (both
  `0xffff` in the file, given at start-up) and its name at `+0x40`. A type derives from a base when
  `(u16)(id - base id) <= base range` (the test of `0x22b2a60`). The census names each unit by its own type object and
  puts it in the family whose base it derives from with the narrowest range; before the ids are given only the base's
  own type object matches.
- Unit type objects (the families): `GameActorUnit` `0x4af0d60` (every unit), catcher `0x4c00950`, catcher jellyfish
  `0x4bfa4e0`, gazer `0x4bf05b0`, MULE `0x4c0d9b0`, MULE camp `0x4c169d0`, Higgs `0x4cac3d0`, Cliff `0x4cae750`, Amelie
  `0x4cc05e0`, airplane `0x4c762f0`, fixed gun `0x4da9110`, shell launcher `0x4c721f0`, delivery bot `0x4c1b9a0`,
  delivery point `0x4c39290`, baggage `0x4c36f50`, cart `0x4bab950`, truck `0x4ca6f70`, motorbike `0x4ca6790`, speed
  car `0x4ca7840`, player `0x4bc6c40`. Their vtables are in the [spawn atlas](../research/spawn-atlas.md#identity-and-how-the-game-makes-each-kind).
- `0x22f78f0(unit)` returns `*(unit+0x80)+0x24` (MaxEntityCount); it is called at each realization by the gazer unit
  (`0x2997a99`, `0x2997c7a`), the MULE actor and unit (`0x2ab4f64`, `0x2ae1f26`), the delivery bot (`0x2b6c0dd`) and
  the fixed gun (`0x32b653a`). The catcher unit instead sizes its entity slots once at init (`0x2a00260`).
- The direct callers of the pool insertion `0x2dcff20` are `0x2b2e321` (MULE reinforcement), `0x2b2f215` (a second
  MULE manager request) and `0x2b7841c` (delivery bots); every other creation goes through a unit's `vt[+0x28]`.

**Read by the census** (every read guarded; no write, no call): the actor manager's units (`M+0x440/+0x448`, at most
1024); per unit the first id `+0x30`, pool `+0x40`, actors `+0x48` (at most 8192; live byte `+0x20`, LOD `+0x24`,
id `+0x8`, MULE camp actor id `+0x374`), resource `+0x80` and `+0x250` (MULE family: reinforcements made; catcher: entity
slots); per resource its class, OriginalUUID `+0x40`, object UUID `+0x8`, `+0x20`, `+0x24`, default byte `+0x30`, the
body stream `+0x38` (handle, entry, flags byte bit 7 loaded, Location and UUID), the type byte `+0x58`, and for the MULE
family `+0x60`, `+0x68`, `+0x70`, `+0x78`, `+0x80`, for the catcher the parameter `+0x60`; the reinforcement ids
(`image+0x7bf0fe0`); the catcher manager's records and territories; the gazer manager's timefall and BT area counts, the
MULE manager's camps, the hunter manager's crowd word; and, unless `noloc`, the file each unit resource and
territory came with, the first found of: (1) object of a registered scene's instance collection (`scene+0x80`) or
non-streaming collection (`+0x140`), nested collections walked, the Location being the scene's objects file
(`scene+0x158`, a streaming reference); (2) object of a loaded file collection of the streaming manager's Location map
(`SM+0xa0`); (3) a file collection's object whose UUID (`+0x8`) is the resource's OriginalUUID (`+0x40`): its template.
At most 65536 objects per collection and 4 million in all (then `TRUNCATED`). The summary gives the wall time.

**Live (2026-11-24, open ground, a MULE camp, the BT area by 668,252; the first version):** 18-19 units, every class,
pool, `R+0x24`, MuleType and body Location read without a fault (quad catcher pool 4, body
`ds/entities/npc/catchers/pe_ctq_quad`; gazer pool 256, `R+0x24` 15; jellyfish 400; ghost catcher pool 1; MULE units
32, 64, 90, 48; the quad territory at 717.3,252.4,155.7 radius 230). The search of the file collections alone found
nothing (7911 entries, 278 collections, 1279 objects, 0 holders): the live units' resources and territories are the
scenes' copies (as the arena scenes showed: a scene instantiates its objects file), never the files' own objects.
Routes 1 and 3 were added for that; not run live yet.

**Not established:** which offsets of the Higgs, Cliff and other non-MULE resources beyond the base class mean
something (the census prints only the base fields for them); whether a unit resource is ever listed by a collection
that is not its own file (the census reports the first one found); how long one pass over the streaming map takes on
the game thread in a full open world (the live run should note the time between the command and the summary line).

## Human bosses streamed by Location (humanload)

Engineering reference for `mod/humanload.h`: Higgs and Cliff's WW1 soldiers made where the player is, without a boss
replay, the way [Arena scenes](#arena-scenes-the-scene-tree-and-loading-one-where-the-player-is) streams the titan's and
the whale's arena file. **In development, 2026-11-24.** Static (build 13300582) and fake memory only; nothing here has
run in a game. The files that hold each unit are **not known yet**: they need one live read per replay (below).

### What is established, and from where

| Fact | Evidence |
|---|---|
| A collection streamed by a reference of the mod's own (Location, ObjectUUID, `vt[+0x10]`, `vt[+0x38]` level 8) loads in the open world and gives back cleanly | Live (titan arena file, area 200, 2026-11-24; [Read live](#read-live-2026-11-24-arenascene)) |
| Such a collection is not handed to the loaded-objects dispatcher: nothing lists its units or registers its weapons; the mod does (`0x22facd0` on a collection holding the unit resource, `0x29281f0` on one holding the parameters) | Binary: the dispatcher is reached from a scene's activation (`0x241a040` -> `0x1ddab10`) and from `0x366b38b`; a bare reference's load stores the object only (`0x1de5740`). Live for the titan: the mod had to list the territory |
| The objects a streamed file references are loaded with it | Live for the titan: the territory template named its unit resource, whose body data then streamed |
| The soldiers' battle unit resource is an original file object, not a scene's copy: its UUID `2cacc355-87dc-4fc8-...` is version 4 | Live UUID (2026-11-24, `warriorkeep` in replay 36); a scene's copy gets a version-3 UUID (`0x1919d60`, [Arena scenes](#arena-scenes-the-scene-tree-and-loading-one-where-the-player-is)) |
| Higgs's stamina for a new actor: `P = *(image+0x7bf29b8)`, `Q = *(P+0xe0)` or `P+0xe8` when null (`0x2b7e290`), the float `*(*(Q+0x28)+4*0x6a)` (`0x2b7e470` with `edx 0x6a`), truncated (`vcvttss2si`, `0x2fc28b5`) | Binary: his initializer computes it so on the path of a locator without a config (`0x2fc289c..0x2fc28b9`); the null-locator path `higgsat` uses skips it (`0x2fc2662` jumps to `0x2fc28bf`). The mod reads it, never calls the getters; the three sites are pinned |

Inferred, for the live read: the Higgs unit resource and the soldiers' resource come with a file of their replay's area
(mission 20615's, mission 25320's) that a scene of the replay lists or references; the weapon parameters `0x3c`, `0x4e`
and `0x40` with a file of the same replay (the replay's table had 89-90 weapon parameters, the world's 69).

### Read live (2026-11-24, `humanscene` and `unitcensus` in replays 34 and 36)

| Unit | Resource UUID | The file it came with | Body data / entity resource |
|---|---|---|---|
| Higgs (`DSHiggsGameActorUnit`, pool 1) | `cd960eeb…` (version 3: a scene's copy) | object 0 of the instance collection of the mission scene whose objects file is `ds/mission/main_sub_mission/mission_scenes/mission_scenes_00615/scenes/scn_00615_script` `a0e854bc282142e8836735c4bd5a0d86`; his locator is object 110 there | `ds/entities/npc/higgs/higgs_game_actor` `a39ab05e…` / `ds/entities/npc/higgs/higgs_character` `e5537f8d…` |
| Soldiers, MuleType 4 (pool 8) | `2cacc355…` | object 3 of a nested collection of `levels/worlds/_l500_warrior01/leveldata/area` `524bf4f5cf5f40ccb47b39e95fd91615` (the WW1 level's area file) | `ds/entities/npc/mule/warriors_ww1_game_actor` `35c69492…` / `ds/entities/npc/mule/pe_warriors_ww1` `248ea9df…` |
| Particle soldiers, MuleType 3 (pool 128) | `5a53caa2…` | object 2 of the same collection | the same files, `0cc4042c…` / `3ca26e8d…` |
| Cliff (`DSCliffGameActorUnit`, pool 1) | `3a358ce2…` | object 0 of the same collection; his locator `6b166284…` (version 4) | `ds/entities/npc/cliff/cliff_game_actor` `cbdd2ec2…` / `ds/entities/npc/cliff/pe_cliff` `c511fc11…` |
| MULE camp (pool 16), shell launchers (pool 128, object 4), fixed guns (pool 8, another collection of the file; body `ds/entities/weapons/ww1_machinegun_game_actor`), airplanes (pool 36) | | the same area file (airplanes and one shell launcher unit: no file found) | |

Not found in any loaded collection or scene by that probe (it walked one nested collection): Higgs's locator config
`c14106a4…`, his weapon parameters `0x3c` `b9a4e285…` and `0x4e` `9ef54340…`, the soldiers' unit configs. Their UUIDs
are version 4: file objects, not copies. Inferred: the configs come with the files their locators and resources name
(no streaming entry of their own: they load with the file that references them); the weapon parameters reach the
weapon table through the loaded-objects handler of a file the replay loads (the units of the WW1 area file were made
from that file's own objects, so a level's area file is handed to the handlers). `humanscene` now walks nested
collections down to four levels and the weapon system's own database (`*(*(image+0x7c309a8)+0x270)`), and
`humanloaded` takes the files' objects the same way and logs their count by class.

`knownFiles`: Higgs the mission scene's objects file; soldiers and Cliff the WW1 area file. Streaming a whole area
file in the open world loads every object it holds and every file those objects reference by plain reference (the
size was not read: the first `humanloaded` logs the object count and the classes); nothing of it is instantiated or
registered (no scene, no listing), so its terrain, navigation and lights are data in memory, not in the world. Taking
only the unit objects and releasing the file is not possible: a file's unload clears the references of all its
objects whoever holds them ([What the replay's unload leaves](#what-the-replays-unload-leaves-one-live-run-and-binary)).
No smaller file holding the soldiers' resource was seen (it is an original object of the area file).

### Cliff (`humanload cliff`, `cliffat`, `cliffrelease`; static and fake only)

His unit is made from the same area file; his insertion is the unit's `vt[+0x28]` `0x2dcff20` (pinned, as for Higgs)
with a setup whose locator (`+0x48`) is the area file's `DSCliffGameActorLocator` (type `0x4cac190`) with its
`DSCliffConfig` (`+0xb0`, type `0x4cae510`): his initializer `0x2fc10f0` reads both untested. The actor's `vt[+0xb8]`
must be `0x2fc10f0`. `cliffat X Y Z` checks the locator and config classes, the loaded body, a free pool actor whose id
does not resolve, then inserts and verifies the id, lookup, live byte and locator, releasing at once otherwise;
`cliffrelease` releases each Cliff made here whose id still names its actor. Risks: the locator's battle points are
the WW1 map's coordinates (his update may teleport him there, `0x2fefa72`); his camp search and summons; weapon ids
inferred as `0x4c`/`0x5b` (CliffRifle, CliffHandGun: his component's own list was not read).

### WW1 fixed guns, shell launchers and airplanes (`humanat`; binary, fake tests only)

| | Fixed gun | Shell launcher | Airplane |
|---|---|---|---|
| Unit vtable / `vt[+0x28]` | `0x3ea61b0` / `0x2dcff20` | `0x3e03420` / `0x2dcff20` | `0x3e086e0` / `0x2dcff20` |
| Unit resource type | `0x4da8f70` | `0x4c727f0` | `0x4c763b0` |
| Actor vtable / initializer `vt[+0xb8]` | `0x3ea6058` / `0x32b5e10` | `0x3e032e0` / `0x2713fc0` (jumps to the common `0x2dc9210`) | `0x3e036f0` / `0x2713fc0` |
| Locator type (members) | `0x4da9030` (`FixedGunGameActorUnit` `+0xb8`, variant unit `+0xc0`, facts `+0xc8`/`+0xd0`) | `0x4c728b0` (`ShellResource` `+0xb0`, arc height, intervals, shells per volley, spawn radius, gravity `+0xb8..+0xcc`) | `0x4c72c00` (`EntityResource` `+0xb0`, `Enable` `+0xb8`, particle times `+0xbc..+0xc4`) |
| Reads the locator untested | yes: the initializer takes the locator's transform (`locator+0x20` through `vt[+0x10]` `0x22f8aa0`) and, through its `vt[+0x108]`, the unit's body data | yes: the update `0x2dfec00` reads `actor+0x18`'s `+0xc0` | no: `0x2dfeab0` tests it (other readers not read) |

All three insert through the generic `0x2dcff20` (the first pool actor whose live byte is 0). `humanat KIND N X Y Z [yaw]`
inserts N actors with a locator of the class from the loaded file (a gun's naming its unit resource; an airplane's
when there is one), then writes the place and rotation the actor's transform setter `0x22f8aa0` writes (`actor+0x28`
three doubles, `+0x40` nine floats), read back, so a gun stands at the point instead of its locator's authored place;
`humanrelease [KIND]` releases each actor made here whose id still names it (`0x22fbd10`). Not read: their weapons and
targets, what a shell launcher fires at, whether the locator's facts (`ActivationFact`) keep a gun inactive.

### Cliff's other wars (`soldier_ww2`, `cliff_ww2`, `soldier_vn`, `cliff_vn`)

The executable names the three warrior worlds side by side (`0x3ea6ee0..0x3ea6f00`): `_l500_warrior01`, `_l510_warrior02`,
`_l520_warrior03` (`EDSArea` Warrior01..03 = 500, 510, 520). By analogy with WW1 their units are in
`levels/worlds/_l510_warrior02/leveldata/area` and `levels/worlds/_l520_warrior03/leveldata/area` (inferred); the files'
ObjectUUIDs are not known, so these kinds refuse with the census to run (`unitcensus` inside replays 37 and 38) until
their line in `humanload.cpp` `kinds()` is filled (one line each), or until the Location and UUID are given on the
`humanload` line. Their soldiers are taken as MuleType 4 like WW1's (inferred: `DSWarriorComponentResource` has
`WarriorType` 0 WW1, 1 WW2, 2 VW, 3 AFG on the body, not on the unit); tanks or planes there were not looked for.

### Several Higgs at once (binary)

- The shared initial phase byte `image+0x7bff310` has one writer, the script export `0x2ff1620`, and one reader, the actor
  update `0x2ff0010`, which reads it only when that actor's own phase byte `+0x154` is 3 (`0x2ff0016..0x2ff0033`).
  `higgsat` writes `+0x154` (0 or 1) per actor, so the byte is never read for its actors.
- The pending phase `+0x188` is per actor; the game-state byte `*(image+0x7bf6e88)+8` bit 6 only gates when it applies
  (`0x2ff0075..0x2ff009c`); `higgsat` sets `+0x188` to 3 (none pending).
- The unit's insertion (`0x2dcff20`) takes the first pool actor whose live byte is 0; ids are `(20 << 13) | (first + slot)`,
  so a pool of N gives N distinct Higgs. The pool is `R+0x20` (MaxInstanceCount), read once when the unit is made.
- So the limit is the pool, not a shared phase. **Not established:** other shared state of a Higgs fight (AI sequence
  occupancy `HiggsSequenceOccupied0`, camera, music, the story-boss reader, which assumes one) and whether his unit
  sizes body slots from `R+0x24` as the catcher unit does (the mod raises it with the pool as a precaution).

`higgsat` now makes one Higgs per free pool actor (`HiggsState::owned` is a list) and `higgsrelease` releases every one
it made, each verified. `warriorat` takes 1..64 soldiers per line and owns at most 64 (`MaxWarriors`); the unit's
capacity (free pool actors, `ReinforceMaxCount` less those made) still decides each request.

### The commands (`puppet.cargo`; the API in `humanload.h` has no lab gate)

| Command | Does | Refuses |
|---|---|---|
| `humanscene higgs\|soldier\|0xADDR` | Read only. For each object a keep would hold (unit resource, config, unit config, low-LOD data, body data, entity resource, the locators and configs of the actors, the weapon parameters of the unit's ids and their entity resources) or the one given: class, reflected type, UUID, references; every loaded streaming entry whose object it is or whose collection lists it (and one nested collection down), with Location and UUID; every registered scene whose instance (`+0x80`) or non-streaming (`+0x140`) collection lists it, with the scene's objects reference and the file holding the Scene object; for the unit resource and the weapon parameters that nothing lists, up to 8 objects of the loaded collections that hold a pointer to them in their first 0x100 bytes, with their holders. Ends with `humanload candidate LOCATION UUID` lines | Not on the game thread |
| `humanload higgs\|soldier [pool N] [LOCATION UUID32]...` | 1..4 files (or the built-in list, empty until the live read) linked and requested by references of the mod's own, each read back (entry, UUID, manager) and all undone when one is wrong | A load or Game Over; a load outstanding; an owned actor or a replay keep of the kind; a unit of the kind loaded already; the streaming prologues differ; no file known |
| `humanloaded [higgs\|soldier]` | Waits until every file has its object. Then: the kind's unit resource among the files' objects and the objects they reference (exactly one; for soldiers MuleType 4, the known UUID when several), Higgs's config (the one a `DSHiggsGameActorLocator` names at `+0xb0`, else the only one); each weapon and projectile parameter the table lacks and the files hold, registered with `0x29281f0` only when complete (magazines, projectiles, attacks, parts), read back; with pool N: `R+0x20`, `R+0x24` and a soldier's `R+0x78` written when lower and read back; the unit made with `0x22facd0` and checked. Complete when the body data is loaded; the mod then hands the objects to `higgsat` / `warriorat` as a streamed keep (no reference held) | A world change, a changed manager or entry, zero or several resources, a pool value that does not read back (written back), no unit after the listing (weapons unregistered, pool written back) |
| `humanunload [higgs\|soldier]` | The unit taken away (`0x22fb000`, verified), the parameters registered here unregistered (`0x292b820`, verified), the pool values written back where they still read the mod's, each request released (level 0) and unlinked | An owned actor, any live actor of the unit. After a world change the old unit is not touched and nothing is written unless the entries still name the files |

`higgsrestore`, `higgsdrop`, `warriorrestore` and `warriordrop` refuse a streamed keep. A world change (another actor
manager) forgets the streamed keep at once; `humanunload` then gives the requests back. Game-free coverage:
`make -C mod humanload-test` (16 mutants) and the multi-Higgs and streamed cases in `higgs-test`.

### The live read to run (read only)

1. Inside replay 34 (Higgs, mission 20615), controllable, before any keep: `humanscene higgs`.
2. Inside replay 36 (Cliff WW1, mission 25320), controllable: `humanscene soldier`.

Keep the whole output. The lines that decide: `HUMANSCENE ...: humanload candidate LOCATION UUID` (the files), the
holders of `Higgs unit resource` / `MuleType 4 unit resource` (directly listed, or `objects referencing ...` with the
referrer's file), of the weapon parameters `0x3c`, `0x4e`, `0x40`, and the `body data stream (R+0x38)` Location.

### The live probe after that (settled open world, a plain world save)

`humanload higgs LOCATION UUID ...` (the candidates that hold the resource and the weapons), `humanloaded` until
`loaded:` and `handed to higgsat`; `higgsat X Y Z 0` on open ground near the porter; `higgskept`, `bossstate` or
`humaninv` until the body is realized; watch 45 s (alive, no fault); `higgsrelease`; `humanunload higgs`. The same
for soldiers: `humanload soldier pool 8 ...`, `humanloaded`, `warriorat 4 X Y Z`, `warriorbody` after 3 s, 45 s,
`warriorrelease`, `humanunload soldier`. Two Higgs: `humanload higgs pool 2 ...` and `higgsat` twice.

### Crash risks

- A file of another area may bring objects that expect their area or their scene (no parent node, a graph program).
- The unit resource and the weapon parameters are used as file objects, never copied: if the replay's scene changed
  them when it instantiated them, the template differs from what the replay used (the soldier's resource is an
  original, so for it this is not expected).
- A weapon parameter registered from the file stays registered while the file is loaded; `humanunload` must run
  before anything else unloads it (a save load: the parameters may then be left in the table when the system is the
  same object and the entries are gone; `humanunload` reports it).
- Several Higgs: shared AI or sequence state not read (above).

## Titans and whales at will (bossapi)

Engineering reference for `mod/bossapi.h`: titans and whales placed anywhere, any number, for the Strandbox, the jobs
and the lab. **In development, 2026-11-24.** Static (build 13300582) and fake tests only; nothing of this section has
run in a game.

### How many catcher bosses at once

| Limit | Where | Evidence |
|---|---|---|
| Fight records | A growing array (capacity `n + n/8 + 2`); no count is checked | Binary ([More than four catcher fights](#two-bosses-of-one-type-the-catcher-units-entity-slots-2026-11-24-static--one-live-run)) |
| Effect slots | Four per manager; later fights get `-1`, which every reader of `record+0x104` checks | Binary |
| Actors of one boss type | The unit's pool `R+0x20`, read once when the unit is made; the unit is not made when `first + R+0x20` would pass `0x2000` | Binary |
| Bodies | The unit's entity slots, sized from `R+0x24` with no bound of their own | Binary; live 2026-11-24 (one slot: a second titan without a body) |
| Second unit of one resource | Never: `0x22facd0` skips a resource a unit names | Binary |
| Territory sharing | The mod's far fights of one kind share the arena's one territory: the first moves it, the others must start within its radius of that point (titan 280 m, whale 300 m) | The mod's rule (spawners.h); the game's pick takes any listed territory containing the place |
| The group-play boss reader | `storyboss::readLocal` returns early outside a replay and `BossBattle`: open-world fights are not shared or read there | Source |
| The boss gauge (UI) | Not traced: whether it shows one fight or reads the records by index | Unknown |

So nothing in the binary limits the count near 16. The mod's bound is now 64 (`multiboss::MaxFights`,
`arenaload::PoolCeiling`; the census reads up to 256 records): `multiboss cap N` takes 1..64 and `arenaload ... pool N`
up to 64. Beyond four fights the `+0x30`/`+0x34` effect values are not written for the later ones; what those slots drive
is not traced. `C+0xc0` stays the first fight's parameter for the whole run (rubble, tar type and fight area are the
first fight's).

### Several whales (binary)

- The whale's `DSStrandObjectControllerComponent` (type `0x4c0bc40`; message table `0x4c0bdc0`) runs its setup
  `0x2a9e750` from its `MsgEntityUpdate` (`0x2ae7750` -> `0x2ac6880`) while its byte `+0x69` is set, then clears the byte
  (`0x2ac68af..0x2ac68db`). The setup stores `0x2a07b10(C)` at `+0xd8` (`0x2a9e8c1..0x2a9e8c6`), a plain pointer (no
  reference counted): the parameter of the **last active record with an entity**, and `C+0x118` at `+0x50`.
- Whales from one arena load share one territory and so one parameter `P(T)`: for them the newest fight's parameter is
  their own. It differs only beside a fight of another territory (a titan asked after the whale's entity was made but
  before its first update, say).
- The mod (`bossapi`): whales are asked one at a time, each only after the previous whale's fight has an entity and its
  controller was checked; then `+0xd8` is set to the whale's own `P(T)` when the setup has run (`+0x69` 0), it names a
  parameter of the same class and differs (`whaleFix`, read back). Not established: other readers of the newest fight
  among the whale's components (`0x2abb936`, `0x2abc934`, `0x2abc983`, `0x2adcabf` call `0x2a07b10` too; their classes
  were not identified).

### Where a whale goes (binary)

- `DSCatcherWhaleComponent` (type `0x4c00de0`, message table `0x4c01020`) sets the AI fact `wait_position` in its
  `MsgUpdateAIFact` (`0x2a92550` -> `0x2a67e20`, at `0x2a67fe8..0x2a68104`): the porter's place (`0x283ec70()+0x270`)
  plus 200 m (`0x3db2a00`: four floats of 200) along the direction from the porter to the point at component
  `+0x50..+0x60`.
- That point is the whale entity's place when it was made: `MsgEntityInit` (`0x2a40ee0`) copies `entity+0xc8..+0xd8`
  there (`0x2a41f45..0x2a41f60`); no other write was found in the whale's init, update and post-mover handlers.
- So a whale keeps 200 m from the porter on the side of where it was made, whatever the porter does: the 280 m it moved
  in 60 s in a live run. No route object of its own exists (unlike the titan's path), and moving the point only turns
  the bearing: the target is always 200 m from the porter. **A whale cannot be held** without changing the fact after
  each update; `bossplace whale ... hold` is refused with this reason.

### A whale in a Game Over (binary)

`DSCatcherWhaleComponent`'s `MsgPrepareForRemoval` (`0x2a92520` -> `0x2a52050`) tests each of its weak references (six
of `0x58` bytes from `+0xb08`, one at `+0xd18`) for null before it clears them, and its four helpers (`0x2a07080`,
`0x2a07110`, `0x2a07180`, `0x2a072c0`) release counted objects or ids, each tested. Its child entities (the reflected
`SupportBtSeed`, `TidalWave`, `SmokeMissle`, `TarBomb`, `PeelDebri`, `TarMesh` resources) are not read untested there,
so the titan's teardown crash ([A titan must leave](#a-titan-must-leave-before-its-world-is-torn-down-2026-11-24-static--live-crash))
has no counterpart: no removal before the load is added for whales. The one untested read, `0x2a072c0`'s
`vt[+0x150]` on each element of `+0x1328`, is on objects the component owns, not on entities. Not run live with a whale
alive at a Game Over.

### The API and the lab lines

`Director::place(kind, point, behaviour, count, spread)` returns one key per boss at once (keys from `0xf00000`);
`step()` on the game thread does one thing per tick: the arena load with a pool of every boss of the kind alive or
queued (a larger group waits until none of the kind is alive, then the load is given back and asked again: one unit per
resource), each boss a keyed far fight (titans: hold -> `path=hold`, toward -> `path=toward`, roam -> `path=move`), the
whale order and fix above, `release(key)` (the fight ended by its id, the territory given back) and, when no boss of a
kind is left, the kept data and the load given back. Another world forgets every boss and gives the old loads back.

| Lab line (`puppet.cargo`) | Does |
|---|---|
| `bossplace titan\|whale N X Y Z [hold\|roam\|toward] [spread M]` | Queues N (1..64) on a ring of M m (titans 30, whales 80 by default) |
| `bosses` | Each kind's load and pool, each boss's key, state, point and entity |
| `bossrelease KEY\|all` | Gives one or every boss back |

Game-free coverage: `make -C mod bossapi-test` (9 mutants).

### Live probe to run

In a settled open world: `bossplace titan 6 X Y Z hold`, `bosses` every few seconds until six fight (`multiboss`: six
titan records, pool 6, six entity slots), each titan near its own point after 60 s; `bossrelease all`, `bosses` until
the load is given back. Then `bossplace whale 3 X Y Z`, `bosses`: the whales asked one after the other, each line
`whale controller: ok` (or `fixed`), all three alive 60 s; `bossrelease all`. Then one whale and let it kill the porter:
the Game Over and the load must not fault.

## MULEs and Demens without a camp

**Evidence:** Static, read-only inspection on 2026-11-24 of the pinned executable identified in this record's
introduction, plus previously extracted resource files and their prefetch dependency graph. No game was run for
this change. `mod/muleat.*` implements the typed API and command-file adapter. Runtime spawning, navigation,
combat, damage and teardown remain **unknown** until the live probe below passes.

### Classes, kinds and resource keys

MULEs and Homo Demens share `DSMuleGameActorUnitResource` (`0x4c0dc60`, size `0x90`),
`DSMuleGameActorUnit` (`0x4c0d9b0`) and `DSMuleGameActor` (`0x4c0d8f0`). The corresponding vtables are
`0x3db4f58`, `0x3db71b8` and `0x3db7078`. Runtime reads follow reflected base descriptors rather than accepting
only one exact actor or unit vtable.

`EDSMuleType` (`0x4c0e698`) has five values. Its five 0x28-byte entries at `0x3db7cf0` contain the value followed
by its name pointer: **0 Normal, 1 Friendly, 2 Demens, 3 Warriors_Particle, 4 Warriors_Battle**. Thus the observed
128-slot type-3 pool is a particle warrior resource (behavior unknown); it is neither ordinary MULEs nor terrorists. Type 4 is the
battlefield soldier kind, shared by the era-specific warrior resources.

These keys come from the resource files' object headers, not from a guessed scene instance UUID. UUIDs below
are the 16 bytes in file order, as the streaming reference stores them.

| Kind | Location | Unit resource ObjectUUID | Default pool |
|---|---|---|---|
| mule | `ds/entities/npc/mule/mule_game_actor` | `2b8759a826c443999f27a2b9260f432c` | 32 |
| demens | `ds/entities/npc/mule/demens_game_actor` | `a2c58a1d75144a7f892fa3eb36df74dc` | 90 |

The MULE file also contains resource `cec4d3a2cbbd4a639b8132a368ccdfd2` with pool 64. The selected ordinary
resource has MaxEntityCount 4; the second has 16. The Demens resource has MaxEntityCount 24. The command creates
its own resources with both counts set to the requested N; it never enlarges an existing camp's live pool.

The prefetch graph directly names the ordinary MULE resource from eastern camp files `ml101/ml101`,
`ml102/ml102`, central camps `ml201/ml201`, `ml202/ml202`, `ml203`, `ml204/ml204`, `ml205/ml205`, and both
worlds' `leveldata/gl_pg`. Camp prefixes are
`levels/worlds/_l100_area01/leveldata/gl_ld/gl_ld_common/enemy/` in the east and
`levels/worlds/_l200_area02/leveldata/gl_ld/gl_ld_common/enemy/` in the centre. Demens parents include central
`tr201/tr201`, `tr202/tr202`, `tr204/tr204` and `tr_m00960/tr_m00960`, plus both `gl_pg` files. These are
**authored dependencies**, not evidence that every resource is resident in every ordinary-world location.
A subsequently supplied read-only process census confirms all four pools (ordinary 32 and 64, Demens 90,
Friendly 48) and loaded MULE/Demens bodies at three ordinary-world positions, including open ground, a MULE camp
and a BT area. It independently matches the unit and body keys above. See the
[residency record](../docs/verification/offsets.md#mule-and-demens-resource-residency). No direct spawn was tested
in that census; current residency remains world-state dependent and is reported by `mulecensus`.

Both files depend on `mule_configs`, `mule_game_actor_low_resources` and their body entity file (`pe_mule` or
`pe_demens`) under `ds/entities/npc/mule/`. They contain `GameActorSpecificData` objects as well: the ordinary
resource's body key is `53569bbeaf674a1e9238cec6e42424ee`, and the Demens body's key is
`f75e4875087d4896a7a9a9c7d8f08f94`.

### Direct loading, pools and insertion

The streaming manager's `0x1de3f30(manager, ref, Location*, UUID*)` and `0x1ddf0f0(manager, ref, level)` support
unit resources as targets as well as arena collections. `muleat` links a mod-owned reference to the unit key and
requests level 8. After it loads, a second mod-owned reference uses the Location and UUID of its `+0x38` body
link. This requests body data without registering a camp, loading camp scenes or borrowing the game's body
handle. The two references are retained through actor lifetime and released/unlinked by drop.

The reflected allocator `0x19f4830(type)` calls the type's constructor and returns its allocation. The resource
constructor `0x2a96be0` creates its own StreamingRef, sets normal kind 0 and null config references. A private
resource is constructed, assigned a unique UUID, given counted references to the template's `+0x60`, `+0x68`,
`+0x70` and optional `+0x80`, and linked to the loaded body with `0x1ddb370`. Scalars `+0x28`, `+0x50`, `+0x58`,
`+0x7c` and `+0x88` retain the template's values. `+0x30` is cleared so a private pool cannot become the default reinforcement unit.
`+0x20` and `+0x24` receive N before registration through
`0x22facd0`. The constructor's stream handle is never copied from another resource.

**Binary-proven ceiling:** `0x22fade2..0x22fadf4` (the check at `0x22fade8`) refuses registration when
`first pool index + MaxInstanceCount > 0x2000`. `0x22fadb3..0x22fadc5` finds the highest end index among units
of the same class. Insertion masks an actor index with `0x1fff` at `0x2dcff82`. This gives 8192 indices shared
by the MULE-family units, including camps and Cliff's soldiers. This is a game limit, not an 8-actor command cap.
Each request creates another pool sized to N, so later requests do not require rewriting an active unit's arrays.
Empty owned pools remain allocated until `muleat_drop`; drop them to reclaim their index ranges.

The unit insertion virtual `+0x28` is `0x2dcff20`: find a free actor, mark it live, call its initializer virtual
`+0xb8`, return its ID, then call the unit's virtual `+0x100`. The MULE initializer is `0x2aae2d0`. The supplied
0x70-byte setup matches the reinforcement request's allocation at `0x2b2e22b..0x2b2e321`: position `+0x8`,
rotation `+0x20`, locator `+0x48`, config `+0x58`, variation `+0x60`, lifetime float `+0x68`. Direct insertion
avoids the reinforcement request's loaded-patrol-path UUID lookup and its create-at-node-0 step. It creates no
reinforcement ID/lifetime arrays, camp map or route map entries. The setup's `+0x0` holds a hash the game makes with `0x190d040`; muleat
writes a distinct value per actor there instead (**inferred** harmless: what reads it is not established).

### Locator, AI and equipment

A null locator is unsafe for Demens: `0x2aae65d..0x2aae66a` branches on resource MuleType 2 and reads
`locator+0xea` without another null check. `DSMuleGameActorLocator` has descriptor `0x4c0da70`, constructor
`0x2a952b0` (calls `0x2a98510`) and size `0x110`. The mod allocates a native locator per actor, assigns its UUID
and position, leaves its camp/path/fact references at their constructor defaults and retains it until native
actor release is confirmed. After insertion it mirrors `0x22fa206..0x22fa213`: the returned ID at locator
`+0x7c`, then the flag at `+0x78` (the locator's `+0xf0` thunk `0x2a96b60` jumps to `0x22fc940`, which only
writes that byte). These two fields are cleared after confirmed release. The base actor initializer already
registers the locator UUID to actor ID through `0x22fb3e0` (`0x22f7bc7..0x22f7bde`). It does not use the derived `DSFriendlyMuleGameActorLocator` descriptor `0x4c0dde0`.

The initializer stores config/unit config/body-stream pointers and allocates its own pending spawn record at
`0x2aae6ac..0x2aae6bd`. The locator-free branch skips authored-locator setup at `0x2aae78f`, but this command
uses a real default locator for both kinds. That branch and `0x2aaebcb` establish that actor creation invokes
the normal AI registration machinery; they do **not** establish working camp-free navigation or aggro. No alert
state or camp-global fact is forced. Whether a default locator needs an authored patrol assignment or an explicit
alert command to fight is **unknown**. Verify target selection, movement and direct damage in the live probe.

A narrower binary result is established: `0x2aae8a9..0x2aae939` fills the actor's patrol array at `+0xf60`
through `0x2aac070` only when the effective kind is **1 Friendly**. Normal MULEs (0) and Demens (2) skip that
block. Their initializer does not require a loaded patrol path. The locator's reflected members contain
variation settings, facts and baggage/group inputs, rather than a mandatory patrol path. Later AI graph and
world-navigation requirements remain unverified.

Demens initialization at `0x2aae543..0x2aae58c` gives type 2 an actor weapon list containing `0x4f`
(`DemensAssaultRifle`); ordinary MULEs copy `config+0x20`. `weapon=0xNN` overrides every allocated weapon slot
after insertion, before the update can realize a body. Binary enum examples: `0x3d MultiRod`,
`0x3f EnemyRubberAssaultRifle`, `0x4f DemensAssaultRifle`, `0x50 DemensShotGun`. Every selected weapon must have
complete registered parameters and a loaded entity resource, using the existing warrior checks. No invented
weapon variant numbers or fallback to Cliff's soldier kind are used.

### Commands and job API

`muleat KIND N X Y Z [weapon=0xNN] STAMP` accepts `mule` or `demens`. The request streams asynchronously;
`mulecensus STAMP` prints pool/live/body data and owned count. `muleat_release STAMP` releases owned actors;
`muleat_drop STAMP` then removes empty owned pools and releases both source streams. The command file requires
`puppet_probe`; spawning requires settled gameplay on the game thread. Release/drop also work during a settled
game event. Every called native is checked against pinned bytes, including the existing unit/weapon adapters.

For Strandbox/jobs, own one `mod::muleat::State` per group and pass `Request{kind,count,position,weapon}` to
`spawn`, then call `tick` on the game thread. `State.pending`, `completed` and `failure` distinguish a queued,
completed or refused request. Call `release` and then `drop` at job cleanup. These typed functions require world
conditions but do not require a lab gate. The command wrapper supplies the lab gate. Wiring this API into the
editor's kind catalogue and job action dispatcher remains an integration step.

At a load, Game Over, porter change or actor-manager change, pending work is cancelled and active ledgers are
retired before any native operation. Retired IDs never enter native lookup or release in the new world. Drop
can reclaim their held locators and private resources only after UUID/reference checks and confirmation that
no current unit has a live actor. If identity cannot be established, drop refuses and retains the receipt.
Streaming storage itself has process lifetime; its engine requests are released by drop.

### Required live probe

Use a settled open-world position with loaded ground, far from every camp. Record any loaded patrol paths with
`humaninv`; this spawner never queries or borrows them.
Append the current run stamp to every command, and wait for each requested completion before continuing:

1. `mulecensus`; record existing pools and live counts.
2. `muleat mule 1 X Y Z`; wait for `MULEAT complete requested 1 owned 1 pool 1`; then `mulecensus` must show
   a new type-0 pool, one live actor and a nonzero body stream. Read its process state: native ID lookup, locator,
   world position, pending record, LOD 2, resolved body, weapon entity and AI target. Confirm animation and direct
   damage. Lack of movement or attacks is a failed AI probe, even when insertion succeeds.
3. `muleat demens 1 X Y Z`; expect another private pool of type 2 and the same state checks with weapon `0x4f`.
4. `muleat_release`; `mulecensus` must show owned 0 and both private pools live 0. Original camp counts stay intact.
5. `muleat_drop`; `mulecensus` must show both private pools absent and owned 0. Verify owned stream requests gone.
6. Repeat with `muleat mule 17 X Y Z weapon=0x3d`, release/drop, then with one actor alive across a world reload:
   the log must retire its old identity, and subsequent release must never call native release with that old ID.
   Drop either verifies and reclaims the retired resources or names the failed identity check.

No successful in-game spawn, AI or teardown claim follows from the game-free fake tests alone.

## Ordinary BTs in the open world

**Evidence:** The managers, area and actor layouts and the rain influence come from the record (the sections named
below, static with live reads). On 2026-11-24 the pinned executable was read for the insertion and setup entries
listed under "Read in ds.exe". Game-free fake-memory tests for `mod/btareas.*` (**In development**). No btareas command
has run in a game.

### From the record

- **Gazer manager** `G = *(image+0x7bebec0)` ([BTs: the gazer and catcher managers](#bts-the-gazer-and-catcher-managers)):
  live gazer ids `+0x78` (count) / `+0x80`, sampled position `+0x118`, timefall byte `+0x238` (on below -0.5, off above
  -0.3), registered BT areas `+0x320` / `+0x328`, active ones `+0x330` / `+0x338` (rebuilt every frame).
- **A registered BT area**: position `+0x20` (3 doubles), radius `+0x22c` (float), byte `+0x29b` (1 for the area the
  porter was in), UUID `+0x98`. These offsets coincide with `Scene` (descriptor `0x4b297f0`: `ActivationRadius`
  `+0x22c`, `OriginalUUID` `+0x98`, objects file `+0x158`); that the areas are scenes is **inferred**. `btinv` tests each
  area against `Scene` by the type-id range and reads `+0x158` only for one that passes. `SceneResource` (vtable
  `0x3d15558`) is another class and does not count as a scene.
- **Hunter manager** `*(image+0x7becbd0)`, **inferred** by its use: `+0x140` non-zero while a hunter crowd is up.
  `*(image+0x7becbc0)` is the catcher jellyfish manager.
- **BT units** in `M = *(image+0x7bbb8c0)`: gazer unit vtable `0x3da58a8`, jellyfish unit `0x3da81d8` (both also read
  live by `unitcensus`, 2026-11-24: gazer pool 256 with `R+0x24` 15, jellyfish pool 400). A gazer actor's live life
  is `+0x180`, flags `+0x1b4` (bit 3 dead, bit 20 a gazer made for the moment), detection byte `+0x1a8`
  ([BTs: what destroys a gazer](#bts-what-destroys-a-gazer-and-the-catcher-command)).
- **Rain** ([Shared rain](#shared-rain)): `0x2e14f60(W, double* position, radius, lifetime, owner, false)` with a
  non-null owner is not saved, and the same owner updates its own record. Live 2026-11-12: rain over the registered
  area at 668,252 set `G+0x238` to 1, put the area in the active list and gave ten gazers an entity. Inside a catcher
  cleared sphere (`C+0xa8`) the weather map reads clear, so rain there brings no BTs.

### Read in ds.exe (2026-11-24)

- Both units' insertion `vt[+0x28]` is the generic pool insertion `0x2dcff20`: the first free actor of the pool is made
  live, its `vt[+0xb8]` gets the setup, and the id is returned.
- Gazer setup `vt[+0xb8]` (actor vtable `0x3da5768`) is `0x2994b40`. It tests the locator for null at `0x2994b8b`: with
  none it takes the registered BT area (`G+0x320`) whose radius holds the setup's point, nearest first, else none. With
  no area and no config in the setup, the actor takes `R+0x60` as its config and sets flag bit 20 (`0x2994de5`), the
  gazer of the moment, whose rain influence the setup places itself (`0x2994eda`). The other locator uses test for null
  (`0x2994e60`, `0x29a2104`, `0x2994f54`). The game's own gazer locator builds a `0x70`-byte setup (`0x2994280`): name
  hash `+0x0`, position `+0x8`, rotation `+0x20`, locator `+0x48`, config `+0x58`, `+0x60`, `+0x68` (0 by default).
- Jellyfish setup `vt[+0xb8]` (actor vtable `0x3da79c0`) is `0x29aad00`; it tests the setup's locator at `0x29aad27`.
- `0x22f78f0(unit)` returns `*(unit+0x80)+0x24` (MaxEntityCount); the gazer unit calls it at each realization
  (`0x2997a99`, `0x2997c7a`), so a raised `R+0x24` takes effect at once.

Not established: whether a gazer without a locator moves, sees and catches like an authored one (the setup handles the
null; the update was not read); how the gazer manager registers a new BT area (no handler known); what moving a
registered area's `+0x20` / `+0x22c` does (it is a scene the scene manager also places); any hunter crowd spawn call;
whether Odradek reads `G+0x238`, the active areas or the weather system.

### Commands and API (`mod/btareas.*`)

The lab commands need `puppet_probe`; the typed API (`Holder::place`, `spawn`, `releaseAll`, `drop`, `tick`) takes a
`Gate` with `job` set instead, for Strandbox and job callers. Both need the game thread and a settled world, and the
commands that make something also need the world (no event, no vehicle). A world change forgets the area, every owned
id and the `R+0x24` raise without writing or releasing anything.

| Command | Behaviour | Refused when |
|---|---|---|
| `btinv` | Read only: `G`, `H`, `J`, `C`, `W`, the BT units (`vt[+0x28]`, `vt[+0x38]`, a free actor's `vt[+0xb8]`), registered and active areas, streaming-map holders | never (read only) |
| `btarea X Y Z RADIUS [N]` | Rain keyed by this Holder at the point, renewed every 15 s; inside a registered area that area activates; `N` gazers on a ring inside the radius as `btat gazer` | inside a cleared sphere, this Holder already has an area, a pin differs, `move` given (not verified) |
| `btarea_state` | Read only: this Holder's area and actors, `G+0x238`, active areas | never |
| `btarea_drop` | Releases the actors btarea made and expires this Holder's rain (lifetime 0.05 s) | an actor did not release (area kept) |
| `btat gazer\|jellyfish\|hands X Y Z` | One BT with no locator through `0x2dcff20`, checked against the exact pool with `0x22fa980`; a gazer raises `R+0x24` by one | no free slot, body stream not loaded, `vt[+0x28]` or the free actor's setup not the ones read above, `hands` (not verified) |
| `btrelease` | Releases every owned actor with `0x22fbd10`, checks lookup 0 and live byte 0, puts `R+0x24` back after the last gazer (only while it reads what was written) | a release not confirmed (ownership kept) |

There is no count limit beyond the unit pools (gazer 256, jellyfish 400 in the census).

### Live probe sequence

1. At the BT area by 668,252 (Episode 3 save, dry weather): `btinv`. Expect `vt[+0x28]=0x2dcff20` for both units,
   `freeSetup=0x2994b40` (gazer) and `0x29aad00` (jellyfish), the area at 668,252 with `sceneDerived` and a holder line.
2. Same place: `btarea 668 252 175 180`, wait 10 s, `btarea_state`. Expect `G+0x238=1`, the area active, gazers realized.
   `btarea_drop`, wait 60 s: `G+0x238` back to 0.
3. Open ground away from every BT area: `btat gazer X Y Z` next to the porter, then `btinv`: the owned gazer live, LOD 2,
   flags with bit 20, `R+0x24` 16. Watch whether it moves and reacts. `btrelease`: lookup 0, `R+0x24` 15 again.
4. `btat jellyfish X Y Z` and `btrelease` the same way.


## Catcher kinds for the arena load (arenakinds)

**Evidence:** `EDSCatcherType` read from the pinned executable (0 `Octpus`, 1 `Quad`, 2 `Whale`, 3 `Titan`, 4 `Ghost`;
[A story BT boss on demand](#a-story-bt-boss-on-demand)); the titan's and the whale's arena files live
(`arenascene` in replays 289 and 291, 2026-11-24); the quad and ghost body Locations from the live `unitcensus`
(2026-11-24). Game-free tests for `mod/arenakinds.*` (**In development**).

`arenaload KIND template [pool N]`, `arenaloaded KIND`, `arenaunload KIND` and `arenascene KIND` take any kind of the
table; each kind has its own load state. Titan and whale load as before. Octopus, quad and ghost are refused before
anything is written ("not verified: the arena file ... is not known"): an arena file's streaming Location and
ObjectCollection UUID are game data, not in `ds.exe`. The live census gives what is known of them: a quad territory at
717.3,252.4,155.7 (radius 230) with a unit of pool 4 and body `ds/entities/npc/catchers/pe_ctq_quad` at the BT area by
668,252; a ghost catcher unit of pool 1 with body `ds/entities/npc/catchers/catcher_ghost` at all three places, with no
type-4 territory listed. The arena load's territory test takes `DSCatcherTerritoryLocator` (descriptor `0x4c003d0`) by
the type-id range; no class of the pinned executable derives from it, so it matches the same objects as the exact
vtable `0x3daf128` did.

`catcherloc [KIND|TYPE|kinds]` is read only: each listed territory with its unit resource, body stream and scene
(`T+0x1e0`, the scene's objects file `+0x158`), the catcher units, and the streaming-map collections that hold any of
them. Live probe: at the BT area by 668,252, `catcherloc quad`; the territory's scene line gives the arena file's
Location and UUID for the quad row of `arenakinds.cpp` (then `arenaload quad template` can be tried). Octopus: the same
inside Boss Battle replay 287.

