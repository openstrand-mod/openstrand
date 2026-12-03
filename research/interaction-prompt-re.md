# Interaction prompts in Death Stranding Director's Cut

Engineering reference for contributors to OpenStrand. It answers how the game's own world interaction prompt is
produced, drawn and activated for build 13300582, and which routes a mod can use to show one over a body it made for
another player. Static only: the executable was read, nothing was called and no game was started. All addresses are
RVAs in `ds.exe`. Confidence is stated per claim; `unknown` means the static reading does not settle it.

## Verdict

| Question | Answer | Confidence |
|---|---|---|
| P1: which system draws the terminal/world prompt? | `UseLocationComponent` on the interactable gives its entity to the player's `UserComponent`; `UserComponent` queries the global use-location manager each update; the located/action icon HUD draws the result with a localized label, an icon and the bound-button glyph. | High for the use-location chain, medium for which of the two HUD logics owns which prompt style |
| P2: what does one prompt carry? | Action label id (`EDSUIActionLocalizedId`), prompt text and display name (`LocalizedTextResource` refs), icon texture, one input function (tap/hold, button glyph from the bound device function), and up to 8 (action icon HUD) or 16 (located HUD) prompts at once. | High for the fields, medium for the exact HUD slot record |
| P3: cheapest way to show one over a mod body? | (b) register an action-icon info entry in `DSPlayerSystem` (the `hudmarkers` pattern); then (a) create a `UseLocationComponent` from a reused component resource; then (c) reuse the compass info plate. | Medium-high for (b), medium-low for (a), low for (c) |
| P4: what fires on the key? | `MsgUse` (`0x4b071a0`) reaches `UseLocationComponent::OnMsgUse` (`0x2359b40`); the user receives `MsgUsedEntity` (`0x4b07320`). The prompt's displayed key comes from `UseLocationResourceGame.UseFunction`, not from the mod's own key. | High for the messages, medium for the input dispatch |
| P5: live plan | Prove the registration route first with one new `puppet.prompt` lab verb; then the component route; the compass plate last. | Plan only, not run |

## Method and limits

- Static reading of build 13300582: the RTTI descriptors, the code database and the decompiled C of the pinned
  executable.
- The component and component-resource list of an entity is resource data, not executable data. Which entities carry
  a `UseLocationComponent` (a terminal, a ladder, an NPC) is therefore not readable statically; it is the subject of
  the live checks in P5. What is proved here is what each component does when it exists.
- Labels and localized strings are resources too; only their handles and types appear below.
- The earlier cargo record (`research/cargo-identity-re.md`, H4/H4b) found no `UseLocationComponent` on a cargo
  entity and no prompt dispatch in a cargo component. That is consistent with this record: cargo is picked up
  through record scans and the script-registered action-icon list, not through a component on the case.

## System map

| Piece | Type (descriptor) | Vtable / ctor | What it is |
|---|---|---|---|
| Component on the interactable | `UseLocationComponent` `0x4afe350` | vtable `0x3d041c0`, ctor_impl `0x2346270` | One use location on an entity. `+0x30` resource, `+0x48` entity, `+0x50` `UseLocation*`, `+0xb0` used flag |
| Its resource | `UseLocationComponentResource` `0x4afe290` | vtable `0x3d022a8` | `+0x20 IgnoreOwnership`, `+0x21 DisableAfterUse`, `+0x28 UseLocationResource`, `+0x30 HelperName`, `+0x38 UseLocationConditions`, `+0x48 UseAction`, `+0x50 UseActionOnUser`, `+0x58..+0x68` claim actions |
| The prompt data | `UseLocationResource` `0x4b25010` | vtable `0x3d131d8` | Bounds `+0x20`, priority `+0x40`, `IsUsableByPlayer +0x48`, `IsUsableByAI +0x49`, conditions `+0x50`, `AutoUsePlayer +0x60`, `AutoUseAi +0x61`, sort type `+0x62`, `UseTime +0x64`, `IsUsableWhenInvisible +0x68`, `MaxUseAngle +0x6c`, `MaxHeightDifference +0x74`, `ShowInHud +0x7c`, `ActionIconTexture +0x80`, `DisplayText +0x88` |
| The game variant | `UseLocationResourceGame` `0x4e6d360` | vtable `0x3f19160` | Adds `IsSpherical +0xa0`, `NeedsToBeInFrontOfPlayer +0xa1`, `NeedsLineOfSight +0xa2`, type `+0xa4`, stance `+0xac`, `UseFunction +0xb0`, `ShowBusyIcon +0xc0` |
| The runtime location | `UseLocation` `0x4b1cee0`, `UseLocationGame` `0x4e6d420` | vtable `0x3d10900`, `0x3f19eb0` | `+0x60` resource, `+0x68` entity; made by the manager |
| The manager | global `0x7bc8af8` (0x8a0 bytes) | made in `GameModule::vfunc_13` `0x262d330` | Spatial hash of every live use location; create `0x23f5b00`, remove `0x23f5c00`, move `0x23d8250` |
| The selector | `UserComponent` `0x4afe580` | vtable `0x3d01898`, update `0x2359460` | On the player entity: queries the manager, splits candidates, publishes the prompt list |
| The prompt binding | `UseLocationPromptUIDataBinding` `0x4b1cfa0` | vtable `0x3d03b98`, ctor `0x23cc810` | `+0x8 PromptMessage`, `+0x10 DisplayName` (both `cptr<LocalizedTextResource>`) |
| The prompt message | `MsgGetUseLocationPrompt` `0x4b0a620` | vtable `0x3d05800` | Asks the target entity for a prompt binding |
| The use message | `MsgUse` `0x4b071a0` | vtable `0x3d065c8` | `+0x10 User`, `+0x18` target location (inferred), `+0x21 IsUsed` |
| The used notice | `MsgUsedEntity` `0x4b07320` | vtable `0x3d06680` | `+0x0 UsedEntity` |
| The action-icon HUD | `DSUIActionIconHUDLogic` `0x4cd1dd0` | vtable `0x3e438a8` | Up to 8 action icons, each text + icon + hold template |
| The located-icon HUD | `DSUILocatedActionIconHUDLogic` `0x4cf0420` | vtable `0x3e53ab0` | Up to 16 world-positioned action icons |
| The labels | `DSUIActionIconHUDLocalizedResource` `0x4cd1570` | reached from `DSUIHUDResource+0x88` | One `LocalizedTextResource` per `EDSUIActionLocalizedId` |
| The script list | `DSPlayerSystem` `0x4bb2ef0` `+0x206a0/+0x206a8` | register `0x26e6fb0`, unregister `0x26e75a0` | 0x70-byte action-icon info records, not a component |

## P1: the terminal and world prompt

### The interactable side

`UseLocationComponent` is an entity component. Its `MsgEntityInit` (`0x2354750`) takes the component resource
(`+0x30`), its `UseLocationResource` (`resource+0x28`) and the entity (`+0x48`), calls the manager's create
`0x23f5b00`, and stores the `UseLocation*` at `component+0x50`. The same init call installs the resource's helper name
and use conditions. `MsgEntityUpdate` (`0x2360cf0`) moves the runtime location with the entity through `0x23d8250`.

The component's messages are the whole prompt contract:

| Message | Handler | Effect |
|---|---|---|
| `MsgGetUseLocations` | `0x2363c00` → `0x2353370` → `0x1904030` | Appends `component+0x50` (the `UseLocation*`) to the caller's array at `msg+0x10` |
| `MsgGetUsability` | `0x2363bf0` → `0x2353110` | If `component+0x50 == msg+0x18`: rejects when `resource+0x21 DisableAfterUse` and `component+0xb0` is set; otherwise runs every condition at `resource+0x38` (condition vfunc `+0x68`) and writes the result at `msg+0x20` |
| `MsgGetUsePrecondition` | `0x2363c10` → `0x2353390` | Fills a precondition/affordance record from the resource and the runtime orientation |
| `MsgUse` | `0x2363c30` → `0x2359b40` | Runs `resource+0x48 UseAction` on the component entity and `resource+0x50 UseActionOnUser` on `msg+0x10 User`; sets `component+0xb0 = 1` and `msg+0x21 = 1` |
| `MsgUseLocationClaimed` / `Released` | `0x2363c40` / `0x2363c50` | Claim bookkeeping |

The same shape exists on the other world-prompt components, which is why they all use the same selector:

| Prompt in the game | Component (descriptor) | Use-location resource | Handlers |
|---|---|---|---|
| Terminal, NPC talk, a structure's actions | `UseLocationComponent` `0x4afe350` | `UseLocationComponentResource+0x28` | above |
| Pick up a body or an object | `PickUpComponentBase` `0x4ed3850`, `PickUpComponent` `0x4ede670` | `PickUpComponentBaseResource+0x20` | `MsgGetUseLocations` `0x37721a0` → `0x376db30`; `MsgGetUsability` `0x3772190`; `MsgUse` `0x37721d0` |
| Get into a vehicle / mount | `MountUseLocationsManagerComponent` `0x4b40b70` | `MountUseLocationsComponentResource+0x20` | `MsgGetUseLocations` `0x245cdb0`, `MsgGetUsability` `0x245cd90`, `MsgUse` `0x245cde0` |
| A vantage point, a rest/overlook prompt | `VantageComponent` `0x4e0a3b0` | `VantageComponentResource+0x20` | `MsgGetUseLocations` reuses `0x2353370`; `MsgGetUsability` `0x34dc380`; `MsgUse` `0x34e4550` |
| Ladder/anchor movement | not pinned; `UseSpeedModifierComponentResource.UseLocations +0x28` is the only reflected array of use locations for movement | — | — |

The last row is an atlas gap: ladder and climbing-anchor prompts are not proved to use a component of a reflected
type. They may be script-registered action icons (see "The script list" below).

### The selector

The selector is `UserComponent` on the player entity, not a global HUD service. Its `MsgEntityUpdate` (`0x2359460`)
does, every update:

1. Calls the manager query `0x23f6580(manager, component+0x70, component+0xa8, 0)`. The query wrapper calls
   `0x23f15d0`, which walks the manager's spatial-hash cells covering the query box at `component+0x70` (six doubles,
   built from the user's `UseBox`; the exact construction is not pinned). For every `UseLocation` whose resource
   bounds overlap the box it applies the caller's type filters and the location's own runtime checks, then adds it to
   the result list at `component+0xa8`.
2. Splits the result into the player's lists at `component+0xb8/+0xc0` (manual) and `component+0xd8/+0xe0` (auto
   use): a location is auto-use when `AutoUsePlayer +0x60` (or `AutoUseAi +0x61` for an AI user) is set; the other
   list takes an unclaimed location (`useLocation+0x70 == 0`).
3. Clears the query result and hands the list to a callback/job (`FUN_141a0d190` on global `0x7bc4e70+0x358`,
   callback `0x1422dc3f0`) for the condition pass. The final choice is per use, not stored in `UserComponent` by this
   function.

The per-location test is decisive:

| Test | Function | Instruction |
|---|---|---|
| Player/AI allowed | `UseLocation::vfunc_16` `0x23d3600` | Reads `resource+0x48` for a player user and `resource+0x49` for an AI user |
| Bounds (distance) | `0x23f15d0` | AABB overlap of the query box and `resource+0x20`; the user box is centred on the player |
| Facing angle | `0x23d3600` | Dot product of the user's facing (`+0xec/+0xf0/+0xf4` of the user) with the direction to the location; compares against a float at `resource+0x70` (the reflected `MaxUseAngle` is at `+0x6c`; the relation between the two is not established) |
| Height difference | `0x23d3600` | `location z - user z` against the `MaxHeightDifference` range `resource+0x74/+0x78` |

The game variant adds three checks in `UseLocationGame::vfunc_16` (`0x362c8e0`) before the base test:

| Check | Field | Code |
|---|---|---|
| Spherical bounds | `IsSpherical +0xa0` | Point-in-sphere against the location's two bound points |
| Must be in front | `NeedsToBeInFrontOfPlayer +0xa1` | `FUN_14362d320` |
| Line of sight | `NeedsLineOfSight +0xa2` | Shape query `FUN_141c20ce0(global 0x14578c140, ...)` between the user and the location; the exact ray geometry is not pinned |
| Conditions | `Conditions +0x50` | Condition vfunc `+0x68`, run from base `0x23d3600` |

Confidence: high for the field reads and for the AABB/angle/height tests; medium for the exact line-of-sight geometry.

`UseLocationConditionIsLookingAtLocation` (`0x4e6d840`, `LookAtPoint +0x30`, `LookAtAngle +0x40`) is the condition
form of "looking at them"; `UseLocationConditionIsPlayer` (`0x4b25430`), `IsEntityVisible` (`0x4e6d5d0`),
`IsEntityReachable` (`0x4b25360`) and `IsInstigator` (`0x4e6dab0`) are the other relevant conditions. Which of them a
terminal, ladder or NPC resource carries is resource data.

The use path itself is shared by all components. `0x23d34c0` is the test-and-use gate: it sends
`MsgGetUsabilityForUser` to the user and `MsgGetUsability` to the location entity, then calls the `UseLocation`'s
`vfunc_16`; on success the caller invokes `UseLocation::vfunc_14` (`0x23da2d0`), which sends `MsgUse` to the
location's entity and `MsgUsedEntity` to the user. `0x242dda0` (a random-order walk over one entity's
`MsgGetUseLocations` answer) and `0x2432350` (the `AIUsableComponent_sExportedImmediateAttach` export) are two
callers of that gate. The exact player-input dispatch into it was not pinned; the game's player action state machine
is script-driven at this level. Confidence: high for the messages and the shared gate, medium for the input edge.

