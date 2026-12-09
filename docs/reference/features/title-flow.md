# Title flow

Test copies and players can reach a named save without menu input, skip the boot logos, and the lab can wake a private room. Engineering reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). The
server side: [server-api.md](../server-api.md#world-events) (no event kind). Status: In development, see [STATUS.md](../../../STATUS.md).
The title load 0x142624A70, the boot-logo skip (splash page update) and WakeupPrivateRoomStateById 0x1433CA730 come from Stranded Together (TrollTaylor/stranded-together@937adbe, `native/mod/quickstart.cpp`, `title_wait.cpp`, `room_together.cpp`), re-made. Credited in [CREDITS.md](../../../CREDITS.md).

Configuration: `auto_load` ("TYPE INDEX", empty off; paced like `auto_continue`), `skip_logos` (off; needs `game_thread`). Lab verbs: `titleload TYPE INDEX`, `roomwake ID`.

## What it does

`auto_load` calls the game's title load with the application object `[image+0x7BE6330]` every 2 s from 5 s after start until the porter is in the world. `skip_logos` patches the splash page's update (vtable 0x3E94988 slot 14): in its first update (state 0, next 1, no settings-reset dialog) it does the game's own skip (SetFocus 0x141B4E7D0, PageFinished 0x141B1EB60) once. `roomwake ID` calls 0x1433CA730 (sets the room record's wake bit and starts its flow); from the open world it does not load the room (that needs the area change).

## Not yet

None of the three has run in a game from this mod. The flashback-movie skip is not written.

## Live checks

A test copy with `auto_load` `0 0` and `skip_logos` true: the log shows `TITLE boot-logo skip installed`, no logos, `TITLE auto_load: asked`, and the world. Then `roomwake` with a known private room id and read the log and the game state.

## Tests

`mod/storysmall_test.cpp` (spec parse, splash decision; `make -C mod storysmall-test` with mutants), `mod/labverbs_test.cpp`, `mod/unit.cpp` (config keys).
