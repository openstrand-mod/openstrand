# Go to another player

Travel to another player through the server page. Engineering reference. Paths are relative to the repository root; a
file name without a folder is in `mod/`. The server side: [Travel to another
player](../server-api.md#chat-map-pins-travel-board-colours-and-statistics). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

`"travel":true` adds **Go to them** to a player on the group menu's **Players** page, and, without the menu, **Go to player** to the first P server page. It requires group play,
`server_info`, `puppet_probe`, `game_thread`, the game provider, a broadcast relay and the
player's `strand_token` for `online_server`. Both players enable it. The launcher's group
config turns it on whenever it has a notice token (`launcher/README.md`); the server's rule
decides. While the server says travel is off (or it does not use player keys) the mod asks
once every ten seconds instead of once a second. The server must use player keys and
explicitly allow `travel=everyone` or `travel=friends` (mutual friends). Every preset
starts at `travel=nobody`. See [the server rules](../server-api.md#chat-map-pins-travel-board-colours-and-statistics).

Since 2026-12-23 the job finder's shelf **Who is here** is the usual way ([job finder](job-finder.md)). It takes the same grant, and holds the
porter at the place until the ground is loaded instead of moving once, so structures near the other player do not matter there. The page below stays for servers without the finder.

Without the menu, P → Go to player opens one player per page; **Next player**, **Go**, **Close** use the
game's dialogue. Only eligible players in the same region appear. Go asks the server
again, so a menu that stayed open cannot authorize an old destination. The destination
comes from the relay; the requesting player never supplies coordinates. State and
position must be at most three seconds old, both players must be in play and on foot,
and their carried counts must be known and within `travel_cases` (default zero).
The server enforces `travel_cooldown` (default 60 seconds), even across reconnects.
The destination player receives “Name is travelling to you” through the game's info
log, independently of text chat. This reports the approved attempt, not successful arrival.

`travel.h` / `travel.cpp` contain the game-free decisions, bounded answer parser and
picker. The game-thread hook consumes a grant once, within three seconds, rechecks the
region, porter identity, gameplay, vehicle and carried count, and refuses an unreadable
structure table or a candidate within 60 m horizontally and 30 m vertically of a known
construction record. Clearance uses the exact double-checked table snapshot, including
records with a nonzero menu pointer; a record with nonfinite coordinates refuses travel.
It selects a spot 3 m beside the destination with the riders'
1 m lift and calls the existing signature-checked `join::Mover`: the game's player
teleport with ground placement, immediate identity/arrival readback, and a fall check
three seconds later. It never retries a failed move.
The native code scan runs once on a worker thread; it must finish before a move can run.
An unreadable, replaced or nonfinite porter at the settle check is a failed arrival.
Ground placement searches only
2 m up/down and falls back to the supplied height without a hit. A positive collision
hit is not exposed by this adapter; terrain streaming, walls not represented by
construction records, slopes and landing clearance remain live-check requirements.
The feature is experimental and off by default; no claim of arbitrary safe long-distance
landing has been established.

Built and tested without a game; not run live. `make -j2 test` includes the pure picker,
state, grant, landing and mutation tests (`TRAVEL_LOCAL`, `TRAVEL_BOUNDS`, `TRAVEL_STRUCTURE`,
`TRAVEL_GRANT`, `TRAVEL_MENU_EVENT`, `TRAVEL_TABLE`, `TRAVEL_POLL`, config mutant `CONFIG_TRAVEL`, and the launcher's `GROUP_NO_TRAVEL`);
`mod_status` reports `travel` (`on`, `server_on`, `players`, `menu`, `stage`). A live check must use two same-build group
clients with fresh notice tokens on a keys server: start with travel disabled and
confirm no move; enable `travel=everyone`, stand on open level ground with no cargo,
select the other player through P and Go, read the local player's actual transform
before/after and after 3 seconds, confirm the same player/entity and a landing within
5 m of the requested spot without falling, and read the destination's notice. Repeat
with an event/private room, a vehicle/passenger, cargo over the limit, unknown cargo,
a disconnected target, a region mismatch, a nearby construction and a second request
inside 60 seconds; each must refuse without changing the porter transform. Check
mutual/non-mutual friends under `travel=friends`. A separate supervised distant move
must establish collision streaming and clearance before this is considered live-tested.