### The HUD side

Two HUD logics draw this family of prompt:

| Logic | Slots | Per-frame update | Widget |
|---|---|---|---|
| `DSUIActionIconHUDLogic` `0x4cd1dd0` | 8 | `FUN_143052e40` `0x3052e40`, one pass over the 8 data entries; `FUN_143049850` `0x3049850` updates one slot | `ItemTemplateElement +0xc0`, `ItemIconRootElement +0xc8`, `ItemSecondIconRootElement +0xd0`, `ItemActionText +0xe0`, `ItemCautionActionText +0xe8`, `ButtonHoldIconTemplateElement +0x100`, `ButtonHoldAnimator +0x108` |
| `DSUILocatedActionIconHUDLogic` `0x4cf0420` | 16 | `vfunc_11` `0x3094160` calls `FUN_143099e70` `0x3099e70` once per 0x158-byte slot | `ActionIconRootElement +0x98`, `ActionIconImageRootElement +0xa8`, `ActionIconTextElement +0xb0`, `ActionIconChangeAnimator +0xd8` |

Both read an action-icon data entry per slot. The eight data entries of `FUN_143052e40` are 0x40 bytes each and
start at `data + 0x20 + slot*0x40`; the offsets below are relative to one entry:

| Offset | Use |
|---|---|
| `+0x00` | Action label id; `FUN_1430354a0` compares it with the slot's previous value |
| `+0x04` | Second id; the code special-cases `0x9c` |
| `+0x08` | Third id, passed to the text update |
| `+0x0c..+0x14` | 16 bytes handed to the text element (two string/native-text handles) |
| `+0x14` | Counter (`== 1` when the slot is counted as available) |
| `+0x18` | Type byte (7 is the default; other values change the icon path) |
| `+0x1c` | Icon index (`-1` = none) |
| `+0x24` | Hold progress / timer |
| `+0x28` | Active |
| `+0x29` | Caution: 1 draws the row as unavailable (red triangle over the keycap), 0 normal (live, seventh run) |
| `+0x2b` | Hold |
| `+0x38` | A pointer the text path reads |

The label resource is `DSUIActionIconHUDLocalizedResource` (`0x4cd1570`), reached from `DSUIHUDResource+0x88`. Its
fields are in `EDSUIActionLocalizedId` order: `None +0x20`, `PickUp +0x28`, `LoadOn +0x30`, `Build +0x38`, ...,
`InteractTerminal +0x60` (id 8), `Transfer +0x68`, `Carry +0xb0` (id 0x12), `SendLike +0x160` (id 0x28). A slot's
`+0x20` id therefore selects the text by the same enum. `DSUIHUDResource.ButtonIconCollection +0x40` is the glyph
atlas; the bound device function selects the icon.

Thread: the HUD logic updates run in the HUD's own job, like the marker HUD (`mod/game_offsets.md`, "HUD markers").
The `UserComponent` update and the use-location manager run in the entity update. The manager uses SRW locks
(`0x23f15d0`, `0x23f5b00`), so a reader in another job is at least lock-protected; the exact job assignment is not
proved. Confidence: medium.

### The script list

A second prompt path is not component-based and is the cheapest for a mod: `DSPlayerSystem` keeps a dynamic array of
0x70-byte action-icon info records at `DSPlayerSystem+0x206a0` (count) and `+0x206a8` (array). The script exports
`DSPlayerSystem_sExportedRegisterActionIconInfo` (`0x26e6fb0` → `0x26e9ae0`) and
`...UnregisterActionIconInfo` (`0x26e75a0` → `0x26ead80`) add and remove records by a 32-bit id. The array is scanned
every player-action update by `FUN_1427f3430` (`0x27f3430`), called from slot 35 (`0x279ee10`) of the player-action
object (vtable `0x3d82080`, ctor `0x27806f0`). The selector is exactly "near and facing":

1. Only while the state object at `param_1+0x28` reads `+0x54b8 == 1` (normal play).
2. Height: `|record z - player z| <= 4.0 m` (`record+0x18`, `player+0xd8`).
3. Angle: the planar angle between the player's facing (`player+0xec/+0xf0/+0xf4` at the time of the call) and the
   direction to `record+0x8/+0x10/+0x18` must be within `record+0x40` (default `0x3f490fdb` = 45°).
4. Visibility: unless the record id is the special `0x265fb434`, `FUN_1426ec300(point, 0.5f, 0)` tests the line of
   sight.
5. Nearest wins, by squared 3D distance.

The selected record is published into the player-action object: `+0xbc8` the record pointer, `+0xbd0` its `+0x48`
id, `+0xbd4` the `+0x4c` id mapped through `0x27a2030`, `+0xbdc` its `+0x54` byte, `+0xbe2` its `+0x55` byte, and
`+0xbf0` a selection counter. The tail of `0x27f3430` then calls `FUN_1427e2150(player+0x60, player+0xbd0, 0)`, which
updates the input/action state for that action id.

Register record, as written by `0x26e9ae0`:

| Offset | Type | Meaning |
|---|---|---|
| `+0x00` | u32 | Id (unique; unregister by it) |
| `+0x08` | f64 x3 | World position, game axes |
| `+0x20` | 32 bytes | Copied raw from the caller's input `+0x18..+0x38`; meaning unknown |
| `+0x40` | f32 | Max angle, radians; default 45° |
| `+0x48` | u32 | Action label id passed as the third argument (the selector compares it with 0 and 3) |
| `+0x4c` | u32 | Id passed as the fourth argument; `0x27a2030` maps it to an index in a 0xeb-entry table |
| `+0x50` | f32 | Constant `0x3f490fdb` (45°) |
| `+0x54` | u8 | 0 |
| `+0x55` | u8 | The sixth argument, a bool |
| `+0x58` | u32 | Fifth argument; used in a `FUN_14284a7d0` notify-style call |
| `+0x60..+0x6f` | — | Zero |

The input struct is 0x40 bytes: three f64 at `+0x00..+0x17`, then four qwords at `+0x18..+0x37`, then an int at
`+0x38`. The four qwords and the int are the unknown `+0x20..+0x40` block and the angle `+0x40`. The meanings of the
fourth and fifth arguments are not established.

## P2: what one prompt carries

| Part | Stored as | Where | Confidence |
|---|---|---|---|
| Action label / text | `EDSUIActionLocalizedId` id → `LocalizedTextResource` | Action-icon data entry `+0x00`, label resource `DSUIActionIconHUDLocalizedResource`; use-location `UseLocationResource.DisplayText +0x88` | High |
| Title / details line | Second `LocalizedTextResource` ref | `UseLocationPromptUIDataBinding.DisplayName +0x10`, filled by `MsgGetUseLocationPrompt` responders | High |
| Name source | `CharacterDescriptionComponentResource.LocalizedName +0x20` (also description `+0x28`, class `+0x30`, icon `+0x38`, level `+0x40`) | `CharacterDescriptionComponent` handler `0x375fbd0`; `VoiceComponent` handler `0x2353270` | High |
| Icon | `Ref<Texture>` | `UseLocationResource.ActionIconTexture +0x80`; action-icon entry icon index/type `+0x1c/+0x18` | Medium |
| Input function (tap/hold) | `EDeviceFunction` | `UseLocationResourceGame.UseFunction +0xb0`; `UseTime +0x64` gives the hold time | Medium-high |
| Button glyph | HUD button icon collection | `DSUIHUDResource.ButtonIconCollection +0x40`; the device function selects the bound key/pad glyph | Medium |
| Hold presentation | `ButtonHoldIconTemplateElement +0x100`, `ButtonHoldAnimator +0x108`; entry `+0x2b` hold and `+0x24` progress | Action-icon HUD resource and data | High |
| More than one action at once | 8 slots in the action-icon HUD, 16 in the located HUD; `MsgGetUseLocations` returns a list | `FUN_143052e40`, `0x3094160` | High |
| Distance | Not a prompt field; it is the selector's AABB test | `0x23f15d0`, `UserComponentResource.UseBox +0x20` | High |
| Likes | Not a prompt field | Compass info plate / like-counter systems (see P3c) | High |

The prompt text is not a UTF-16 field in this pipeline:

- `UseLocationPromptUIDataBinding` holds only two `cptr<LocalizedTextResource>` values (`+0x8`, `+0x10`).
- `LocalizedTextResource` (`0x4a77f70`) has no reflected text member; its `MsgReadBinary` (`0x1dec320`) registers the
  resource in an interned localization table, and its runtime node is at `+0x30`. Making one at runtime from a
  UTF-16 string is not established.
- The proven UTF-16 route in the mod is a different record: the hologram name (`mod/nametag.h`,
  `mod/game_offsets.md`, "Finding the marker HUD and a custom label"). A `HUDTextResource` does have a native
  `WString Text` at `+0xb8`, but reaching the live prompt element and writing it is a HUD-internal write, not an
  established prompt API.

The two fields are combined by `UseLocationGame::vfunc_15` (`0x362cc80`): it asks the target entity with
`MsgGetUseLocationPrompt`; if the location resource has `DisplayText +0x88`, that text becomes
`binding+0x8 PromptMessage` while the responder's `DisplayName` at `binding+0x10` is kept. A responder therefore
supplies the name/details line, and the location resource supplies the action text.

Practical consequence: use a fixed game label (for example `Transfer` for hand-over, `Carry` for carrying,
`SendLike` for a like) and keep the player's own name in the hologram name record. `PromptMessage` is the action text
and `DisplayName` is the entity name; the two are independent.

## P3: routes to show a prompt over a mod-made body

### (b) Register an action-icon info entry — the cheapest

The same pattern as the HUD markers: the mod calls a game export on the game thread, keeps a record alive, and the
game's own selector and HUD do the rest. No entity, component, save record or game action is made.

| Step | Call |
|---|---|
| Make the body | existing `others.h` / `double.h` body |
| Each tick or on a change | `DSPlayerSystem_sExportedRegisterActionIconInfo(record, id, actionLabelId, unknownId, unknown2, bool)` (`0x26e6fb0`) with `record` = the 0x40 input block whose first 24 bytes are the body's world position |
| On hide/remove/world change | `DSPlayerSystem_sExportedUnregisterActionIconInfo(id)` (`0x26e75a0`) |

- Cost: one call per record change, one 0x40-byte input block and one 0x70-byte game record.
- The selector gives distance, facing, height and line-of-sight for free; it already follows the player.
- The label is a fixed game action label. It cannot carry the player's own name or a custom string.
- The key shown is the game's bound function for that action; the mod's `H` remains its own key. Pressing the shown
  key does not run the mod's hand-over: the mod must still read `H` (or the shown key) itself.
- Risks: the meanings of the fourth and fifth arguments are unknown; a wrong id can select a different label or
  input state. Register on the game thread; the array is not lock-protected. The array is scanned every player
  update, so the record must not be freed before it is unregistered.
- Confidence: medium-high that this is the cheapest working route; medium for the exact visual result.

### (a) Create a `UseLocationComponent` on the body from a reused resource

`Entity_ExportedCreateComponent` (`0x2361930` → `0x234ae90`) creates a component from a component resource and adds
it to an entity: `create(entity, componentResource, replace)`; with `replace` true it first removes an existing
component built from the same resource. `UseLocationComponent::MsgEntityInit` then creates the `UseLocation` through
the manager, so the body enters the normal selector and prompt pipeline.

Which resource to reuse, closest first:

| Existing prompt | Component resource | Why |
|---|---|---|
| Carry a body | `PickUpComponentResource` `0x4ede5b0` (or `PickUpComponentBaseResource` `0x4ede420`) | The game's own "pick up a body/object" prompt; its `UseLocationResource +0x20` is the label/icon |
| Hand cargo to an NPC/prepper | a terminal's or NPC's `UseLocationComponentResource` `0x4afe290` | The label is the terminal/NPC action text; the resource's `UseAction` would run the game's own action unless intercepted |
| Like a structure | a structure's `UseLocationComponentResource` | Same pipeline; the structure's resource carries the like action |
| Generic "use" | any `UseLocationComponentResource` whose `UseLocationResource.DisplayText` is `UsrLocation` (label id 0x23) | Text is generic and safe |

- Cost: one export call plus a resource pointer. The resource can be found at runtime from an existing entity:
  read the component list at `entity+0x90` (count) / `entity+0x98` (array), then each component's `+0x30` resource.
- Risks: the resource is shared with the game's entity; the component's `UseAction`/`UseActionOnUser` can run a real
  game action on the body (for example a dialogue or a pick-up). Conditions (`IsPlayer`, `IsLookingAtLocation`,
  `IsEntityVisible`) run against the body and the user; most should pass for a `DSPlayerAKukanEntity`, but this is not
  proved. `DisableAfterUse` and the used flag `+0xb0` can silence the prompt after one use. A component that the
  entity resource did not build may not be removed cleanly with the body.
- The displayed key comes from the resource's `UseFunction`; it cannot be `H`.
- Confidence: medium for the component being created and registered (the export is generic and exactly this shape);
  low-medium for a clean prompt and a safe action with a reused resource.

### (c) Reuse the compass info plate

The game's structure/character card is the compass HUD info plate:

- `DSUICompassHUDLogicResource.InfoPlateResource +0x658` → `DSUICompassHUDInfoPlateResource` (`0x4ce0c20`):
  `Line1..Line4` text/icon rows (`+0x60..+0x118`), `LikeInfoRootElement +0x188`, `LikeInfoNumTxtDefElement +0x198`,
  `LikeInfoNumTxtOnlineElement +0x1a8`, `StructureInfoRootElement +0x200`.
