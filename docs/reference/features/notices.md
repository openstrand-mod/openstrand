# Session notices

Lines the mod adds to the game's info log. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Retired on 2026-12-07: the `notices` key (the two-player session lines "<name> joined your session.", "<name> left the
session.", "No partner yet ...", "<name> is away" and the like notice) belonged to the direct link and is accepted and
ignored. What stays is the way the mod puts a line into the info log; other features use it (the lines of
[Strand notices](strand-notices.md), the group signals, the group's order and cargo lines, the route lines).

The mod adds a finished text to the info-log queue with the game's own add function (0x3084d10), under the lock
the game takes, stamped with the UI clock, looking like the game's plain messages; it uses no table item and saves
nothing. The HUD object is found through the UI owner global and checked by its vtable on every call
(`game_offsets.md`, "Info log"). Log lines start with `NOTICE`. `puppet.ride` "notice" shows one test line without
the config. Tests: `notice_test.cpp`.
