# Native interaction prompts: the HUD side (second study)

Engineering reference for OpenStrand contributors, a second independent static study beside
[interaction-prompt-re.md](interaction-prompt-re.md) (the script action-icon list and use locations); this one goes
deeper into the HUD widgets, custom text and the details card: the native prompt systems and possible ways to put their widgets
over another player's body. Build 13300582, static research dated 2026-12-02. Implementation status: **Planned**.

Since then: [the keyboard lookup and two-row study](interaction-prompt-re.md#keyboard-lookup-and-two-row-presentation)
corrects the raw lookup to binding tag 2 (`EKeyCode`; tag 1 is mouse), traces binding-derived texture loading, and
implements separate action/details rows. Its [live plan](interaction-prompt-re.md#two-row-and-keyboard-live-plan)
checks both rows and the corrected H lookup. This study's positioned/detail subtree proposals remain plans.

**Verdict:** the native action HUD has a usable insertion boundary, but inserting an ordinary row alone does not
anchor it over a body. The cheapest complete candidate is a mod-owned instance of the game's positioned prompt
subtree, using the game's text, glyph and animation helpers, with selection and hand-over handled by the mod.
First prove a stock action row, then prove the positioned subtree outside the private room. Neither is verified live.
Adding `UseLocationComponent` is a more invasive alternative, not an established terminal-prompt recipe.

The important correction to the premise is that there is no demonstrated universal interactable component. Terminal
and structure selection has its own construction-record scan. Body bags are cargo. `DSInteractionComponent` is
environment interaction, not the component that supplies cargo action prompts.

- [Evidence and confidence](#evidence-and-confidence)
- [P1: Producers, selection and drawing](#p1-producers-selection-and-drawing)
- [P2: Prompt data](#p2-prompt-data)
- [P3: Routes over a body](#p3-routes-over-a-body)
- [P4: Activation and keys](#p4-activation-and-keys)
- [P5: Live plan](#p5-live-plan)
- [Remaining unknowns](#remaining-unknowns)

## Evidence and confidence

All addresses are hexadecimal RVAs in `ds.exe`, image base `0x140000000`. The executable read for disassembly hashes
to `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b` (86,479,872 bytes).
Method: reflected types, handlers, fields and enums; static callers, references and vtables; decompiled function
bodies; targeted instruction checks. No game client ran and no function was called in a game.

**High** means reflected data or a direct read/store/call in the executable. **Medium** means a meaning or connection
inferred from those operations. **Low** means a proposed integration that needs a live check. `Unknown` marks an
unresolved question, not evidence that something is impossible. Function signatures below are inferred Windows x64
signatures; verify register and stack arguments before calling, especially where decompilation omits arguments.

The earlier cargo investigation's H4/H4b distinction is corroborated by reflection: `DSInteractionComponentResource`
(`0x4bab5f0`) has `Targets: EnvironmentInteractionTargets +0x20`. It supplies no `MsgUse`/`MsgGetUsability` handlers.
The component census of a particular live cargo entity is earlier evidence, not a check repeated here.

## P1: Producers, selection and drawing

### Native action HUD

Let `U = *(image+0x7c00128)`, `A = *(U+0x58)`, and `Q = *(U+0x60)`. `0x30125a0` gets U.
`0x2ffba40` constructs A with `0x3020660` (name `ActionIconHUD`, size `0x228`) and Q with `0x307f0c0`
(name `LocatedActionIconHUD`, size `0x3a8`). These are source-state objects, not the rendering logic instances.

| Boundary | RVA/layout | Decisive evidence | Confidence |
|---|---|---|---|
| General action source | `A+0x20`, eight rows, stride `0x40` | `0x3020660` constructs eight; `0x302cf90(A,i)` returns `A+0x20+0x40*i` | High |
| General producer | `0x27d1460` | Inserts at `0x27d1d51`; clears unused rows at `0x27d1e76` | High |
| Add/replace one row | `0x30495b0(A,i,header)` | `0x30495c6: cmp edx,8`; `0x30495d7: shl rbx,6`; `0x304963d` sets active byte | High |
| Reset/remove | `0x302baf0(A)` / `0x302fe70(A,i)` | Zero rows and restore input descriptor sentinels | High |
| General renderer | Type `0x4cd1dd0`, vtable `0x3e438a8` | Init `0x30304b0`; update `0x304ae20`; item setup `0x3049850` | High |
| Positioned source | `Q+0x20`, 16 records, stride `0x38` | `0x307f0c0` constructs 16; reset `0x2797470` loops through `0x30870b0` | High |
| Positioned renderer | Type `0x4cf0420`, vtable `0x3e53ab0` | Init `0x308adb0`; update `0x3094160`; item update `0x3099e70` | High |
| World projection | `0x329dd60`, then `0x3701e40` | `0x3099e70` projects record doubles `+0x10/+0x18/+0x20` and positions its root | High |

`0x30495b0` copies a `0x24`-byte header, not an entire `0x40`-byte row. It refuses source mode `A+0x220 != 0`.
Its index comparison is signed and does not reject negative indices: a mod must validate `0 <= i < 8` itself.
`DSUIActionIconHUDLogic` is the general renderer; `DSUILocatedActionIconHUDLogic` is the positioned renderer.
The ordinary producer rebuilds the presentation each update; registering a row once is insufficient. Append after
`0x27d1460` and before the renderer reads it, preserving real rows and refusing when all eight are occupied.
The adder does not grow the list or reserve a slot for the mod.

For the positioned renderer, init stores source pointer Q in logic `+0x80`. Each runtime item begins at logic
`+0x90+0x158*i`, with its source-record pointer at item `+0xf8`. `0x3094172` selects the first item,
`0x3094179` sets count 16, `0x3094188` calls its updater and `0x309418d` advances `0x158` bytes.
There is no established public-style adder for these records. Producers `0x27615f0`, `0x2763820`, `0x2764aa0`
and `0x27672c0` reset and fill them in place; the private-room locator/resource and action branches identify their
context. **Medium:** this is the private-room positioned action system. Its existence does not prove that a terminal
uses it or that its HUD group is enabled outdoors.

**Thread:** the renderer runs through native HUD logic update slot 11. Selection also runs in player/pad-operator
update code. The exact runtime thread IDs, job ordering and whether these particular producers and consumers always
share a thread are **unknown** without a trace. Use the HUD callback itself for widget changes and a published mod
snapshot for body data, following [hudmarkers.h](../mod/hudmarkers.h). Its marker-sort hook is a different list;
adding marker records there will not add action prompts. Do not assume the mod's game-thread tick owns these arrays.

### Target selection

| Family | Game-side data and selector | What is established | Confidence |
|---|---|---|---|
| Terminal/structure, ladder/anchor candidates | Construction scan `0x2ca7fe0` | Range, angle, optional ray, sorted output | High scan; medium prompt mapping |
| General use location | Component `0x4afe350`, runtime `0x4e6d420` | Registered location and conditions | High |
| Cargo/body pick-up | Cargo records and body bags | Carryable people are cargo objects | High representation; selector unknown |
| Vehicle get-in | Catalog `RideOn=5`, `RideOff=6` | Native labels available | High catalog; selector unknown |
| Rest/hold | Catalog `TakeABreak=0x2a`, `TakeASleep=0x2d` | Native labels and hold progress | High renderer; medium full path |

Construction scan `0x2ca7fe0` is called at `0x2824b31` and `0x2824f57`. Its config type is
`DSConstructionPointManagerConfig` (`0x4c391d0`). Generic component resource type is `0x4afe290`.
For body bags, see [carrying another player](../mod/game_offsets.md#carrying-another-player).
The rest catalog also includes `ToStand=0x37`.

Construction selector details:

- Manager `+0x70` holds its config. `+0x1c4` is `ActionIconDistance`, `+0x1c8` is
  `TerminalActionIconDistance`, `+0x1cc` is `GrayOutActionIconDistance`. At `0x2ca80e0..0x2ca80e8` the scan
  loads/maxes the first two. At `0x2ca81c4` it selects the terminal distance for applicable construction kinds.
  Loaded distances are **unknown**; do not substitute a guessed metre value.
- It compares squared distance to squared selected range, using construction interaction position
  `+0x468/+0x470/+0x478`. It wraps an azimuth difference and compares its magnitude against the caller's angle
  (`0x2ca8372..0x2ca83b3`). This uses the supplied transform, not a proven screen-centre ray for every action.
- The optional occlusion branch ignores relevant entity/attachment colliders, casts via `0x1c20ce0`, and accepts
  no hit before inserting in distance order. It is conditional on a caller flag, not an unconditional LOS rule.
  The native normal terminal-to-`InteractTerminal` row connection still needs an execution trace.

Generic use-location details:

- Component vtable `0x3d041c0`; init `0x2354750` calls `0x23f5b00` to create/register the location, storing it at
  component `+0x50`. The manager is `*(image+0x7bc8af8)`. Location `+0x60` is resource, `+0x68` entity.
- Resource `0x4b25010` supplies `Bounds +0x20`, priority `+0x40`, player/AI enable `+0x48/+0x49`, conditions
  `+0x50`, use time `+0x64`, visibility override `+0x68`, angle `+0x6c`, height range `+0x74`, HUD enable `+0x7c`.
  Runtime cached cosine at resource `+0x70` is read by `0x23d3600`.
- `UseLocationResourceGame` (`0x4e6d360`) adds spherical `+0xa0`, in-front `+0xa1`, LOS `+0xa2`, input
  `UseFunction +0xb0`. Eligibility `0x362c8e0` handles these extra gates, then `0x23d3600` handles the base gates.
  `0x362d320` implements the front-facing dot/cosine test; `0x362c8e0` calls `0x1c20ce0` for requested LOS.
- Component usability `0x2353110` evaluates resource condition array `+0x38` via condition vslot `+0x68`;
  `DisableAfterUse +0x21` and component used byte `+0xb0` also gate it. These gates do not establish that the
  supported game's terminal or each cargo item owns such a component.

## P2: Prompt data

### General action row

Offsets here are relative to `R = A+0x20+0x40*i`, not A or a rendering item.

| Offset | Meaning and evidence | Confidence |
|---|---|---|
| `+0x00` u32 | Identity/token used to compare row reuse (`0x30354a0`, `0x30495b0`) | High |
| `+0x04` u32 | Action/pad-action identity; producer takes it from an action state | High for data flow; medium for name |
| `+0x08` u32 | `EDSUIActionLocalizedId`; resolved through HUD localized resource (`0x3049850`) | High |
| `+0x0c`, `+0x18` | Two input descriptors, each `0x0c` bytes: source byte, function u32 at `+4`, style u32 at `+8` | High |
| `+0x24` f32 | Hold progress, clamped 0..1 by `0x3046870` | High |
| `+0x28` u8 | Active, set by adder; cleared by row removal | High |
| `+0x29/+0x2a/+0x2b` u8 | Availability/presentation, executed and feedback state; setters `0x3046810/30/50` | High for operations; medium for labels |
| `+0x30` pointer | Special-mode completion object, not a proven C callback | High for storage; medium for purpose |
| `+0x38` pointer | `LocalizedTextResource` fallback when localized id is zero (`0x3049850`) | High |

Renderer `0x3049850` creates normal and caution action text, and first/second icon helpers.
It passes both input descriptors to `0x30cace0`. That helper accepts a function id and a style; style 1 enables the
hold presentation, style 2 selects another animation path. **Unknown:** every style's enum name and semantics.
The fixed capacity is eight rows across the HUD, not eight guaranteed actions for each target. Multiple actions
are representable as multiple rows, with two glyphs per row; grouping several rows under one body is mod policy.

The positioned source is smaller: source byte `+0`, logical function `+4`, localized id `+8`, world doubles
`+0x10/+0x18/+0x20`, progress `+0x28`, flags `+0x30`. Its updater directly tests bits `1` (display), `2`
(availability), `4` (expanded action), `8` (text/alternate state), `0x20` (hold) and `0x40` (execution feedback).
These names are **medium**; the tests are **high**. Text updater `0x309ddb0` resolves the localized id through
`0x30555d0`. The alternate `+8` flag path uses the logic resource's `ConstructionText +0xf8`.

### Glyphs, text, icons and details

| Requirement | Mechanism | Confidence |
|---|---|---|
| Bound key/controller glyph | `0x30cace0` -> `0x30cae00` -> `0x328d8f0`; resolves logical input through current binding/device tables | High |
| Controller family/layout | `0x328eb00`, `0x328e6e0`; virtual icon resource has QWERTY, AZERTY and pad TypeA..E variants | High |
| Tap/hold look | `DSUIInputIconResource` `0x4d7f3a0`: normal `+0x20`, hold `+0x28`; native hold animator and progress | High |
| Localized action text | `DSUIActionIconHUDLocalizedResource` `0x4cd1570`; id-indexed resource pointers; `0x30555d0` resolves them | High |
| Custom UTF-16 | Native string constructor `0x191ca20`, text setter `0x3646c40`, release `0x191cad0` | High for helpers; low for proposed prompt ownership |
| Action illustration | Generic `UseLocationResource.ActionIconTexture +0x80`; action HUD also has first/second/plus/new-icon elements | High for fields; unknown for arbitrary per-row illustration |
| Player title/details | Separate marker detail subtree; no title/name/likes fields in the action header above | High for layouts; medium for intended separation |

`EDSUIActionLocalizedId` descriptor `0x4cc6a68` includes `InteractTerminal=8`, `Carry=0x12`, `UsrLocation=0x23`,
`SendLike=0x28`, `PickMama=0xd1`, `PickArtist=0xd2`, `PickPorter=0xd3`. These are text/presentation choices,
not resource UUIDs, callbacks or proof of actor compatibility. Native terminal input is a logical function, not
the literal character F: the actual glyph follows the player's current binding.

The reflected generic binding `UseLocationPromptUIDataBinding` (`0x4b1cfa0`, size `0x18`) holds
`PromptMessage +8` and `DisplayName +0x10`, both localized-resource pointers. `0x23d3960` allocates it from
resource `DisplayText +0x88`; game override `0x362cc80` asks the entity with `MsgGetUseLocationPrompt`
(`0x4b0a620`). It is a different contract from a naked UTF-16 pointer.

To supply arbitrary text, use the native string/text helpers on an owned widget, or identify the correct managed
localized-resource construction path. Do not put UTF-16 in a `LocalizedTextResource*` field. A direct text setter on
a stock item needs to run after native text updates, and its cache must notice nickname/action changes.

## P3: Routes over a body

Ranking estimates engineering cost and state risk, not measured runtime cost. All integrations below are **low
confidence until live**, while their primitives have the confidence stated above.

| Rank/route | Cost | Risk and prerequisite |
|---|---|---|
| 1: (b) Native HUD source/widget | Low for one ordinary row; medium for a positioned, mod-owned subtree | Preserve native rows; prove outdoor visibility and ownership; publish target state to the HUD callback |
| 2: (c) Clone native detail presentation | Medium after a positioned action works | Own a subtree and supply mod values; do not borrow an occupied detail slot or invent an online identity |
| 3: (a) Attach a resource-backed use location | High | Component lifecycle, registration, entity messages, collision selection, actions, removal and body recreation |

**(b), direct rows:** `0x30495b0` is the cheapest native-style display proof. It cannot by itself meet the requirement
“over that body”: the ordinary row has no world position. For the final placement, test the located source or create
an owned subtree from its template, using the same creation/projection/glyph/text routines. That remains the game's
widget/resource/style, not a mod-drawn overlay. The 16 existing located slots are shared and their outdoor gating is
unknown; a cloned instance avoids assigning a mod record to a slot the private-room producer may reset.

Native positioned init `0x308adb0` calls `0x36fb8b0(parent, template)` (`0x308ae2e`) and `0x36fec70` to find
children. Resource `DSUILocatedActionIconHUDLogicResource` (`0x4cf04e0`) has template `+0x88`, located root
`+0x90`, action root `+0x98`, icon root `+0xa8`, text `+0xb0`, hold animator `+0xb8`. Acquire the initialized
logic/resource on its own callback. Copying the raw runtime item bytes would copy owned pointers and is not a
construction method. Reuse its factory and helper initialization instead.

**(a), resource candidates:** no loaded resource UUID/path or safe attach/remove recipe for the body was established.
The executable gives class schemas and consumers, not a catalog of instantiated resource assets.

| Candidate | Relevant RVA/data | Suitability |
|---|---|---|
| Generic use location with no game action | `UseLocationComponentResource 0x4afe290`, `UseLocationResourceGame 0x4e6d360` | Closest contract for a custom reversible interaction; custom display/action interception still needed |
| NPC usable object | `DSAIUsableComponentResource 0x4c232e0`, use-component resource at `+0x30` | Lead for discovery; no established talk or cargo-offer resource UUID |
| Body rescue/carry | `DSDBBAlivePorterComponentResource 0x4c4cb80`; `PickPorter=0xd3` | Visually relevant, but actual game pick-up expects cargo/body-bag semantics |
| Hand cargo to NPC/prepper | Native delivery/hand-over menu family | No reusable world-prompt resource established; menu names alone do not provide one |
| Like a structure | `SendLike=0x28`, native marker/like target state | Good text/glyph reference; unsuitable as a fake persistent structure on a Sam |

If testing (a), construct private resource instances, keep use/claim actions empty, attach through the game's component
lifecycle, and register/unregister the location. Never edit the shared Sam resource or append an uninitialized pointer
to entity `+0x98`. `OwnBody`/`Double` recreates and removes bodies, so ownership must follow the body, not only a
player id. Native body-bag pickup is not a substitute for [carryplayer.h](../mod/carryplayer.h).

**(c), details:** the existing structure/player presentation is `DSUIMarkerHUDLogic` (type `0x4cf0800`, vtable
`0x3e53b50`), independent of the action HUD. Its 16 detail items start at logic `+0x13080`, stride `0x490`.
Init `0x308b1f0` uses `DSUIMarkerHUDLogicMarkerDetailResource` (`0x4cf0980`, stored at logic `+0x1a368`).
Relevant resource fields are name root/text `+0x138/+0x140`, online name `+0x148`, and other detail branches'
name/likes text `+0x248/+0x2b0/+0x2c0`. Choose a coherent subtree rather than mixing children from different branches.

Native detail filling copies an owner identity to item `+0x390` (`0x309813d..0x3098144`). Name update `0x308fc40`
calls `0x328f000` at `0x308fdf9`, which resolves names through `0x34ad870`, then sets text via `0x3646c40`.
**High:** this path expects a native identity, not the mod's nickname. **Medium:** clone the relevant resource subtree,
set mod name/likes/distance with the UTF-16 helpers, and project it beside the action widget. **Unknown:** the exact
smallest subtree and all layout/animation dependencies that can be used outdoors. Full map/Bridges-ID menu invocation
is unnecessary and would change the current screen.

## P4: Activation and keys

| Route | Activation boundary | Confidence |
|---|---|---|
| Generic use location | `0x23da2d0` sends `MsgUsedEntity` to user, then `MsgUse` to target entity | High |
| Component's use | Handler thunk `0x2363c30` -> `0x2359b40` | High |
| Ordinary HUD-only row | Consumes presentation/executed state supplied by gameplay; does not itself install a mod callback | High |
| Special HUD source mode | `0x304a5e0` stores input/text/completion object; `0x3034e10` completes it via `0x2992f30` | High for calls; unknown completion-object ABI |
| Registered action info | Export `0x26e6fb0` -> `0x26e9ae0`; selected in `0x27f3430` | High for path; unknown safe custom activation contract |

At `0x23da33d` the sender loads `MsgUse` vtable `0x3d065c8`; `0x23da358` dispatches through `0x235c990`.
Message fields: user `+0x10`, location `+0x18`, flags `+0x20`, handled byte `+0x21` (**high**, sender/handler).
`0x2359b59..0x2359b67` compares message location against component `+0x50`. On a match it executes
resource `UseAction +0x48` on the target and `UseActionOnUser +0x50` on the user through `0x234a6c0`, marks
the message handled for those actions and sets component `+0xb0` used. Claim actions are separate resource fields
`+0x58/+0x60/+0x68`.

For a custom component route, intercept only the mod's exact entity/location and queue the mod action; suppress
the original use actions for that location. Setting the handled byte alone is not proven to cancel every other
handler or precondition side effect. A global `MsgUse` replacement would interfere with normal interactions.

For a display-only route, keep activation in the existing [handover.h](../mod/handover.h) and
[carryplayer.h](../mod/carryplayer.h) dispatch. Publish the selected player key and action generation with the widget;
on a press recheck distance, facing, body lifetime and eligibility. Render and activate the same selected player.

**H is possible as mod input; automatic native H binding is not established.** Three numeric domains must stay apart:

| Domain | Example | Meaning |
|---|---|---|
| Mod/Windows virtual key | `0x48` | H used by the existing hand-over/carry code |
| Native `EKeyCode` (`0x458ed78`) | `107` / `0x6b` | H in the game's raw-key icon resource |
| Native logical functions | `EDSFunction 0x4c67330`; `EDeviceFunction 0x4e3aed0` | Bindable game actions; not virtual keys |

Generic `UseFunction` is `EDeviceFunction` (`Use=0x10`, `DsAction=0x71` are existing values), while DS action glyph
resolution consumes the game's logical-function tables. There is no demonstrated “register new H action” API.
Do not pass `0x48` to a logical-function parameter and expect H.

`DSUIKeyHelpIconResource` (`0x4d7e120`) has `KeyCodeIcons +0x30`, virtual icons `+0x50`; each
`DSUIKeyCodeIconResource` (`0x4d7f5e0`) has `KeyCode +0x20`, icon resource `+0x28`. Thus a native H keycap is
a concrete resource lookup candidate; whether a loaded table contains H is **unknown**. `0x328eb00` also has a raw
key descriptor lookup branch. An owned glyph helper can use that resource while the mod reads H. This needs a
separate controller binding policy; H has no inherent controller equivalent. Reusing an existing logical interact
action gives automatic remapping/controller glyphs but must consume that input for the selected body to avoid
also executing a nearby game interaction.

The special source mode is not a harmless shortcut: `0x304a5e0` first clears all eight rows, sets `A+0x220=1`
at `0x304a636`, stores completion at `A+0x50` and localized text at `A+0x58`. Its callback is a native object,
not an established mod function pointer. Likewise, registered action info is a persistent `0x70`-byte list at
`DSPlayerSystem+0x206a0` count / `+0x206a8` data, keyed by u32 id; unregister `0x26ead80` removes by id.
Its selector checks height/facing and invokes hashed gameplay notifications through `0x284a7d0`. This is not the
same list as either HUD source, and does not establish `MsgUse` delivery to a body.

## P5: Live plan

This is a plan, not executed evidence. Command payloads below use the repository's existing test-command files,
as described in [testing.md](../docs/contributing/testing.md). `STAMP` means the current command stamp.
New verbs are proposed additions to the hot-reloadable test module, not commands that exist today. All widget
mutation must run at the native HUD boundary identified by the trace; no desktop input is needed.

| Step | Existing command or minimal new verb | Decisive result |
|---|---|---|
| 1 | Existing `puppet.cargo`: `watch image+0x27d1460 1 x 10 64 STAMP`, then `watchreport STAMP`, `watch off STAMP` | Records producer thread, caller and pad-operator pointer while facing a terminal |
| 2 | New `prompt.inspect STAMP` | Read U/A/Q, logic/resource pointers, both source arrays, text IDs, glyph descriptors, UI gate state and current thread; no writes |
| 3 | New `prompt.row ID STAMP`, then `prompt.off STAMP` | Append one unused general row after producer, using stock `Carry=0x12` or `SendLike=0x28`; preserve all real rows |
| 4 | New `prompt.located BODY ID STAMP`, then `prompt.off STAMP` | Construct one owned native located subtree at that body's head; show, move and remove outdoors |
| 5 | New `prompt.text BODY UTF16_HEX STAMP` | Native text setter displays custom action/name, including a non-ASCII name; no resource-pointer forgery |
| 6 | New `prompt.key BODY VK STAMP`; existing `pad.script`: `tap H`, then `key H 1200` | Native H keycap, mod press/hold state and exactly one action on the selected player |
| 7 | New `prompt.details BODY LIKES STAMP` | Owned native details subtree shows supplied name/likes and computed distance |
| 8 | New `prompt.use BODY RESOURCE STAMP` / `prompt.use off STAMP` | Only if route (b) fails: lifecycle-correct use component, traced MsgUse, no native side effect |

Minimal verb contracts:

- `prompt.inspect` reads only, validates vtables and counts, and reports unavailable pointers as unknown. Capture
  terminal, ladder/anchor, vehicle, body bag and rest cases separately; correlate the selected object to source rows.
  Add an execution watch on `0x3094160` and compare its thread with the producer and game-thread callback.
- `prompt.row` takes a catalog id, finds an inactive slot after the normal producer and inserts a stable mod token
  with one valid logical input descriptor. Refuse a full list or special mode. Never write a negative index.
  It proves renderer use, not final body placement. Query row state and its native runtime element afterward.
- `prompt.located` takes a body index as `targetinfo` numbers it and an action id. It owns the new subtree and all
  helper state, leaves original slots alone, and records projected coordinates and visibility from native elements.
  If the source HUD group is disabled outdoors, find the loaded template and attach an independently owned instance
  under an active gameplay HUD parent. An ordinary screen-corner prompt does not satisfy this step.
- `prompt.text` accepts a bounded UTF-16 hex sequence, validates code units, constructs/releases a native UI string
  and sets only owned text elements. `prompt.key` accepts a Windows VK, explicitly translates H to native key code
  `0x6b` for resource lookup and retains the existing mod action dispatch. Unknown glyphs/bindings refuse display.
- `prompt.off` removes only owned rows/subtrees, releases references at the correct boundary, invalidates selection
  and leaves native interaction usable. A world/load generation mismatch drops cached pointers without dereferencing
  old objects. Removal must also work when a body hides, disconnects or is recreated.
- `prompt.use` takes an inspected, live resource identity, never a guessed executable RVA as a resource instance.
  Clone before editing, disable native actions, log exact entity/location/message identity, unregister before removal.

After step 4, add the mod selector over currently drawn bodies: nearest eligible target within the hand-over/carry
reach, within a measured camera cone, with occlusion checked. Start with a proposed 3 m reach and 15-degree half-cone;
these are experiment inputs, not discovered game constants. A nearer body outside the cone must lose to an eligible
one inside; a wall must hide the action; target loss must clear it before activation.

Use scripted input to test facing/away, near/far, a wall, two bodies, competing terminal actions, keyboard remapping,
controller changes, tap/hold, repeated presses, loading and removal. Assert selected player/action identity and native
widget state from memory, and assert the resulting hand-over/carry state. For the writer, keep a mutant that omits
per-frame insertion; for targeting, keep a mutant that ignores facing/LOS. Neither should pass. Stop after the first
complete route works; resource attachment is a fallback, not a prerequisite to testing native presentation.

## Remaining unknowns

- Exact runtime thread/job ordering, outdoor availability of the located template, and lifetime of its loaded assets.
- Complete terminal-to-action-row execution chain, individual ladder/anchor, vehicle and body-pickup selectors, and
  the loaded distance/angle settings. The shared renderer and candidate selection routines are identified separately.
- A packaged NPC talk/cargo-offer resource UUID suitable for cloning, and a proven safe dynamic attach/remove ABI.
- The loaded native H icon entry, a new logical input registration API, and the desired controller binding for hand-over.
- The smallest reusable player detail subtree and all of its animation/layout dependencies.

These gaps are the acceptance gates in P5. This record establishes static boundaries and candidate integrations;
it does not claim that a prompt over an OpenStrand body already works.