- The name comes from `CharacterDescriptionComponent` (`MsgGetDisplayName` `0x375fb20`; resource `LocalizedName +0x20`);
  likes come from the game's like-counter path (`DSUILikeCounterHUDLogic` `0x4cf0260`) and the compass data.
- No API to feed the plate for an arbitrary entity was found. The plate is driven by the compass logic from the
  entity it is aimed at; reusing it means giving the body the components/properties the compass reads, or driving the
  plate's `HUDText` elements directly (a HUD-internal write).

- Cost: high; risk: high; confidence low. Use it only if the registration route cannot show enough detail, and keep
  the proven hologram name label for the player's name.

### Ranked

1. **(b) action-icon registration** — cheapest, no entity change, game selector and HUD, fixed labels.
2. **(a) `UseLocationComponent` from a reused resource** — needed only if the press must be a real game `MsgUse`
   and the game's own action must run or be interceptable.
3. **(c) compass info plate** — only for a full name/likes card; not a prompt.

## P4: the key and the callback

| Event | Message / function | Notes |
|---|---|---|
| The game decides the prompt's key | `UseLocationResourceGame.UseFunction +0xb0` (`EDeviceFunction`) | The controller/keyboard binding maps the device function to the glyph; the default interaction is `EDeviceFunction.Use` (16) |
| The user uses a location | `UseLocation::vfunc_14` `0x23da2d0` | Sends `MsgUsedEntity` to the user and `MsgUse` to the location entity |
| The target entity receives it | `MsgUse` `0x4b071a0`, `UseLocationComponent::OnMsgUse` `0x2359b40` | `msg+0x10` user, `msg+0x18` location (inferred), `msg+0x21` result; runs `UseAction`/`UseActionOnUser` and sets `component+0xb0` |
| The user is told | `MsgUsedEntity` `0x4b07320` (`+0x0 UsedEntity`) | `Humanoid` handler `0x37446a0`; also quest triggers and `CrowdComponent` |
| Claim lifecycle | `MsgUseLocationClaimed` `0x4b06960`, `MsgUseLocationClaimedReleased` `0x4b06a20` (`+0x18 User`), `MsgUseLocationReleaseClaim` `0x4b06ae0` | `UserComponent` handles the release request |

A mod can run its own action in three ways: hook `UseLocationComponent::OnMsgUse` (`0x2359b40`) or the shared gate
`0x23d34c0`/`0x23da2d0` and act on `MsgUse` before or after the game's action; choose a reused resource whose
`UseAction`/`UseActionOnUser` are empty and treat `MsgUse` as the trigger; or ignore the game's dispatch and read its
own key (`H`, already in `pad.h`), using the prompt only as a display.

Key binding: the prompt cannot be bound to `H` through the resource. `UseFunction` is an `EDeviceFunction`, and the
game's controller configuration maps that enum to the player's bound key/button. `H` is not an `EDeviceFunction`; the
mod's `H` stays an ordinary pad key. If the displayed glyph must be `H`, the mod must draw its own glyph/text or
replace the bound key, which is a user setting and out of scope. The script-registered action icon's fourth argument
may also name an input/function id (`0x27a2030` maps it), but it is not proved to accept an arbitrary key either.
Confidence: high for the message flow and `UseFunction`; medium for the registration-route input id.

## P5: live plan

Each step is a static hypothesis with a decisive live read. Cheapest first. One live run at a time; no game is
started by this research.

### Step 1 — confirm the components (read only, one run)

The terminal and the body must be found, then their component lists dumped.

```sh
# find the entity addresses from the mod's own log/status, then:
python3 comps.py <PID> <TERMINAL_ENTITY>
python3 comps.py <PID> <BODY_ENTITY>
```

Decisive: the terminal shows `UseLocationComponent` (`vtable 0x3d041c0`) and the body does not; the body shows the
component list the mod already reads (`entity+0x90/+0x98`). This also confirms or refutes the ladder/anchor row.

### Step 2 — the registration route (cheapest working route)

Add one minimal lab verb, `puppet.prompt`, to the mod's stamped command channel (the same channel as
`puppet.double`/`puppet.map`), inputs:

```
puppet.prompt reg ID ACTION_ID UNKNOWN4 UNKNOWN5 BOOL
puppet.prompt at ID X Y Z
puppet.prompt clear ID
puppet.prompt dump
```

`reg` builds the 0x40-byte input block (`+0x00..+0x17` = the last `at` position, `+0x18..+0x37` zero, `+0x38` =
45°), calls `0x26e6fb0`, and records the id for `clear`; `clear` calls `0x26e75a0`; `dump` prints the live records
and the player-action selector fields. Then:

```sh
dskit start2 <TAG>
dskit ds 0 <TAG> cmd puppet.prompt reg 1 9 0 0 0
# stand the porter within 4 m of the body and face it
dskit ds 0 <TAG> shot prompt-body
```

Assert from memory, not the picture alone: `player+0xbc8 == record`, `player+0xbd0 == 9` (the chosen label id),
`player+0xbf0 != 0` while facing, and zero when turned away or farther than 4 m. `ACTION_ID` candidates: 9
`Transfer`, 0x12 `Carry`, 0x28 `SendLike`, 0x23 `UsrLocation`. A screenshot confirms the glyph and text; the memory
read proves the selector.

Live plan, lab verb: the verb exists as `prompt` in the `puppet.cargo` command family (`mod/promptlab.h`, documented in
[debug-menu.md](../docs/reference/debug-menu.md)), with the arguments of the sketch above plus `body N` (the N-th drawn other
player's chest), `at` (unregister and register again), `follow`, `clear all` and a `dump` that also reads the selected record from
the player-action object (porter, `+0x5460` controller, `+0x54a0` player state, `+0x828`, vtable `0x3d82080`). First run:
`prompt reg 1 9 0 0 0 body 0 STAMP` with one other player's body drawn, the porter within 4 m facing it, then `prompt dump STAMP`
facing, then turned away, then `prompt clear all STAMP`. Decisive: the memory assertions above; nothing has run live yet.

### Step 3 — the component route

Add a second verb, or extend the first:

```
puppet.prompt comp <BODY> <SOURCE_ENTITY> <COMPONENT_INDEX>
puppet.prompt compoff <BODY>
```

`comp` reads the source entity's component list, takes component `COMPONENT_INDEX`'s `+0x30` resource, calls
`Entity_ExportedCreateComponent` (`0x2361930`) with `replace = 1`, and reports the new component and its `+0x50`
`UseLocation*`. `compoff` removes it.

Decisive: `comps.py` on the body shows the new component; `component+0x50` is a live `UseLocationGame`; the manager's
query returns it (`UserComponent+0xa8`); the game's own prompt appears; `F` through the pad script reaches
`MsgUse`. Hook or log `0x2359b40` (or `0x23da2d0`) in the same run to prove the message. If the prompt appears but
the game action fires, the resource's `UseAction` is the cause; try a resource with empty actions or intercept the
message.

### Step 4 — the details line

If the name is wanted in the prompt, the only established source is the entity's `CharacterDescriptionComponent`
resource (`LocalizedName +0x20`); it is shared with the source entity, so it shows that entity's name, not the
player's. Do not try to write a UTF-16 string into the prompt binding. Keep the player's chosen name in the hologram
name record (`mod/nametag.h`), which is already live-proven.

### Step 5 — fallback and record

If both routes fail, the remaining fallback is to write the action-icon HUD's per-slot data directly
(`DSUIActionIconHUDLogic` data at `+0x80`, slot stride 0x40, fields in P1), the way the marker HUD writes the marker
list. That needs the live HUD logic instance and is a larger step; keep it as the fallback.

Every step gets a game-free test first (`make -C mod NAME-test`, and the fake-world property that the record is built
and cleared), and a live run with a screenshot plus a state read. The result belongs in `docs/VERIFICATION.md`, not in
this research record.

## Open questions

- The input path from `EDeviceFunction.Use` to `0x23d34c0`/`UseLocation::vfunc_14` is not pinned; the player's action
  state machine is script-driven at this level.
- Which components a terminal, ladder, anchor, cart or rest point carries is resource data; only the component types
  and their handlers are proved.
- The meaning of the action-icon info caller block `+0x18..+0x38` (four qwords) and of the fourth/fifth arguments
  is unknown; the meaning of the `+0x48` label id is inferred from the label resource order, not proved.
- Whether `Entity_ExportedCreateComponent` on a made body accepts a reused `UseLocationComponentResource`, and whether
  the component is removed cleanly with the body, is a live question.
- The exact ownership of the two HUD logics (action-icon vs located) for the terminal prompt is not proved; both draw
  the same family of prompt and both were read here.

## Live results (2026-12-02, first run)

One game, the lab verb `prompt` (debug-menu.md, "Interaction prompt"), at the Capital Knot distribution centre floor.

| Check | Result |
|---|---|
| The player-action object | Reached (porter `+0x5460` -> `+0x54a0` -> `+0x828`). With nothing selected it reads record `0`, label `3`, selection counter `0xffffffff`. |
| Register / list | `0x26e6fb0` adds the record: the list at `DSPlayerSystem+0x206a0` reads count 1 with the mod's id, place, 45 degree cone and label. Unregister and register again (the verb's move) works. |
| The game's own cargo prompt | A crate 2 m ahead shows the game's `E Carry on Back` prompt (the style wanted). That prompt is **not** a record of this list: the list held only the mod's record while it showed. |
| An ordinary record (id 1, label 9 `Transfer`, arg4 0, arg5 0, flag 0) | 1.75 m ahead at chest height, with and without the crate nearby: **not selected** (record `0`, label `3`), nothing drawn. |
| The special id `0x265fb434` (label 9, flag 1) | **Selected, then the game faulted**: access violation reading `0x84` at `ds.exe+0x2c69110`, stack `0x2ce0f2f` <- `0x27f3f02` (inside the selector `0x27f3430`) <- `0x27eb98f` <- `0x2993d77`. The selector passes this id on to the cargo (`DSBaggage2`) code, which needs a real case: the special id is the cargo path, not a general one. Never register it without a case. |

Reading: the selector reaches records, and the special id skips the test that dropped id 1 (line of sight, `0x26ec300`, per the static reading) and goes to cargo code. Open: why an ordinary record is dropped (the line-of-sight call's meaning and arguments, the label/arg4 values the game's scripts use) and where `Carry on Back` comes from.

## Round 2

Static follow-up for contributors, 2026-12-02, build 13300582, using the same executable and method as above and
[the HUD study](interaction-prompt-hud-re.md). The executable's SHA-256 was checked again and matches that study.
No game client ran in this round. The preceding live results are supplied evidence, not checks repeated here.
Instruction addresses below are RVAs; proposed calls and visual results still need a live check.

**Corrections to the earlier reading:** `0x26ec300` is a camera projection gate, with no collision trace.
`record+0x48` is a pad-action **slot**, not `EDSUIActionLocalizedId`. Arg4, at `record+0x4c`, supplies the localized
label, translated to an internal action number first. The selector reads its facing limit at `record+0x50`, not
the copied input angle at `+0x40`. Thus the first trial supplied slot 9 (Sprint), label None, and a disabled action;
it did not request a Transfer prompt. These corrections supersede the corresponding claims above and the current
lab verb's parameter descriptions; this round changes only this research record.

### R1: registration-list selection

Notation: `S` is the player-action object (vtable `0x3d82080`), `P=*(S+0x60)` is the pad operator,
`C=*(S+0x28)` is the controller, `E=*(S+0x30)` is the porter entity, `B=*(S+0x50)`, and `R` is one
0x70-byte registration record. `D(k)=P+0x3720+0x60*k` is a derived pad-action presentation entry.
Use finite positions and valid slot numbers: these native routines do not validate a mod's inputs.

The full order in `0x27f3430` is:

1. `0x27f3469`: require `u32[C+0x54b8]==1`. Otherwise reset the selection, including `S+0xbc8=0`,
   `S+0xbd0=3`, `S+0xbf0=0xffffffff`, and return. This is a controller-state test, not a record flag.
2. `0x27f34ec..0x27f351a`: require `u32[C+0x54bc]` to be 0 or 3, **or** both `*(B+0x428)!=0` and
   `(u32[*(B+0x428)+0x5b8]&0x400000)!=0`. Otherwise call reset `0x2797150(S+0xbc8)` and return.
3. Before scanning the list, `0x27f3569..0x27f3a2c` maintains the game's own special cargo registration and its
   cached objects (`S+0xc28/+0xc30`), as described in R2. This is not an eligibility test on every ordinary record.
4. `0x27f3a33`: an empty list resets and returns. `0x27f3ab7..0x27f3acc`: if `f32[S+0xc24]>0`, subtract
   frame delta and return without rescanning. Completion sets this cooldown to 4 s (`0x27f4295`).
5. `0x27f3af9..0x27f3b1d`: compute the porter's planar heading with `0x25e48d0` from
   `f32[E+0xec], f32[E+0xf0], f32[E+0xf4]`. This is the entity's facing, not the camera forward vector.
6. For each `R`, in list order, `0x27f3bb0..0x27f3bd3`: reject if
   `abs(f64[R+0x18]-f64[E+0xd8])>4.0`. This is a **height** limit. There is no 4 m radial-distance cutoff.
