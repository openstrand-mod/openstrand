# Delivery board in group play

Orders in progress summarised for the server and player pages. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. The server side: [Delivery
board](../server-api.md#chat-map-pins-travel-board-colours-and-statistics). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Opt in with `"group_board": true` beside `online_server`, `strand_notices` with its `strand_token`, `game_thread` and
`puppet_probe`. Each player keeps their own save and orders. P opens the group menu's **Players** page, which lists the deliveries under way by the
order's name, with who is on each and the number of cases. Without the [group menu](group-menu.md), P opens the server/player page and Next page reaches the
delivery board, which also has the destination and cargo classes. No new key is assigned. This also enables that page when `server_info` is off. The board uses its own
worker for GET/POST `…/coop/board`, under the server URL's prefix, with the notice token in `X-Coop-Token`.

The mod reads the static mission table once a second while in the world. Only orders in progress are listed. A changed
snapshot is posted at most once per ten seconds; unchanged snapshots are not reposted. A full empty snapshot clears
ended orders; an unreadable table during loading sends nothing. GET every ten seconds keeps unchanged summaries live.
After the server loses this player's row, the mod establishes it again. No mission request or game-memory write is used.

The page lists the player, order number, destination terminal ID and area, cargo count, cargo classes (the game's
S/M/L/LL/Human volume classes) and premium status. Destination and cargo metadata currently cover standard deliveries
and collections; other active orders say `unknown`. Premium grade is `unknown`: an active order has no final delivery
result, and a current/predicted grade reader has not been established. Destination labels are terminal IDs, not localized
facility names. Counts describe the order's resource cargo, including cases already handed in; they are not a count of
cases currently on the porter's back. Server rows expire after sixty seconds without their owner's GET or POST.

Built and tested without a game; not run live. Game-free checks: `make -j2 board-test`, `test_board.py` (the integrated
fake mod, prefixed HTTP routes, notice token, no repeated posts, changed/empty snapshots and P page), its broken-prefix
shared library, and `make -j2 test`. Live: enable the setting for two players on one private server with `board=on`;
accept a standard delivery in one game, open P then Next page in the other, and compare the number, terminal ID/area,
cargo count/classes and premium status with that game's orders. Give up or finish the order and verify it disappears
within the next ten-second exchange; leave the server and verify its row expires after sixty seconds. With `board=off`,
the page must say it is off and no order POST may be accepted. Grade and human-readable destination names remain unknown.
