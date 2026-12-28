# Watching another player

Watching another player's delivery through a camera the mod pushes. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `spectate`.

A watch is started from the group menu's **Players** page (**Watch them**, for a player near you) or, without the menu, from the
[player list](roster.md). While it runs the overlay shows **Stop watching** with **Esc** at the top (the game's caption where it cannot draw).

Built and tested without a game; the first version (free camera) ran live once and the game overrode it; the camera-stack route has not run live. `"spectate": true` opts into watching another nearby player's delivery
in group play (requires `others`, `relay`, `game_thread` and `puppet_probe`). No new wire kinds are added:
it follows players already shown by the relay and `otherBodies`.

The game shows the top camera of the local player's camera stack. A live run of the first version (2026-11-22) showed
that writing the porter's own camera does not hold: its third-person component writes it again every frame. The watch
therefore pushes a camera of its own (`game_offsets.md`, "Pushing a camera for the watched player"):

- **Camera stack route (`StackApi`, `PushedCamera`):** when a watch starts the mod finds the local `Player`, reads its
  camera stack (`Player + 0xe8` count, `+0xf0` weak entries), copies the resource of a camera on it that is a plain
  `CameraEntity` below the top, with no parent entity and without the `ThirdPersonPlayerCameraComponent` (never the
porter's camera: a copy of it crashed the game live, its components need the porter as parent), creates one
  camera from it through the same signature-checked creator the shown bodies use, at the follow pose, and pushes it on
  top with the game's ActivateCamera (`0x23c3070`, blend 0). Nobody else moves that camera; the mod writes it 4.5 m
  behind and above the watched body every tick and frame. Every stop path (Esc, the player leaving range, their body
  removed, private room, a local event, a world change, the game's own camera pushed over it, the camera driven by the
  game, a write failure, shutdown) pops exactly that camera with DeactivateCamera (`0x23c4b30`): the stack is read again
  first, and the pop happens only while the player is still a local player, the stack holds the camera and it is still
  the mod's entity (class, resource reference, mode byte 0). A camera of the game is never popped, and the mod never
  holds two. The entity is then removed (queued on the game thread only; a shutdown elsewhere pops and leaves the
  entity to the game). A push that does not leave the camera on top is undone at once.
- **Camera sources, in order:** a plain camera on the stack below the top (none in play so far), then the camera
  resource the game keeps in its system assets (`GameLibSystemAssets` `+0xc8`, which the game itself turns into an
  unparented camera; live it is the flyover camera's resource with no component resources, making a
  `FlyoverCameraEntity` that only the mod moves), accepted only when its component resources hold no third-person one
  (a flyover resource only with none). The camera made must be a
  `CameraEntity` with mode 0, no parent and no third-person component.
- **Live:** the stack route works: the pushed `FlyoverCameraEntity` sat on top (stack depth 2), followed 4.5 m
  behind the watched body with no override, and the stop popped it once and restored the porter's camera and input.
  The smoke's scripted Esc reached the game there (the pad script's keys go to the game through `mod_pad` as raw input,
  past the `WH_GETMESSAGE` hold-back), opened the pause menu, the others code hid every body for that event and the
  watch stopped as "target body about to be removed"; the menu then refused the next watch. Since then the pad
  script's keys, mouse and pad buttons are held back from the game too while a watch runs (`ScriptedHold`), and a key
  still down when the watch ends stays away from the game until released; the mod still reads them (Esc ends the
  watch). A remade body of the watched player (a new live, visible entity) is followed instead of ending the watch
  (status `retargets`).
- **A refused push ends the watch:** when the stack route refuses (`push_refusal`, in play today "no plain camera to
  copy"), the watch ends at once before any game call: input goes back, the porter's camera is never written, the
  notice says the game keeps its own camera, and `cameraOverridden()` is set, so the roster's watch shows the map
  marker for that player. Only when the native stack API is unavailable (pinned code differs, or the fake world) does
  the old free-follow write on the porter's camera run; the game overrides it and the detection below stops it.

- **Entry points:** `Runtime::spectateWatch(uint64_t relayId, const std::string& name)` / `spectateStop()` for the
  player list (`group_roster`) watch action, and the stamped lab command file `puppet.spectate` beside `mod.json`:
  - `spectate <relay id> <stamp>` — start watching that nearby player (1..15 digits, never self or absent)
  - `spectate stop <stamp>`, `spectate 0 <stamp>`, `stop <stamp>` or `esc <stamp>` — return camera to own porter
  - `orbit <dx> <dy> <stamp>` — apply relative orbit deltas (clamped to ±2000)
- **With the player list:** while `group_roster` watches a nearby player (O held, `[` or `]`), the free camera follows
  them and their HUD marker is left out; letting go of O or Esc ends both. A far player (from the map list), one the
  controller refuses, or one for whom the game kept its own camera over the free one (`cameraOverridden`) stays on the
  HUD marker for the rest of that watch (`roster::watchView`, unit-tested with mutant `ROSTER_VIEW`). While the camera
  watches, the list's own keys are read directly so holding O keeps it; the other features' keys stay held back.
- **Camera placement (`spectate.h`):** locates the unique `CameraEntity` direct child of the local porter (vtable
  `0x3d198e8`, parent back-link `+0x70 == porter`), saves its resting `WorldTransform`, and writes a right-handed Z-up
  follow transform (4.5 m behind and above `feet + (0, 0, 1.45)`, pitch clamped to `[-0.35, 1.15]` rad) every game-thread
  tick and frame (`mod_game_thread_frame`) via signature-checked `Entity_ExportedSetWorldTransform` (`0x2361ea0`).
  While active, `body_hide_metres` does not hide the watched player's body.
- **Local porter freeze and Esc return:** a `WH_GETMESSAGE` hook holds back keyboard and mouse button-downs/moves from
  the game (all key-up and mouse button-up messages pass through so held inputs release cleanly), extracts mouse deltas
  for orbiting and `Esc` to exit, and suppresses mod hotkeys (`modKey`) while spectating. Pressing `Esc` immediately
  restores the saved camera transform and gives input back. (XInput gamepad suppression is not hooked in `mod.dll`.)
- **Never left on a removed body:** `beforeRemove` releases and restores the camera **before** `otherBodies->drive`
  removes a leaving body; spectating also ends and restores immediately on target hidden/stale/body-changed, local game
  event/cutscene/menu/death/caught/chat, camera identity loss, or shutdown. On a world reload (porter entity changed),
  input is released without writing to the old camera address.

- **The game's camera wins (free fallback, and kept on the stack route):** the game shows the top camera of the player's camera stack and builds the view from that
  camera's own transform, and the porter's `ThirdPersonPlayerCameraComponent` writes that transform during its update
  (`game_offsets.md`, "How the game picks the camera it shows"). Whether it does so after the mod's write on every
  frame is not known before a live run, so each tick the mod reads the camera back; when the game moved it away from
  the mod's last write on 10 ticks running (half a second), spectating stops with `last_reason` "camera driven by the
  game", input goes back to the player, and `Runtime::spectateCameraOverridden()` tells the roster to fall back to its
  map marker.

Status JSON reports `spectate` (`on`, `ready`, `active`, `input_held`, `target`, `target_body`, `target_name`, `writes`,
`starts`, `stops`, `refusals`, `camera_overridden`, `last_reason`) and, for the camera stack: `stack_ready` (the native
stack API passed its checks), `route` (`stack`, `free` or empty when idle), `pushed` (a camera of the mod's is held),
`camera` (the camera entity in use: the pushed one on the stack route), `stack_depth` and `stack_top` (the stack as last
read on the game thread), `pushes`, `pops`, `pop_skipped` (stops where the camera was no longer there to pop) and
`push_refusal`, and `retargets` (the watched player's body remade and followed).

Game-free checks: `spectate_test.cpp` (fake memory camera discovery/verification, geometry, pitch clamp, finite guard,
command parser, full controller lifecycle, target switching preserving original saved camera, pre-removal, body change,
local gate, world reload, the game overriding the camera; the stack read, the component lookup, the plain-camera choice, and
the push/pop bookkeeping: pushed once and only when on top, popped exactly once on every stop path, never a camera of the
game, nothing popped once the camera went with the world) with 35 mutants (`SPECTATE_*`), config mutant `CONFIG_SPECTATE` in `unit.cpp`, and
`test_spectate_group.py` through the real `openstrand-server` broadcast relay (asserting fake-memory `CameraEntity` writes,
following, orbiting, Esc restore, body-removal fallback, game-event fallback, and key hold-back) with two mutant builds
(`fake-spectate-gone.so`, `fake-spectate-keys.so`).