7. `0x27f3bd9..0x27f3c8e`: let `dx=R.x-E.x`, `dy=R.y-E.y`; convert to floats, calculate
   `atan2(-dx,dy)` with vector helper `0x1946b20`, subtract the heading, `fmod` by `2*pi`, wrap to
   `[-pi,pi]`, and take the magnitude. Reject if greater than `f32[R+0x50]`. The decisive instruction is
   `0x27f3c88: vcomiss xmm0,DWORD PTR [r14+0x40]`, where **`r14=R+0x10`**. Registration writes
   `R+0x50=0x3f490fdb` (45°). The lab's `angle DEG` changes `R+0x40`, which this test does not read.
8. `0x27f3c90`: id `0x265fb434` skips the following two tests, proceeding to step 10. Every other id has the
   same ordinary path; there is no second special registration id in this function.
9. `0x27f3c9d..0x27f3cf7`: if `V=*(B+0x428)` is non-null and `u32[V+0x37c]!=0`, require an entry in
   `DSPlayerSystem+0x202b0` count / `+0x202b8` pointer array whose `u8[entry+0xf0]==0x1c`. If none exists,
   reject. Then `0x27f3f2c..0x27f3f6d` calls
   `0x26ec300({R.x,R.y,R.z+1.0},0.8f,nullptr)` and rejects on `AL==0`. The float is `0x3f4ccccd`,
   **not** 0.5. Both the context gate and this projection gate are bypassed by the special id.
10. `0x27f3f73..0x27f3fca`: let `k=i32[R+0x48]`. If `u8[D(k)+5]==0` or `i32[D(k)]==0x24`, accept
    this arbitration gate. Otherwise map `i32[R+0x4c]` with `0x27a2030`, scan all 0x4a `D` entries from the
    beginning, and require the **first** entry whose `i32[D]==mapped` to have `u8[D+5]!=0`. No match or an
    inactive first match rejects. Internal action `0x24` maps to localized `Dummy=0x22`, not SearchBaggage.
11. `0x27f3fd0..0x27f4033`: compute squared 3D distance using float-converted differences in all three axes.
    Retain `R` only if strictly smaller than the best so far (initial `FLT_MAX`); equal distances keep the earlier
    record. End of scan: no winner calls `0x2797150`; a winner is published and submitted as described in R2.

Neither arg5 (`+0x58`) nor flag (`+0x55`) participates in these per-record rejection tests. The copied transform
block `+0x20..+0x40` is not read by this scan. Slot (`+0x48`) and arg4 (`+0x4c`) participate in step 10;
neither is checked for a safe range before indexing.

#### The supposed line of sight

`0x26ec300` looks up the local actor through `0x23c5060(*(image+0x7bc7568),image+0x4b1acb8)`, requires
its `+0xd0`, takes the camera at `*(actor+0xd0)+0x20`, and calls camera vslot `+0x98` to obtain its view data.
It passes those data and the world point to `0x26ebbe0` (`0x26ec374`). That helper builds camera/frustum matrices
with `0x1e06150`, projects the world point, divides by homogeneous W, and returns projected components at output
`+0`, `+4`, `+8`. It also rejects a negative camera-plane expression and components `+0/+4` outside `[-1,1]`.
`0x26ec393..0x26ec3b3` further requires the magnitudes of those first two components to be at most 0.8.
If the optional third argument is non-null, it receives their maximum magnitude (`0x26ec3ba`).

**True means the raised point passes this camera/frustum and central-projection test; false means it does not, or
the actor/camera prerequisites were unavailable.** There is no physics query, collider mask, ignored entity or
wall test in either helper. It traces against **nothing**. A clear path between the porter and the point says
nothing about this test. Moving the camera can change selection without changing porter facing. A record already
at chest height is tested another 1 m higher; the verb's `body N` adds 1.2 m, making the projected test point
2.2 m above that body's feet.

The ordinary-versus-special result isolates the extra **context/projection block**, provided the controller,
arbitration entries and position were the same between trials. The projection is the leading explanation for the
chest-height failure; the supplied readings do not contain its return, projection coordinates or the context
fields. **Unknown: the exact branch that rejected that particular frame.** It would be incorrect to identify a
wall trace, or claim that the projection call returned false, from the supplied final selection fields alone.
Flag 0 is not a selection rejection, although it matters for the eventual row.

For a point 1.75 m directly ahead: normalize `(E.forward.x,E.forward.y)` and use
`(E.x+1.75*fx,E.y+1.75*fy,E.z)` as the first lower-point trial. Its height difference and planar angle are zero,
and squared distance is 3.0625. Use an ordinary unique id, slot 3, arg4 9, arg5 0, flag 1. This passes the geometric
height/facing tests and requests Transfer on the Action binding; it passes the **whole** selector only when steps
1–4, 9 and 10 also pass. No registration arguments guarantee selection at chest height for an arbitrary camera.
The decisive next observation is the projection of `(R.x,R.y,R.z+1)`, alongside those gates.

### R2: selected records, action slots and labels

`0x27f3f02` is the **return address** of the call at `0x27f3efd`, not a separate function. The whole block belongs
to `0x27f3430`. On a changed winner, `0x27f3d67..0x27f3dc4` resets the old request, allocates a generation
from `P+0x173f0` (wrap after `0x0fffffff` to 1), and fills:

| Source | Destination | Meaning |
|---|---|---|
| Record pointer | `S+0xbc8` | Selected registration |
| `R+0x48` | `S+0xbd0` | Pad-action slot, valid indices `0..0x49` |
| `map(R+0x4c)` | `S+0xbd4` | Internal action number, later mapped back to the localized label |
| `R+0x54` | `S+0xbdc` | Hold flag; the registration export initializes it to 0 |
| `R+0x55` | `S+0xbe2` | Availability/presentation byte |
| New generation | `S+0xbf0` | Request identity, not a distance or persistent record id |

The common submission at `0x27f419a` is `0x27e2150(P,S+0xbd0,0)`. It arbitrates by priority against
`P+0x1220+0x80*slot` and copies the action request through `0x27e7460`; it is not a label setter on a widget.
The pad update `0x282d620` derives `D(slot)` from that state. The general HUD producer `0x27d1460` then turns
the derived entry into a row. Internal action zero makes the derived entry absent (`0x282d620` tests its source
`+4`); therefore **arg4 0 gives no ordinary action row even if the registration is selected**.

The slot-to-logical-input table is `0x3d7f760`, pairs of u32 `{slot,EDSFunction}`, installed into global
`0x7bea688` by `0x278bec0`/`0x282d620`. Examples: slot 0 → `0x105 ChangeStance`, 1 → `0x106 Jump`,
2 → `0xf2 Access`, 3 → `0xf3 Action`, 9 → `0x107 Sprint`, `0xa` → `0xf1 Pickup`, `0xd/0xe` →
right/left pickup functions `0xea/0xe9`. In particular, 9 in the lab's LABEL position chooses Sprint's slot;
it does not select the label Transfer. Values `0x4a` and above are not valid slots, regardless of whether they
name a valid localized label.

#### Arg4's complete translation table

`0x27a2030(P,label)` scans **235 u32s** at `P+0x173f4`, returning the first matching index; no match returns 0.
The constructor `0x2783a60`, initialization beginning at `0x278400d`, supplies this table. It maps internal action
number → `EDSUIActionLocalizedId`, not an arbitrary key id or script hash. These are all entries in hexadecimal;
each line's left number is its first index, followed by values at consecutive indices:

```text
00: 00 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f
10: 10 11 1b 00 00 12 13 14 15 16 17 18 19 1a 1c 1d
20: 1e 1f 20 21 22 23 24 25 26 27 28 29 2a b7 2b 2c
30: 2d 2e 2f 8e 30 31 32 33 34 35 36 37 60 38 39 3a
40: 3b 3c 3d 3e 3f 40 41 42 43 44 45 46 47 48 49 4a
50: 4b 4c 4d 4e 4f 50 51 52 53 54 55 56 57 58 59 5a
60: 5b 6c 6d 5c 5d 5e 5f 61 62 63 64 65 66 67 68 69
70: 6a 6b 6f 70 71 72 73 6e 74 75 76 77 78 79 7a 7b
80: 7c 7d 7e 7f 80 81 82 83 84 85 86 87 88 89 8a a0
90: a1 a2 32 a3 8b 8c 8d 8f 90 91 92 93 94 95 96 97
a0: 98 99 9a 9b 9c 9d 9e 9f a4 a5 a6 a7 a8 a9 aa ab
b0: ac ad ae af b0 b1 b2 b3 b4 b5 b6 b8 b9 ba bb bd
c0: be bf c0 c1 c2 c3 c4 c5 c6 c7 c8 c9 ca cb cc cd
d0: ce cf d0 d1 d2 d3 d4 d5 d6 d7 d8 d9 da db dc dd
e0: de df e0 e1 e2 e3 e4 e5 e6 e7 e8
```

The accepted numeric label set is `0..0xe8` except `0xbc`; unknown values fall back to internal zero. Not all
accepted numbers have reflected enum names or established loaded text. Zero occurs at indices `00/13/14` and
maps back to index 0; label `0x32 Catch` occurs at `36/92` and maps to `36`. Useful values:

| Arg4 label | Internal action | Reflected label name |
|---|---|---|
| `9` | `9` | Transfer |
| `0x12` | `0x15` | Carry |
| `0x23` | `0x25` | UsrLocation |
| `0x28` | `0x2a` | SendLike |
| `0x35` | `0x39` | PickUpToBackPack |
| `0x36` | `0x3a` | PickUpToBackPackFromHand |
| `0xd1/0xd2/0xd3` | `0xd3/0xd4/0xd5` | PickMama / PickArtist / PickPorter |

The instruction at `0x27d1d43` reads `P+0x173f4+4*internalAction` for the HUD header's localized id; glyph
selection separately reads `0x7bea688+8*slot+4` (`0x27d1c5f` onward). This proves the two domains are independent.
`0x283b850` can substitute internal `49..4d/55/94` with `cb..cf/d0/d1` for the later BB/Lou presentation;
Transfer (internal 9) is unaffected.

#### Flag, notify and the cargo-only branch

Flag becomes request `+0x12`, then derived entry `+0xa`, then HUD row `+0x29` via
`0x3046810(A,row,flag)` in `0x27d1460`. It controls the row's availability presentation; it does not bypass
projection or install a callback. Use 1 for the enabled display trial. Registration's `+0x54=0` supplies the
ordinary tap presentation; its copied angle/transform does not make a hold prompt.

For any id other than `0x265fb434`, selected requests go straight from `0x27f3dcd` to common submission
`0x27f418f`. When generation `S+0xbf0` completes (`0x27adc50` at `0x27f4201`), the ordinary branch at
`0x27f4279` calls **`0x284a7d0(R.arg5,0,0,0,0)`**, resets the selection and sets the 4 s cooldown. That helper
constructs `MsgMissionPlayerNotify` and dispatches it through `0x33bacf0`, using arg5 as the message's first field
and routing argument. It is a mission notification id, not a pointer to a mod callback. It is suppressed while
the cargo manager's `+0x45d360` or `+0x45d370` is nonzero. Zero is not explicitly suppressed by the helper;
do not claim arg5 0 guarantees no mission handler. A display-only first trial should not press the advertised key.

The special id instead enters `0x27f3dd3..0x27f418a` regardless of slot, arg4 or flag. The call at
`0x27f3efd` is exactly:

```text
0x2ce0f00(*(S+0xc30), 0x1359e3eb, 1, 1, &temporaryActionCandidate)
```

`0x2ce0f00` checks cargo usability/rejection reasons. Its `0x2ce0f2a` call to `0x2c69110` reads the cargo object's
`+0x84`, then its resource `+0x90` and thresholds. Supplying a special registration without the native cached
object leaves the first argument zero: the first read is address `0x84`, exactly the supplied fault. The live
stack's `0x2ce0f2f` and `0x27f3f02` are return addresses after these calls. Flag 1 did not cause this dereference.

The native prepass uses `0x2c5b840(*(image+0x7bf4968),E+0xc8)` to find a nearest cargo object, discards it
outside 3.5 m, resolves its record with `0x2cab160`, applies cargo/session/usability gates, and maintains
`S+0xc28/+0xc30`. It builds its own special record through `0x26b25a0`; this native record uses slot 0,
arg4 `0xad EnterPrivateRoom`, `+0x54=1`, a `2*pi` angle at `+0x50`, and notify id `0x0560439c`.
It is not the general ground-crate pickup prompt. Registering the magic id through the export does not recreate
that state or those extra fields.

The selected special branch sets request timing `S+0xbe4=2.0f`, derives reason hashes in `S+0xc3c/+0xc38`
from cargo usability and other game states, and calls the cargo tool helpers `0x2d66770/0x2d307b0`. It can override
availability and send `0x284a7d0(arg5,1,reason,cargoId,0)` while input function `0x105` is active. Completion
sends `0x284a7d0(arg5,0,reason,cargoId,0)`, calls `0x2e80de0`, and for cargo kind 1 updates the corresponding
case through `0x2c57cf0/0x2c6ea60`. Ordinary records do none of that. The only other slot-specific branches here
are `S+0xbd0==3` → input check `0xf2`, and slot 0 → `0x105`, setting `S+0xc48`; these do not select label text.

Consequently the non-cargo candidate is **ordinary id + slot 3 + arg4 9 + arg5 0 + flag 1**. It requests
Transfer with the bound `EDSFunction.Action` glyph. Actual outdoor display, arbitration and mission notification
effects remain live questions. Merely changing id 1 to the special id is not a valid display experiment.

### R3: the ground crate's Carry on Back row

