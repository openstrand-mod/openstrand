# Player colours

A colour per player on names, chat and pings. Engineering reference. Paths are relative to the repository root; a file
name without a folder is in `mod/`. The server side: [Player colours (I5, game-free
foundation)](../../../world/README.md#player-colours-i5-game-free-foundation) in `world/README.md`. Configuration
keys: [configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

`player_colours:true` opts into palette 1 from the server (`colours.h/.cpp`). It
requires group broadcast play, `game_thread`, `online_server` and `strand_token`.
A background reader asks GET `coop/colours` every five seconds and resolves
colours by the full relay id, never by nickname or a hash. An unknown player or
older server leaves native styling in place. A refused token clears the roster.
Each change of the roster is written to the mod log as one line, ids in order:
`COLOURS 2 players: 7=blue 9=teal`.

The palette has eight distinct RGB colours with a measured contrast ratio of at
least 3:1 against both black and white. Tests cover contrast, malformed rosters,
64-bit ids, live tag changes, chat/ping sender spans and nearby-player list spans.
Tag `Api::tint`, notice `Api::showColoured`, and dialogue `Request::tints` carry
colour separately from text, with no invented game markup. The native adapters
currently leave these optional controls unimplemented: **tags, chat names,
ping notices and player lists still draw in their native style in the game**.
This is a foundation for I5, not a completed visible colour feature. The
launcher's selection is stored on the server, but needs the native drawing work
to become visible. Map/HUD icon tint also remains unknown; their bytes and
resources are unchanged (see `game_offsets.md`, "Player colour rendering limits").

The launcher writes `player_colours` into every group config that has a notice token
(`launcher/core.cpp`; launcher mutant `GROUP_NO_COLOURS`).

Game-free checks: `make -j2 colours-test` includes seven rendering/lookup/log mutants;
the configuration runner includes `CONFIG_PLAYER_COLOURS`. `test_colours_group.py` runs two
fake-world games through the real `coop-world` relay and server: Ann chooses teal in her
notice-token request, Bob is automatic and gets orange by join order; both games hold the same
roster, each mod log says `COLOURS 2 players: 1=teal 2=orange` once, and each ping line in the
other's info log reaches the notice adapter in its sender's colour (only those lines); the mutant
build `fake-colours-lookup.so` (every player looked up as the roster's first) fails it. Built and tested
without a game; not run live. What a live run can check now: with
`player_colours:true` on two clients, both logs carry the same `COLOURS` line
for the same players; after one player picks another colour in the launcher and
joins again, and after a server restart, both logs show it. Visible colours need
native tint setters first (the leads: the info-log add's colour byte, whose
index-to-colour table is unknown; see `game_offsets.md`).
