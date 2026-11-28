# Photo mode with others

Other players' bodies while the game's Photo Mode is open. Engineering reference. Paths are relative to the repository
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

Logs `PHOTO mode on: freezing N other bodies` and `PHOTO mode off: resuming other bodies (grace 3000 ms)`;
`mod_status` reports `photo_mode` (`paused`, `grace`, `pauses`, `frozen`, `kept_pause`, `kept_grace`).

Game-free checks: `photo_mode_test.cpp` (9 `PHOTOMODE_*` mutants), `double_test.cpp` (`GRACE` mutant),
`others_test.cpp`, and `test_death_photo_group.py` through the real `openstrand-server` (with mutant `fake-photo-hides.so`).
Static findings and the live verification checklist are in `game_offsets.md` ("Other players' death animation and
Photo Mode").