There are two distinct cargo scans. The special-registration prepass above uses `0x2c5b840`; the ordinary
pickup producer uses the cargo records below and needs no entry in `DSPlayerSystem+0x206a0`.

| Stage | RVA / data | Decisive operation |
|---|---|---|
| Gather nearby cargo records | `0x2823210` → `0x2cabbd0` | Fills pad operator `P+0xed0` count / `+0xed8` array |
| Order the initial results | `0x2cabbd0`, insertion around `0x2cac3c5..0x2cac449` | Compares squared distance of record position `+0x38/+0x40/+0x48`; inserts before farther entries |
| Choose a pickup candidate | `0x28be3d0`, slot `0xa` → `0x28c1690` → `0x28b4180` | Tests the cargo list, reach/carry capacity and eligibility; stores selected record at pickup object `+0x220` |
| Reorder for this pickup | `0x28b4180` → `0x2ce3640` | Sorts temporary record pointers by distance to the pickup reference point, using caller mode; returns first eligible record |
| Choose the action | `0x28c1690` | Assigns internal `0x39`; specialized body kinds can replace it with `0xd3/0xd4/0xd5` |
| Derive pad presentation | `0x282d620` | Converts submitted per-slot action state into `D(slot)` |
| Write the HUD row | `0x27d1460`, call `0x27d1d51` → `0x30495b0` | Writes the 0x24-byte header into one of eight source rows |
| Resolve and render | `0x3049850`, glyph helper `0x30cace0` | Uses localized id and logical-function descriptors, not a cargo entity |

`0x2cabbd0` scans the cargo manager's world-record collections, including `+0x44d620/+0x44d630` and
`+0x46d360/+0x46d368`; it applies geometry and, where requested, real physics queries through `0x1c20ce0`.
The caller builds its search position/range from the porter and player parameters. `0x2823210` also fills a
**different** list at `P+0xee8/+0xef0` with `0x2ca7fe0`: construction/interaction objects. Do not confuse that
list with cargo records at `+0xed0/+0xed8` or script registrations at `+0x206a0/+0x206a8`.

`0x28b4180` sorts through `0x2ce3640` when given a nonnegative reach, then walks in order and returns at the
first passing record. Its success store is `0x28b46fb: pickupObject+0x220=record`. Capacity checks include
`0x2cd21d0/0x2cd2330`, followed by `0x28b0a60`. Thus “nearest” means nearest **eligible in the selected source
list**, with source priority: ground records, an optional nearby carrier, then vehicle/container lists. It is not a
universal nearest-world-point API. `0x28c1690` also has held-input/multiple-case paths through `0x28bb820`.

The ordinary internal `0x39` maps to **localized `0x35 PickUpToBackPack`**, the Carry on Back label; internal
`0x3a` maps to `0x36 PickUpToBackPackFromHand`. For the ground pickup slot `0xa`, the glyph function is
`0xf1 kDSFunctionAction_Pickup`. That is why a crate can show E Carry on Back while the registration list
contains only the mod's record. The literal English resource contents and key E are supplied live observations;
the enum, mapping and producer path are static evidence.

A mod point cannot be appended to either cargo array as a position: those entries are cargo pointers whose
virtual methods, inventory, resource and ownership fields are read. The **presentation boundary** can accept a
mod-created row without any cargo object. Use `0x30495b0` after the native producer, not a cargo record forgery.
For label 9 it draws the stock Transfer label, with a chosen existing bound action; no separate reflected
Hand over label was found in `EDSUIActionLocalizedId`.

The marker hook at `0x3096571` calls sort `0x30934b0` on the marker list; it does not produce action rows.
It could supply a HUD-thread callback, but ordering against action production/rendering is **unknown**, and a row
written there can be overwritten before rendering. A narrower insertion is the existing call to `0x27d1460`
at **`0x27da09b`**, returning at `0x27da0a0`: wrap the original call, then append the row. Alternatively insert
at action renderer update `0x304ae20` after proving which callback owns the source. Check original bytes and trace
producer/renderer ordering before implementation; this static work does not establish thread identity.

The ordinary source `A=*(U+0x58)`, `U=*(image+0x7c00128)`, has eight rows at `A+0x20+0x40*i`; it has no
world coordinate. This achieves the crate's **screen action-row style** for a body selected by the mod. A widget
positioned over that body's head still requires the located subtree described in the HUD study. These are
different acceptance checks.

### R4: revised live plan

First isolate selection from display. Do not retry `0x265fb434`. Clear existing test records; stop `follow` so
unregister/reallocation does not invalidate a pointer being watched. Resolve the porter position/facing afresh.
With `X,Y` 1.75 m directly ahead and `Z` the porter's **feet** height, submit the existing verb payloads below;
append the normal command stamp when sending them:

```text
prompt reg 1 3 9 0 1 X Y Z
prompt dump
prompt clear 1
prompt reg 1 3 0x12 0 1 X Y Z
prompt dump
prompt clear 1
prompt reg 1 3 0x23 0 1 X Y Z
prompt dump
prompt clear 1
```

These request Transfer, Carry and UsrLocation on the Action slot. Do not use `9 0 0` as the slot/arg4/arg5 tuple.
Do not expect `angle 180` to relax the selector: that optional argument writes the wrong field for this scan.
For an Access-binding comparison, use `prompt reg 1 2 9 0 1 X Y Z` after clearing id 1. Registration silently
ignores an already-present id, so clear before changing fields. The same tests at chest height are comparisons,
not the starting assumption.

Watch or log, without patching gates:

1. `C+0x54b8/+0x54bc`, `*(B+0x428)` and its `+0x37c/+0x5b8`, the context list's `+0xf0` values, cooldown
   `S+0xc24`, `R+0x50`, planar angle, and `D(slot)+0/+5` plus the first mapped-action match.
2. The `0x26ec300` call at `0x27f3f66`: point `(R.x,R.y,R.z+1)`, XMM1 bits `0x3f4ccccd`, R8 zero;
   its output/return at `0x27f3f6b`. Capture `0x26ebbe0`'s output floats if the return is zero. This distinguishes
   missing camera, frustum rejection and the 0.8 cutoff. Change camera aim while holding porter facing fixed.
3. After selection expect `S+0xbc8==R`, **`S+0xbd0==3`**, `S+0xbd4==9` for Transfer, `S+0xbe2==1`, and
   `S+0xbf0!=-1`. Label 3 alone is not proof of no selection: it is also this valid Action-slot request.
4. Inspect the submitted action at `P+0x1220+3*0x80`, derived `D(3)`, then A's rows. Expect row `+8==9`,
   first descriptor function `0xf3`, row `+0x28=1` and `+0x29=1`. A screenshot proves the actual text/glyph.
   A selection without a row means submission/arbitration or producer gating, not projection failure.

If this still rejects, do one diagnostic capture of these gates instead of another parameter guess. Do not assert
an occlusion policy from this selector: it has no collision LOS test.

For the direct-row route, the minimal proposed new lab verb is:

```text
prompt row LABEL FUNCTION
prompt row off
```

For the first display proof use `prompt row 9 0xf3`; optionally bind the existing `body N` selection later.
This verb is **not implemented** by this research task. It stores a requested label/function and inserts each
frame at the verified post-producer boundary. It must refuse special mode `i32[A+0x220]!=0`, a full list, an
invalid label/function, an unavailable input source, or an unverified world/HUD generation. Do not clear native
rows or submit a pad-action request for this display-only route.

Build a 0x24-byte header with `0x302b940`, then set `+0` to a stable nonzero mod token, `+4` to internal action 9,
`+8` to localized label 9; first descriptor at `+0xc` uses the current native input-source byte, function `+0x10`
`0xf3` and style `+0x14=0`. Leave the second descriptor at its initialized source 7 / function `0xffffffff` /
style 0. Read the first source byte as the producer does, from `*(*(P+0x1158)+0x3d10)+5`, and refuse if that
device pointer is null or the source is sentinel 7; do not substitute a Windows keycode or an unrelated device enum.
Choose an inactive row with `0<=i<8`, call `0x30495b0(A,i,header)`, then set availability with
`0x3046810(A,i,1)`, execution with `0x3046830(A,i,0)`, feedback with `0x3046850(A,i,0)` and progress with
`0x3046870(A,i,0.0f)`. The adder's signed `i<8` check does not reject negative indices.

On off/remove, stop insertion and remove only a row whose token still matches, using `0x302fe70`; never erase
a native row that has reused its index. Keep mod activation in the existing hand-over code, and recheck selected
body/range/facing at activation. The native HUD row is presentation only and adds no cargo call, mission notify or
game action. Its binding and the mod's actual activation must agree before this becomes a player feature.
Verify insertion survives one producer update, native cargo/terminal rows remain intact, and off restores the
original presentation. Then test the separate located-widget route if world anchoring is required.

Unresolved: the exact rejection in the supplied ordinary-record frame; loaded label resources for unnamed table
values; whether this label/input combination is visible outdoors; producer/renderer thread ordering; and the
smallest native located subtree usable outdoors. The static result establishes the corrected parameters and
insertion contracts, not a successful live prompt.

## Live results, second run (2026-12-02)

Same place, the record as round 2 proposes: `prompt reg 1 3 9 0 1` 1.75 m ahead at the porter's feet height, facing it.
The list holds it (slot 3, label 9, flag 1); the player-action object still reads record 0, slot 3, label 0, counter
`0xffffffff`: **not selected**. A tutorial tip (Fast Travel) was on screen, which may hold the controller gate
(`C+0x54b8`/`+0x54bc`). Next: read the gates (round 2, R4 "Watch or log") instead of another argument guess.

## The lab verb after round 2

The verb now follows round 2 (debug-menu.md, "Interaction prompt"). `prompt reg ID SLOT LABEL ARG5 FLAG ...` takes the pad-action slot (`record+0x48`, 0 to `0x49`) and the localized label (`record+0x4c`, 0 to `0xe8` except `0xbc`) and refuses anything else, and the special id `0x265fb434`. `angle DEG` is written into the game's own record at `+0x50` (the selector's limit), after the registration and after every move, into the record found by its id in the list. `prompt gates` logs the selector's inputs read-only: controller `+0x54b8/+0x54bc`, the context and its list, the cooldown, and for each record of the mod's own its limit, the planar angle (heading `atan2(-fx,fy)` from `E+0xec/+0xf0`, read from `0x25e48d0`, not yet confirmed live), the height difference and the pad arbitration (step 10). `prompt project ID` calls `0x26ec300` on the record raised by 1 m after a check of the function's first bytes (`bool f(const double point[3], float limit, float* max)`; the third argument is optional and written as an f32). None of this has run live.

## Live results, third run: the gates (2026-12-02)

`prompt gates` with the record `reg 1 3 9 0 1` 1.65 m ahead at the feet (no tutorial on screen):

| Step (round 2, R1) | Read | Result |
|---|---|---|
| 1 controller `+0x54b8` | 1 | pass |
| 2 `+0x54bc` / context | 0; context `+0x37c` 0, `+0x5b8` bit 0x400000 clear | pass |
| 4 cooldown `+0xc24` | 0 | pass |
| 6 height | 0.054 m | pass |
| 7 angle (heading -90 deg, facing +x) | 0 deg against 45 | pass |
| 9 context list | `+0x37c` is 0: not needed | pass |
| 9 projection `0x26ec300(point + 1 m, 0.8, &max)` | **false, max untouched (-1)** at 1.65 m, 6.3 m and 10.3 m ahead, with the lab's ride hold on and off | **fail** |
| 10 arbitration, slot 3 | `D(3)+0`=0x24, `+5`=0: accepted | pass |

The projection never writes its output: its prerequisite (the local actor from `0x23c5060(*(image+0x7bc7568), image+0x4b1acb8)` and that actor's camera at `+0xd0`) is missing in this state, so no ordinary registration can be selected here. Whether the game's own registrations are only made where that actor exists (scripted scenes) is open. The route taken next is the direct HUD row (round 2, R3): the mod selects the body itself and adds the row after the game's producer.

## The direct row verb, live plan (2026-12-02)

`prompt row LABEL FUNCTION [body N RANGE]`, `prompt row off` and `prompt row dump` implement the direct-row route of R4
(debug-menu.md, "Interaction prompt"). Game-free coverage exists (`make -C mod promptlab-test`); none of it has run in a
game. The hook sits on the call at `0x27da09b` (bytes `48 8b 8b 20 04 00 00 e8 c0 73 ff ff` from `0x27da094`, checked
against the executable), through twelve `0xcc` padding bytes at `0x27da044`; the verb refuses and logs when any of those
bytes, the producer's first bytes or the six row helpers differ.

Order of ideas for the first run, each one command and one log read, no key pressed:

1. `prompt row dump` with the HUD idle and again beside a crate showing `Carry on Back`: the native row's token, action
   (`0x39`), label (`0x35`), descriptor source/function (`0xf1` Pickup) and `+0x28/+0x29` are the shape to compare with.
2. `prompt row 9 0xf3`: expect `PROMPT row on ...`, then `PROMPT row showing: row I` once and the `Transfer` row with the
   Action key on screen; `prompt row dump` shows the mod's row (marked `mine`, source byte = the producer's, descriptor 2 at
   source 7, function `0xffffffff`). If the log says `refused`, the reason names the gate (special mode, source 7, null device,
   not in play, eight rows in use); do not change the verb to get past it, read the value.
3. Beside a native prompt (the crate): the native row stays, the mod's row takes the next inactive index; leaving the crate
   removes only the native one. The producer count changes frame to frame, so the mod's index may move.
