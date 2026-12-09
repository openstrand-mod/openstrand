# Setting match

Players in one story with different difficulty see an order play differently; each game says its difficulty and warns when the group differs. Nobody is refused and nothing is changed. Engineering reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). The
server side: [server-api.md](../server-api.md#world-events) (kind `setting`). Status: In development, see [STATUS.md](../../../STATUS.md).
The idea and the difficulty read come from Stranded Together (TrollTaylor/stranded-together@937adbe, `native/mod/settings_match.cpp`), re-made as a warning for many players. Credited in [CREDITS.md](../../../CREDITS.md).

Configuration: `setting_match` (on; needs the notice token).

## What it does

Every 5 s the difficulty is read from memory as the game's getter 0x142E1EF10 gives it (forced value at `[0x147BF83C0]+0x614/+0x615`, else the profile byte 6; 0..4, else 2) and said (`setting`, key 1) when it changes and every 60 s. A difference with another player is logged once per change (`SETTINGS ...`).

## Not yet

The read has not been run in a game. Only difficulty (setting 1) exists; other ids are accepted by the server up to 15.

## Live checks

Two games on different difficulty: each logs `SETTINGS setting 1 differs in the group (here N): NAME=M` within 10 s and plays on. Same difficulty: no line.

## Tests

`mod/storysmall_test.cpp` (book, warning once per change, bad events), `world/story_events_test.cpp`.
