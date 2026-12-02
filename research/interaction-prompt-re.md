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
| `+0x29` | Available/enabled |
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