4. `prompt row 9 0xf3 body 0 4`: the row appears only inside 4 m and within 45 degrees of facing; turning away logs
   `stopped: the porter is not facing the body` once, turning back logs `showing` once.
5. `prompt row off`: `stopped: asked off`, no row left, native rows untouched.

Open (unchanged by this implementation): which thread runs the producer call, and whether the renderer reads the rows
after the producer on the same update; if the row flickers or never draws although `dump` shows it, the producer/renderer
order is the first thing to trace (step 1 of the HUD study's live plan).

## Live results, fourth run: the direct HUD row (2026-12-02)

`prompt row LABEL 0xf3` (Capital Knot distribution centre floor): the mod's row is added after the game's producer every
frame and **is drawn in the game's own action widget**, under or beside the game's rows (with `F Activate Terminal`,
later with the rest-mode rows `Massage Shoulders / Sleep / Stand Up` and `C Wake Up`). `prompt row dump` reads it as row 1
with the mod's token, internal action and label as asked, function `0xf3`, `+0x28=1`, `+0x29=1`. Switching the label
with `prompt row off` and `prompt row L 0xf3` works every time.

Every accepted label was drawn and read (232 pictures). Each one's text is the game's loaded English text; selected
ones for player-to-player actions:

| Label | Text | Label | Text |
|---|---|---|---|
| `0x01` | Carry on Back | `0x28` | Like |
| `0x08` | Activate Terminal | `0x29` | Pick Up |
| `0x09` | Open Cargo Menu (not "Transfer") | `0x7d` | Hug |
| `0x0a` | Deliver Materials | `0x9b` | Retrieve Cargo |
| `0x0f` / `0x10` | Carry in Right / Left Hand | `0xd3` | Carry Porter |
| `0x36` | Transfer from Hand to Back | `0xd4` / `0xd5` / `0xd6` | Offload Corpse / Mama / Chiral Artist |

No label reads "Hand Over" or "Give". With function `0xf3` the key glyph is a pictogram (an `A`-like icon), not a
keyboard key, while the game's own rows show `F` and `C`: this binding has no keyboard key in the current input source.
Next: the row's own text (UTF-16, for "Hand Over Cargo" and the player's name) and an `H` keycap glyph.

## Row text and keycap renderer

Static follow-up for contributors, 2026-12-02, build 13300582. The executable SHA-256 matches the HUD study.
No game client ran for this follow-up. The supplied fourth live result establishes the original row display;
custom text, H and multiline layout still need the checks below.

### Text elements and update order

`0x30304b0` stores the current action source at renderer logic `L+0x80`, then creates eight items from the native
item template. Let `I=L+0x228*i`, where `0<=i<8`; offsets below are relative to I, not the source row.

| Offset | Contents | Evidence |
|---|---|---|
| `+0xc8` | Item root element | Init `0x30304b0`, used by setup `0x3049850` |
| `+0xd0`, `+0xd8` | Normal/caution `HUDText*` | Init finds resource children `+0xe0/+0xe8`; setup sets both |
| `+0x100`, `+0x190` | First/second input helper, size `0x90` | Setup passes each to `0x30cace0` |
| `+0x108`, `+0x198` | First/second helper's `HUDImage*` (`helper+8`) | `0x30cae00` calls texture setter on it |
| `+0x238`, `+0x23c` | Cached source token and action | Setup copies source `+0/+4`; `0x30354a0` compares them |
| `+0x258` | Cached native label `WString` handle | Setup resolves localization and copies the result here |
| `+0x268` | Renderer item active byte | `0x3052e40` compares against source `+0x28` |

Renderer update `0x304ae20` calls `0x3052e40`, then `0x3052890`. The first walks the source indices in order,
compares active state and `0x30354a0`'s token/action/descriptors, and calls `0x3049850` when setup is needed.
Setup resolves nonzero source label `+8` through the localized resource table (resource `+0x20+8*label`), or source
`+0x38` when label is zero; `0x1debd70` returns its native string. It saves that string at `I+0x258` and calls
`0x3646c40` on both text elements. **High:** text is set during setup, not unconditionally every frame. The helper
updates later in `0x3052e40` do refresh glyph textures every frame (`0x30d2880` -> `0x30cae00`).

`0x191ca20(&handle, zeroTerminatedUTF16)` constructs a one-qword native `WString`. The allocation has refcount
`+0`, cached hash `+4`, code-unit length `+8`, UTF-16 data `+0x10`. `0x3646c40(HUDText*, &handle)` compares
against the element's `WString` at `+0x150`, assigns a reference if different, and updates layout. Its comparison
helper `0x191cc90` takes two arguments; the second is still in RDX although decompilation omits it at the call.
Release each temporary with `0x191cad0(&handle)` after the setter, as native name update `0x308fc40` does for its
own temporary string. Never put the UTF-16 buffer itself in a resource-pointer or WString field.

The implementation wraps action logic vtable slot 11 (`0x3e438a8+0x58`, original `0x304ae20`), calls the original,
and then sets only the item whose source token and cached token both equal `0x4f535201`. It uses fresh element
pointers on that renderer callback, requires current source `L+0x80==*(U+0x58)`, normal source/renderer mode and
exact `HUDText`/`HUDImage` vtables. Thus allocation, setting and release run on the native HUD callback's thread;
the actual OS thread number remains a live observation. There is no localized-lookup substitution or shared-resource
edit. Clearing text uses `I+0x258`, which the custom setters leave untouched. When the source index becomes a native
row, native setup replaces its text before the callback, and the token checks prevent a mod write.

### Raw keyboard glyph

The row descriptor's byte is the input-device source. `0x30cace0` saves it at helper `+0x3a`, the logical function
at `+0x3c` and style at `+0x40`. `0x30cae00` passes source/function to `0x328d8f0`, which resolves the function's
binding before `0x328eb00`. `0x328f9f0` may force keyboard source zero for certain native conditions. **High:**
this path does not interpret a row descriptor as a raw keyboard key; the raw binding tag is a different structure.

`0x328eb00(manager, binding, hold)` tests a u32 tag at binding `+0`. Tag 1 takes the raw keyboard table
(manager pointer `+0x10`, hash capacity `+0x1c`), hashes the byte at binding `+0xc` and compares it as `EKeyCode`.
Tag 2 uses a different integer-key table, tag 3 uses controller-family tables, tag 4 uses virtual-key-layout tables.
The tag is not a row-source value. Native `0x329a5b0` obtains this manager from `U+0x3c8`.

The implementation supplies binding `{1,0,0,0x6b}`, hold 0, to that checked lookup; Windows VK `0x48` is translated
explicitly to native H `0x6b`. The returned runtime icon entry's normal `UITexture*` is at `+0x18`, the same read
`0x328d8f0` makes for hold 0. It passes the texture to `0x363b5f0(HUDImage*, texture)` on the first owned glyph
after native update. The setter delegates to `0x3646da0`, which assigns the streaming reference and texture bounds;
this preserves the template's native style. No function binding or player setting changes. No texture pointer is
retained across callbacks. A missing manager, invalid bounded table, missing normal texture or wrong element type
refuses the override and reports why. The original bound glyph remains in that case. Native glyph refresh restores
it when the override stops. Unknown: whether the loaded keyboard table contains H in every gameplay state.

All six called/hooked targets (`0x304ae20`, `0x191ca20`, `0x191cad0`, `0x3646c40`, `0x328eb00`, `0x363b5f0`)
and the original vtable slot are pinned before installation, in addition to the producer and row-helper pins.
`prompt row elements` queues a read on this boundary and prints both text and glyph pointers for every row,
the source/cached tokens, current UTF-16 hex and thread id. It does not call text/image setters on native rows.

## Row text and keycap live plan

