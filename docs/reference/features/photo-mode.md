# Photo mode with others

Other players' bodies while the game's Photo Mode or pause menu is open. Engineering reference. Paths are relative to the repository
root; a file name without a folder is in `mod/`. Configuration keys: [configuration.md](../configuration.md). Status:
[STATUS.md](../../../STATUS.md); evidence: [docs/verification/mod.md](../../verification/mod.md).

Built and tested without a game; not run live. While the game's Photo Mode page (`EDSUIMenuPageId::PhotoModeMenu`,
slot 16; `mod/ui.h`) is open outside loading, cutscenes, or the private room, `mod/photo_mode.h` (`Guard`) keeps
existing other players' bodies posed and intact:

- Freezes existing other bodies (`Want::freeze = true`) so `Double::drive()` does not write moving targets into a
  paused `FixedPositionMover` (which would otherwise fail `atTarget` and permanently yield the body).
- Keeps shown bodies, gear copies, carried case meshes, vehicles, and carts intact even if `IsStoppingGameEvent`
  returns true during Photo Mode, and suppresses `ds::PrivateRoom` on local presence.
- Holds the last valid local world position for relay `HELLO` if `PoseReader` flickers unavailable while paused,
  preventing relay timeouts or `LEAVE` churn.
- Grants `ResumeGraceMs = 3000` ms on exit: sets `Double::resumeGrace(true)` so resumed bodies do not false-yield on
  the first ticks back, and holds frozen bodies and their gear until fresh presence arrives.

The pause menu is treated the same way (`pausedOnly` in `mod/photo_mode.cpp`): `PauseMenu` or `SystemPause` set, and none
of Loading, AreaChanging, FastTravel, WaitCloseLoadingScreen, a cutscene state, KnotSpace, PrivateRoom, GameOver or
PlayerDied. The game's stopping-event test is true then, but the world only stands still, so bodies, gear, tags and
stacks stay (frozen), no rebuild delay follows, and the paused game keeps sending its last valid position so the others
keep showing it standing (it used to be hidden there for about two seconds). A pause with any of those other states is a
real event and removes the bodies as before. Switching windows pauses the game you leave, so it counts. Not covered, as
the flags are unknown (`game_offsets.md`, "which bit the map ... set"): the map screen and terminal or cargo menus, which
may still hide bodies. Partner-mode's own body (`TwinMode::Own`) is unchanged and still leaves for any event.
Log line `PAUSE menu open: freezing N other bodies`.

Logs `PHOTO mode on: freezing N other bodies` and `PHOTO mode off: resuming other bodies (grace 3000 ms)`;
`mod_status` reports `photo_mode` (`paused`, `grace`, `pauses`, `frozen`, `kept_pause`, `kept_grace`).

Game-free checks: `photo_mode_test.cpp` (11 mutants, `PAUSE_FLAG` and `PAUSE_CUTSCENE` for the pause menu), `double_test.cpp` (`GRACE` mutant),
`others_test.cpp`, and `test_death_photo_group.py` through the real `openstrand-server` (with mutants `fake-photo-hides.so`, `fake-pause-flag.so`, `fake-pause-cutscene.so`; property `pause_menu`).
Static findings and the live verification checklist are in `game_offsets.md` ("Other players' death animation and
Photo Mode").