This plan is not executed evidence. Append the normal command stamp to each payload. The implementation is in
[promptlab.h](../mod/promptlab.h); command syntax is in [debug-menu.md](../docs/reference/debug-menu.md#interaction-prompt-prompt).

1. Beside an existing terminal/crate row, `prompt row elements` first, then `prompt row 9 0xf3` and
   `prompt row elements`. Expect a renderer callback, matching source/cached mod tokens at one index, two HUDText
   elements, and a first HUDImage. Record the callback thread; do not infer it from the producer's thread.
2. `prompt row text 00480061006e00640020004f00760065007200200043006100720067006f` requests “Hand Over Cargo”.
   `prompt row elements` must read that exact hex on both owned text elements. Compare every native row's text and
   glyph pointers/text with step 1. A screenshot establishes visible layout; a memory read establishes the string.
3. `prompt row key 0x48`. Require no appearance refusal; inspect the first image's streaming texture against the
   lookup result for binding `{1,0,0,0x6b}`. A screenshot must show H in the same style as the game's F/C keycaps.
   Do not press the advertised key: this verb adds no action dispatch. Unknown keys, including native code `0x6b`
   supplied in the VK position, must refuse. Missing H must report unavailable, with the original glyph preserved.
4. Append `000a0041006c00650078` to the action text for LF + “Alex”, then test a non-ASCII name and a valid
   surrogate pair. Read exact text units. Check whether the native template displays a second line or clips it;
   a separate details subtree remains unimplemented if the action template cannot show it.
5. Change text while the row remains active, leave it through several native updates and switch input devices.
   The override must survive glyph refresh. H remains a keyboard-only presentation; no controller binding is implied.
6. `prompt row text` restores the label string while retaining H. `prompt row off` removes only the mod's source
   row. Move to a native prompt that reuses the index; require its native text/glyph, then repeat with body gating,
   a full source, special mode, loading and a recreated source. Unload restores both checked hook sites.

Game-free tests exercise ownership, changed sources, inactive/reused items, string bounds, invalid UTF-16, key
translation, missing glyphs, restoration, callback inspection and each target pin. Mutants must fail. Live acceptance
is the visible native-style action text and H alongside untouched game rows, followed by clean removal; game-free
passes alone do not establish that acceptance.

## Live results, fifth run: the row's own text and the H keycap (2026-12-03)

`prompt row 9 0xf3; prompt row text <"Hand Over Cargo\nTo Alex">; prompt row key 0x48; prompt row elements`:
- **The text works**: the mod row reads "Hand Over Cargo" in the game's own font, colour and place, above the native
  `F Activate Terminal`; `prompt row elements` reads it back from both text elements of row 1 (token and cached token the
  mod's). Native rows keep their text.
- **The second line overlaps the next row**: the widget does not grow for an LF; "To Alex" is drawn over the row under it.
  A second line needs its own row (a second mod row), or a details element of its own.
- **H keycap refused**: "H normal keycap is not loaded". The loaded key-help resource holds keycaps for the bound keys
  only (F and C are drawn here). The glyph stays the function's pictogram.

## Keyboard lookup and two-row presentation

Static follow-up for contributors, build 13300582. This section corrects the raw-key lookup described above;
the fifth live result remains the observation of the earlier implementation. No game client runs for this work.
Implementation: [promptlab.h](../mod/promptlab.h), commands:
[debug-menu.md](../docs/reference/debug-menu.md#interaction-prompt-prompt).

### Keyboard binding and keycap ownership

**High confidence: the previous override queries the wrong table.** `0x328eb00` tag **1** is `EMouseButton`,
using manager `+0x10/+0x1c` and a byte key. Tag **2** is `EKeyCode`, using manager `+0x20/+0x2c` and a u32 key.
The dispatch jumps to `0x328edfe` for tag 1 and `0x328ed1e` for tag 2. RTTI and the resource updater establish
the types independently: `0x3294c60` matches the first table against `DSUIKeyHelpIconResource.MouseButtonIcons`
(`+0x20/+0x28` count/array, byte `MouseButton +0x20`), and the second against `KeyCodeIcons`
(`+0x30/+0x38` count/array, u32 `KeyCode +0x20`). The keyboard match is at `0x3294df1..0x3294e19`.
The earlier missing-H message proves that the mouse lookup supplied no texture; it does **not** establish whether
the keyboard table contained H in that frame. The native F/C rows use their own correct binding descriptors.

The bound-function path is:

| Boundary | Contract | Evidence |
|---|---|---|
| Pad slot to logical function | Slot/function pairs at `0x3d7f760`, e.g. slot 3 → `0xf3 Action` | Producer `0x27d1460`, described in R2/R3 |
| Row to glyph helper | Device source, logical function, style; not a raw key | `0x30cace0` stores helper `+0x3a/+0x3c/+0x40`; `0x30cae00` calls `0x328d8f0` |
| Current device/binding | `0x328f9f0` selects source; `0x2dd4170` obtains input system; `0x2dc77d0` selects its source block | Source zero is keyboard; blocks begin at input `+0x358` pointee `+0x10`, stride `0xe3c8` |
| Logical function to raw binding | Enabled bit at block `+8+4*(function/32)`; 16-byte descriptor at `+0x34+0x10*function` | `0x328d8f0` reads the current binding, so player remapping applies |
| Binding to icon entry | Tag 2, key in descriptor `+0xc`; integer-key hash table | `0x328eb00`, hash slots stride `0x18`, hash `+0`, key `+8`, runtime entry pointer `+0x10` |
| Resource to texture | `DSUIKeyCodeIconResource+0x28` → `DSUIInputIconResource`, normal/hold refs `+0x20/+0x28` | `0x3294c60` requests both via `0x328f470(...,9)`; runtime normal texture is entry `+0x18`, hold `+0x28` |
| Texture to row image | `0x363b5f0` on the owned `HUDImage*`, after native update | Keeps the template's image style and reference assignment |

`0x3292080` constructs runtime icon entries by scanning enabled functions `0..0x14a` for each of seven input
sources, then dispatching on each binding's tag. Thus the runtime tables contain **binding-derived entries**;
they are not a census of every entry in the resource's `KeyCodeIcons`. The updater requests streaming only for
those runtime entries. A tag-2 H entry need not exist if H is unbound in every scanned source.

The smallest safe implementation is the existing checked lookup with binding **`{2,0,0,0x6b}`**, hold zero.
`prompt row key 0x48` now uses that descriptor and bounds the keyboard table rather than the mouse table. It
retains the missing-texture refusal and the original bound glyph if lookup returns no normal texture. It logs
one bounded inventory of loaded normal keyboard textures per hook installation, naming native key codes and
letters. The inventory retries unreadable/not-ready tables; it retains no texture or resource pointers.

**Unbound H:** the resource can describe an H texture without a runtime H entry. Creating an extra native entry
would require two owned streaming handles, hash-table insertion and teardown synchronized with `0x3292080`'s
rebuild; that lifecycle is not established for a mod. `0x328f470` expects an initialized streaming handle and a
resource reference, not an arbitrary texture UUID. No generic keycap-frame-plus-letter contract was found in this
path: the resource supplies separate normal/hold textures. Neither alternative is implemented.

**Fallback binding ids:** no default H function id is established by the executable tables inspected here.
`0x2dc9240` obtains the input configuration resource through global `0x7c309a8`, walks its `+0x30/+0x38`
mapping array, and calls `0x2dc5bc0` to copy a source's mappings and remapping flags. Those resource values are not
the slot/function pairs at `0x3d7f760`. Guessing a function id from Windows VK H would repeat the domain error.
The corrected raw-key lookup is the chosen option; any binding-based fallback still needs the actual default
mapping resource and its rebindability flags. No player binding is changed.

### Action and details rows

`prompt row LABEL FUNCTION` starts action row **0**; `prompt row add LABEL FUNCTION` adds details row **1**.
There are at most two mod rows. Their source tokens are `0x4f535201` and `0x4f535202`; indexed text is
`prompt row text N UTF16HEX`. The old unindexed text command still names action row 0; an omitted payload restores
that row's native label. A new action command resets both rows and overrides. `prompt row off` removes both.

The pair uses the first two eligible source indices in ascending order: action first, details second. Only inactive
rows or rows holding either mod token are eligible. Both slots must be available before either is added; seven
native rows refuse the pair, leaving all native rows untouched. Each row has its own mapped internal action,
localized label and function. Both share the action row's play, input-source, special-mode, body, range and facing
guards. Changed producer occupancy can move the pair; leftover owned rows are cleared by token. The renderer
requires each source token to equal that item's cached token before setting that row's own text. A missing action
keycap does not prevent the details text from updating. The key override applies only to action row 0.

**Height:** `0x3049850` sets both native text elements, but neither its text setter calls nor the per-frame loop
`0x3052e40` adjusts neighbouring row spacing for line count. `0x30304b0` creates eight items from the template.
The supplied fifth result establishes that LF text overlaps another row. A safe grow-height contract is unknown;
this implementation uses two native item instances. Source order is deterministic; actual visual top-to-bottom
order and spacing remain live checks. A dedicated name/likes card belongs to the independent marker-detail subtree
(`DSUIMarkerHUDLogic`, HUD study P3), whose smallest outdoor-safe clone is still unknown.

### Two-row and keyboard live plan

Plan only. Append the normal command stamp to each payload; do not press the advertised key during this
presentation check.

```text
prompt row 9 0xf3
prompt row text 0 00480061006e00640020004f00760065007200200043006100720067006f
prompt row add 9 0xf3
prompt row text 1 0054006f00200041006c006500780020002d00200032002000630061007300650073
prompt row key 0x48
prompt row dump
prompt row elements
prompt row off
```

1. Beside native F/C prompts, record the one-time keyboard inventory. Compare tag-2 H (`0x6b`), F (`0x69`)
   and C (`0x66`) runtime entries and their normal textures; never infer keyboard contents from tag 1. Require H
   in the screenshot only when a normal H texture is available; otherwise require the explicit refusal and the
   original function glyph. If H is absent, preserve that result and inspect resource/default bindings before
   proposing streaming or a fallback function.
2. Read both distinct source/cached tokens and exact UTF-16 text from the two renderer items. Require the action
   before its details, no overlap, and unchanged native rows. A screenshot establishes visual order/spacing; the
   source indices alone do not. Repeat with a non-ASCII name and a surrogate pair, and change only details text.
3. Turn the native binding's input device/remapping and verify native glyph refresh still works. Raw H stays a
   keyboard-only presentation; no activation or controller binding is implied. Clear row 1 text, then row 0 text,
   and verify that each restores its own cached label independently.
4. Recreate the action with `body N RANGE`, add details again, and test near/far, facing/away, body disappearance,
   loading, special mode and a recreated action source. Both rows must hide/reappear together. With seven native
   rows, neither mod row may appear; with six, both may appear in the two free slots.
5. Off must remove both tokens. Let native rows reuse both indices and inspect their text/glyphs. Repeat the
   one-row/two-row transition without restarting; unload must restore both checked hook sites.

Game-free tests cover these ownership/capacity transitions, independent indexed text, partial-adder rollback,
keyboard tag/table selection, missing textures and the one-time inventory, with mutants. They do not establish
the loaded H asset or visual layout in the game.

## Live results, sixth run: two rows and the keyboard keycaps (2026-12-03)

`prompt row 9 0xf3; prompt row add 9 0xf3; prompt row text 0 "Hand Over Cargo"; prompt row text 1 "Alex · 3 cases"; prompt row key 0x48`
(Capital Knot distribution centre, keyboard):
- **Two rows draw**, in the game's style, over the native `F Activate Terminal`: the widget stacks upward, so the details
  row (logical 1) is above the action row ("Alex · 3 cases" / "Hand Over Cargo" / "Activate Terminal"). Reads as a
  heading over its action.
- **Loaded keyboard keycaps** (tag 2, logged once): EKeyCode 0x1 0x5 0x11 0x13-0x17 0x33 0x35 0x37 0x55 0x5b-0x5f and
  the letters A C D E F G I K Q R S T V W Y Z. **H (0x6b) is not loaded**, nor B J L M N O P U X: the game loads the
  keycaps of keys its own bindings use. `prompt row key 0x48` stays refused; both rows keep the function's pictogram.
- So an H keycap needs either the texture requested and owned by the mod (open: its ownership and teardown), or a
  hand-over key among the loaded letters.

## Unbound H keycap streaming

Engineering follow-up for contributors, 2026-12-03, build 13300582; **In development**. Static reading and game-free
implementation only. The executable hash was checked again and matches the hash in the HUD study. No game client
ran. This section supersedes the earlier statement that a missing binding-derived H entry must remain refused.

### Loading, rebinding and ownership

| Boundary | Static evidence | Confidence |
|---|---|---|
| Start-up | `0x30119a0` creates U, initializes key-help tables via `0x328fca0` -> `0x3293170`, then calls `0x300aed0` | High |
| Rebuild notification | `0x300aed0` walks U's three service arrays, including count/data `+0x370/+0x378`, calling slot 2; `0x2ffba40` adds the key-help manager to this array | High |
| Key-help rebuild | Manager vtable `0x3e9edf0`, slot 2 -> `0x3290eb0`: clears ready byte `+0xf8`, then tail-calls `0x3292080` | High |
| Binding/config changes | `0x2dcb990` and `0x2dcf1d0` rebuild the seven mapping sources (`0x2dc9240`, `0x2dce240`, `0x2dc4150`) and notify U through `0x300aed0` | High |
| Device selection | `0x3009120` calls `0x3294c60`, then determines the keyboard/controller family through `0x32939c0`/`0x328e6e0`; all seven sources were scanned when building entries | High |
| Texture pump | U `+0x3c0` is `TextureLoader`; `0x3009120` calls `0x3295c20`, which locks its handle list and calls `0x32959b0` for each handle | High |

The config-application callers establish that a newly bound key enters the next table rebuild. The exact options
menu event that commits a changed key was not traced to its UI widget; its timing remains a live check. Input
source changes select among bindings; they do not require adding a mod binding. A display/resolution change also
reaches the rebuild notifier through `0x30102d0`.

`0x3292080` clears the existing manager tables first, then scans enabled functions in all seven sources. Its tag-2
branch constructs a 0x30-byte runtime entry with `0x3288ed0` and inserts it into the keyboard hash table. There is
no isolated, demonstrated “add key to this manager” call: insertion is inline, with duplicate detection and table
resizing. Calling the complete rebuild cannot add an unbound key. Editing a binding to reach it changes player
settings; inserting a mod entry would couple mod ownership to the game's rebuild/free loop. Those versions of
preference 1 are rejected.

The reusable constructor **is** isolated. It copies the 16-byte binding, initializes two 16-byte pairs at runtime
entry `+0x10/+0x20`, and allocates a 0x48-byte handle for each. Each handle has its own reference indirection and
registers in `TextureLoader`'s list at `+0x10/+0x18` (count/data), protected by its SRW lock at `+0x20`.
Normal pair: handle `+0x10`, cached `UITexture* +0x18`. Hold pair: handle `+0x20`, texture `+0x28`.
The mod supplies stable, separate storage for this entry; it never inserts it into a native table.

### Resource references and streaming

`0x30004b0` obtains the key-help resource through `0x3006410`: the already resolved menu resource is `*(U+0x388)`,
whose `+0x328` is reflected `DSUIMenuResource.KeyHelpIconResource`. The mod reads this existing chain; it does not
invoke the getter's lazy menu-resource acquisition. Exact vtables are:

- `DSUIKeyHelpIconResource`: `0x3e9d108`, keyboard count/data `+0x30/+0x38`.
- `DSUIKeyCodeIconResource`: `0x3e9c410`, `EKeyCode +0x20`, input-icon pointer `+0x28`.
- `DSUIInputIconResource`: `0x3e9c2c8`, normal/hold object references `+0x20/+0x28`.

The resource list and the streamed keyboard hash table are distinct. `0x3294c60` searches the resource list for
each bound keyboard key and streams the matching references; it does not enumerate every resource into the hash
table. **Unknown:** whether the packed resource list contains H in the tested installation, or the complete
keyboard, and the concrete archive path/UUID of that H texture. Neither a missing runtime H nor reflected types
establishes that asset's presence. The implementation checks for exactly one H resource at runtime and refuses if
it is missing. It copies no packed data and guesses no path or UUID.

Preference 2 uses that object reference with the game's own streaming machinery. `0x3297040(entry,inputIcon)` is
the isolated two-texture updater: for each nonempty reference it calls `0x328f470(handle,&reference,9)` and saves
the result. Its operations match the keyboard updater's inline loop. `0x328f470` compares the reference UUID with
handle `+0x18/+0x20`, assigns through `0x1ddb460` when changed, and marks flags `+0x40` with bits 1/2 (`0x6`).
Repeated polls against the same reference do not construct entries or re-register handles.

The global pump `0x32959b0` performs the stream request, retains the reference/texture and clears loading bit
`0x4` when ready. `0x328fad0` returns a placeholder while dirty bit `0x2` is set or the stream is unresolved.
Therefore the mod requires both bits `0x6` clear **and** a nonzero normal texture before applying it. A nonzero
pointer alone is insufficient. The image setter `0x363b5f0` -> `0x3646da0` assigns the image's own streaming
reference through the game's resource service, preserving the template's keycap style and bounds.

Native teardown `0x328c0f0` destroys each table entry's pairs in reverse order via `0x3289c40`, then frees the
entry. Pair destructor `0x3289c40` zeroes its cached texture and invokes `0x328c7a0`/`0x32888f0`: cancels/releases
the request, removes its handle from the locked TextureLoader list, releases the reference and texture, destroys
helper state, and frees the handle. The mod calls this destructor on its own hold pair, then its own normal pair.
It never calls the native entry free function, because its entry storage belongs to the mod. `TextureLoader`'s
own destructor `0x328b6a0` frees its list storage; it does not assume ownership of all registered handle objects.
This is why the mod explicitly destroys its pairs on unload instead of leaving them for the game.

### Implementation boundaries

`prompt row key 0x48` first tries the existing checked tag-2 lookup. Only a missing normal H on a matching owned
row's checked HUDImage invokes the extra-resource path. The mod bounds the resource list to 512 entries, checks
all three resource types, rejects duplicate H entries, validates both texture-reference indirections/UUID reads,
and requires a nonempty normal reference. A missing hold reference is valid. No resource, binding or native table
entry is written or freed. Preference 3, frame-plus-font composition, is unnecessary with this object-reference
route and is not implemented.

The native constructor runs once per owned-entry lifetime. Subsequent callbacks poll the same entry. Lifecycle
identity comprises world, U, TextureLoader and key-help resource; replacement releases the two owned streams
before another request. Off, leaving play, or resetting the row clears ownership on the next renderer callback.
Module unload serializes against the mod's renderer work and destroys remaining pairs after restoring the hooks.
The game's original producer/setup/glyph refresh restores native rows and image references. No element pointer
is saved across callbacks. The existing byte pins remain, with 16-byte pins added for constructor `0x3288ed0`,
updater `0x3297040` and pair destructor `0x3289c40` before hook installation.

Logs identify `requested` with resource/handle addresses, `loaded` with the normal texture address, `applied`,
and each changed refusal. `released` identifies both owned handles on callback cleanup. `prompt row keycaps`
requests another bounded native-table inventory at the renderer boundary; an independently streamed H does not
appear in that table. A rebind that makes native H available can satisfy the original lookup; an existing extra
entry stays owned until off or a lifecycle change, then releases normally.

### H keycap streaming live plan

Plan only; no game clients ran for this follow-up. Append the normal command stamp. Keep H as the hand-over key;
these verbs remain presentation-only and do not need a key press.

1. Beside native F/C prompts, run `prompt row keycaps`, then create the two rows and their text as in the preceding
   plan. Run `prompt row key 0x48`. Require exactly one `H keycap requested` with two handle addresses, followed
   by `loaded` and `applied`. If refused, preserve the exact reason. If H is absent from the resource list, stop:
   the asset-presence question is unresolved, and this path cannot establish an H glyph.
2. Read the normal handle's flags `+0x40`: both `0x6` bits must be clear. Compare the logged loaded texture with
   the action image's resolved streaming reference at `HUDImage+0x158` (use the game's reference resolver when
   inspecting it). Read both source/cached mod tokens. The screenshot must show the genuine H keycap beside
   “Hand Over Cargo”, in the same frame/font style and size as native F/C, with the separate details row above
   it. Native rows/text/glyphs must remain unchanged. A placeholder or the function's pictogram fails acceptance.
3. Repeat `prompt row keycaps`. H should remain absent if it is still unbound: this proves no native-table
   insertion. Read TextureLoader's count/data at `+0x10/+0x18` and require each logged owned handle exactly once.
   Leave the row through many updates; require no additional request/handle pair and no increasing list count.
4. `prompt row off`, let the next renderer callback run, and require `released` for the two handles. Verify both
   addresses are absent from the loader list, count returns to its controlled baseline, and a native row reusing
   each source index has native text/glyphs. Repeat on/off cycles and unload/reload, including unloading while a
   stream is pending. After unload verify the original producer call/vtable slot and neither owned handle in the
   loader list; re-enable after reload and require one new pair. Do not infer a leak merely from cached asset RAM.
5. With a row active, use scripted in-game options input to bind an otherwise unused native action to H, apply,
   and return. Require the rebuild chain above, a native H in `prompt row keycaps`, and unaffected mod H display.
   Rebind that action away, apply, and return: native H may disappear, but the mod's separate stream must still
   work. Off must remove its two handles independently of the rebuilt native entries. Restore the original
   binding. Repeat a keyboard/controller switch; it must not construct additional pairs in an unchanged lifetime.
6. Repeat leaving play/loading, a recreated HUD/resource, wrong mode, full native row capacity, body loss and
   reused source indices. The mod must not apply a texture to another row or retain old elements; after a world
   change any new request belongs to the new lifecycle and uses fresh resource reads.

Game-free oracles cover the resource chain, type/count/reference refusals, pending-placeholder rejection,
one-entry polling, lookup preference, ownership, reverse/idempotent release, world/service replacement and an
on-demand inventory. Each new protection has a mutant in the existing parallel promptlab runner. These checks
cannot establish H asset presence, visible style, actual options-menu timing or native streaming leak freedom.

## Live results, seventh run: the H keycap draws (2026-12-03)

- **H streamed and drawn**: `prompt row key 0x48` logged `H keycap requested` (resource and two owned handles), `loaded`
  (normal texture) and `applied`. The packed key-help resource does hold H. The action row's glyph is the game's own
  keycap style with H, matching the native F beside it.
- **Row `+0x29` is a caution flag, not "available"**: with `0x3046810(A,i,1)` (every earlier run) the game draws a red
  warning triangle over the keycap and dims the row: what the label sweep took for a pictogram. The game's own
  `Activate Terminal` row has `+0x29=0`. The mod now writes 0: both rows draw bright, without the triangle.
- The details row shows the keycap of its descriptor's function (`0xf3` is F on keyboard). A heading row needs no
  keycap: next, the details row without a glyph.
- Not yet run from the streaming live plan: off/release, reload and options-menu rebind leak checks.

Result picture, 2560x1440, cropped:

```
 [F]  Alex  ·  3 cases
 [H]  Hand Over Cargo
 (F)  Activate Terminal     <- the game's own row
```

## Per-row glyph visibility

Engineering follow-up for contributors, 2026-12-03, build 13300582; **In development**. Static research and game-free
implementation only. The executable SHA-256 was checked again:
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`, matching the HUD study. No game client ran.
The seventh live result above supplies the H/style/caution observations; this follow-up does not repeat them.

### Native opacity path

Preference 1 has a usable image-local opacity path. No transparent texture is needed or selected.
Let `I=L+0x228*i`, as in the renderer study. Both `*(I+0x108)` and `*(I+0x198)` must be `HUDImage*`, exact vtable
`0x3f1bcf0`. Their own opacity can be zero without hiding their parent or changing any text position.

| Boundary | Static evidence | Confidence |
|---|---|---|
| Descriptor sentinel | `0x30cace0` returns immediately for source 7 or function `0xffffffff`; `0x30cae00` also skips its texture refresh. Neither clears the previous texture or hides that image. Reset `0x30ccff0` resets helper timers/state, without clearing the image or descriptor. A sentinel alone can retain a reused item's glyph. | High |
| Descriptor style | `0x30cace0` handles style 1 as hold presentation and style 2 through an animator; no no-glyph style is established. `0x3049850` also uses descriptor 2 presence to choose root layout. Changing descriptors is unnecessary for an image-only mask. | High for the observed branches |
| Visibility setter | `0x37028c0(element, visible, duration)` changes local visibility `+0x70`, propagates parent visibility `+0x71` into children, and calls the fade helper. Its tree-wide side effects are unnecessary here. | High |
| Fade helper | `0x3701b80(element, visible, float duration)` writes opacity `f32 +0xa8` and fade rate `f32 +0xac`. For duration 0, visible false writes both zero; visible true writes opacity 1 and rate 0. Windows x64 arguments are RCX, DL, XMM2. | High |
| Image draw | `HUDImage::vfunc_12`, `0x363b610`, multiplies color alpha (`+0x8c`) by `+0xa0` and fade opacity `+0xa8` in the ordinary, tiled and secondary-texture draw paths before submitting geometry. A zero fade opacity suppresses the complete texture, including its keycap frame. | High |
| Scale is separate | `0x3702340` writes `+0xa4` and invalidates geometry; its callers include `DSUIHUDElementScaleAnimation`. It is not the opacity setter. The glyph mask never calls it or changes geometry. | High |
| Refresh ordering | `0x304ae20` calls `0x3052e40`, which runs both helpers through `0x30d2880` -> `0x30cae00`, and then `0x3052890`. Setup and animators can change presentation; the mod applies zero opacity after the complete original update, alongside its text/H overrides. | High for call order |

The implementation calls the pinned fade helper with `(image,0,0.0f)` on both checked images. It leaves the
source descriptors, image texture references, parent visibility, text elements and layout fields untouched.
The heading therefore retains the native text column; it does not collapse the glyph column or insert a replacement.
Visible acceptance still needs the screenshot below.

### Restoration and ownership

`prompt row glyph N off|on` names logical row 0 (action) or 1 (details). `prompt row add` defaults details to off;
new action requests reset both overrides. Each mask requires a current ordinary source, both matching source/cached
tokens, source and renderer active bytes, exact image types, readable finite opacity/rate, and image pointers exclusive
to that renderer row. It refuses a missing sibling, shared image or unreadable sibling inventory before hiding either.
The helper's first 16 bytes join all existing renderer/stream/producer pins before hook installation.

Before hiding, the mod saves each image's exact opacity and fade rate, item attachment, resource pointer and UUID.
Before the next original renderer update it restores only still-attached images with matching logic/image types,
resource and UUID, and only if both opacity/rate remain the zero pair the mod wrote. A native writer's changed values
are preserved. Replaced or destroyed images are discarded without a write. A writable-memory refusal retains the
snapshot for retry and refuses another mask until restoration succeeds. A partial hide rolls back its earlier writes.
At most four snapshots exist, for the two images of each of two logical rows; no native table entry is changed.

This restore-before-update / hide-after-update sequence prevents zero opacity from leaking into native reuse,
source/mode changes or native animations. It also avoids guessing that `on` should force opacity 1: native fades and
an already hidden second glyph recover their original values. `on`, `prompt row off`, leaving play and unload stop
reapplying the mask. Unload restores remaining attached images while serialized against the renderer callback and
returns its cleanup reports to the runtime log. Native texture refresh supplies the function glyph again; a requested
H override still applies to action row 0 when that row's glyph is on. H streaming and all earlier pins remain intact.

`PROMPT row glyph N off applied`, `on applied` and changed refusals report transitions once. `prompt row elements`
now includes both images' `+0xa8` values. Game-free tests cover independent row toggles, repeated refresh, both images,
exact fade restoration, native reuse, type/resource/UUID replacement, shared-image refusal, partial failure and retry;
mutants exercise each new protection. They cannot establish the final visible result or game-thread teardown timing.

### Glyph visibility live plan

Plan only; no game clients ran for this follow-up. Append the normal command stamp; no advertised key press is needed.

1. Beside a native terminal/crate prompt, create action row 0 with “Hand Over Cargo”, request H with
   `prompt row key 0x48`, add details row 1 and set “Alex · 3 cases”. Details hide their glyph by default.
   Read matching source/cached tokens and exact text with `prompt row elements`; require zero opacity on both
   details images. The screenshot must show the heading above the action, with **nothing** in its glyph column
   (no F, keycap frame, triangle or placeholder), and both text starts aligned in the native text column.
   The action row must still show the game's H keycap. Native F/C prompts must keep their glyphs and text.
2. `prompt row glyph 1 on`: require one applied report and the details function's native F glyph, with unchanged
   text alignment and the action's H. `prompt row glyph 1 off`: require no heading glyph again. Leave it through
   many refreshes and switch input devices; the heading must stay empty and action H must stay a keyboard keycap.
3. Toggle row 0 off/on independently, then repeat on/off with body selection, range/facing loss, loading, special
   mode, source recreation and native occupancy that moves both row indices. Inspect both glyph opacities and native
   rows after each reuse. A refusal must preserve the native image; do not substitute a guessed texture or pointer.
4. `prompt row off` and unload while hidden: require restored-opacity cleanup reports, both source tokens removed
   by the normal producer/removal path, and native rows reusing both indices with their normal glyphs. Verify original
   producer-call/vtable bytes after unload, then reload and repeat. Complete the earlier H stream release/rebind checks
   separately; this game-free work supplies no new evidence for them.

## Live results, eighth run: the heading row without a glyph (2026-12-03)

- **Glyph hidden**: `prompt row add` now hides the details row's two HUDImage glyphs through their own fade opacity
  (`0x3701b80(image, 0, 0.0f)`). The log says `glyph 1 off refused: matching active source/cached mod row not ready`
  for the first frame after the add (the renderer has not cached the new row yet), then `glyph 1 off applied`.
  The screenshot shows the heading text with no keycap and nothing in its place, aligned with the other rows' text;
  the action row keeps H and the game's own row keeps its F:

```
      Alex  ·  3 cases
 [H]  Hand Over Cargo
 (F)  Activate Terminal     <- the game's own row
```

- **Off leaves nothing behind**: `prompt row off` logged `H keycap released` (both owned handles), `glyph 1 on applied:
  native opacity restored` and `stopped: asked off`. `prompt row elements` afterwards: every row's first image back at
  opacity 1.000 (the second image is 0.000 on every row, natively). `prompt row keycaps`: the game's own keyboard table
  is unchanged and still has no H.
- **Again after off**: the rows came back on the same game, and H was requested, loaded and applied again with new handles.
- **Reload**: `dskit`'s hot reload swaps only the separate feature module; promptlab lives in the main module, so a
  feature reload leaves the rows showing and is not an unload test. The game's ending terminates the process, so the
  module's unload cleanup (`rowShutdown`) does not run there and nothing needs releasing; a mid-process unload of the
  main module is not a supported path today.
- Not yet run: the options-menu rebind check.

## Product hand-over prompt live plan

Plan for contributors, 2026-12-03; no game client ran for the product integration. `hudrow` is the shared native
presentation module; `handprompt` publishes `Desk::selection` as the next H action. Use two copies with the same
build, `group_handover` and `handover_prompt` on, keyboard/mouse and ordinary cargo outside an order.

1. A holds a case and walks within 4 m of B. A's screenshot must show B's name as the heading (no glyph) over the
   native H keycap and **Hand Over Cargo**, alongside unchanged native prompts. Read both mod tokens, exact text
   and heading glyph opacity at the renderer items; `mod_status.handover_prompt.showing` must be true.
2. A presses H through `pad.script`. Once the offer is open, A's screenshot must show **Offered to B / Take Back**;
   B's must show **From A / Take Cargo** with H. Compare the chosen offer with the Desk/server state. No withdrawal
   prompt should appear while the offer is still being sent.
3. B presses H through `pad.script`. Both pairs disappear as that offer is accepted and completed. Read A's load,
   B's cargo records and the server's hand-over: the case leaves A once and appears for B once (at B's feet on the
   current cargo path). Record screenshots, but assert cargo movement from records rather than screenshots alone.
4. Repeat A's offer with A taking it back. Test beyond 4 m, no eligible cargo, controller input, H routed to carrying
   a player or loading a vehicle, a disabled prompt, loading/world replacement and a full native row list. Require
   no misleading pair, no changed native text/glyph, and a changed-reason log plus the 60 s reminder on refusal.
   Off must release the owned H streams, restore heading opacity and restore the hook sites.

The options-menu rebind check from the earlier streaming plan remains separate. Game-free checks cannot establish
the integrated prompt's screenshots, visual timing or actual cargo movement.
