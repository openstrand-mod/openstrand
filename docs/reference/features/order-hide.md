# Order hide

The cuff's order list follows the group: hiding an order in one game hides it in the others, and showing it shows it. Engineering reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). The
server side: [server-api.md](../server-api.md#world-events) (kind `orderhide`). Status: In development, see [STATUS.md](../../../STATUS.md).
The hidden getter 0x1433423D0, setter 0x143344CE0 and marker refresh 0x1433E1270 come from Stranded Together (TrollTaylor/stranded-together@937adbe, `native/mod/order_relay.cpp`), re-made for many players. Credited in [CREDITS.md](../../../CREDITS.md).

Configuration: `order_hide` (on; needs the notice token), `order_hide_apply` (off until a live run proves the setter).

## What it does

Every 250 ms the game's orders in progress (sub orders; main orders are not hidden by the cuff) are read with their hidden bit (`DSMissionInfo +0x30` bit 19). A change the player made is said (`orderhide`). The group's latest change per order (`orderflags::latest`, the highest stamp) is applied with the game's setter when it is newer than this game's own change; a set is retried 3 times 3 s apart; the game putting back what was set is not said as a change. Without `order_hide_apply` the would-be set is logged once. Lab verb: `orderhide ORDER 0|1`.

## Not yet

The setter has not been called from this mod in a game. The marker refresh is the game's own (the setter calls it).

## Live checks

Two games, one sub order under way in both. Hide it in the first cuff: the second logs `ORDERHIDE hid order N` and the order leaves its list and map markers; show it: back. `orderhide N 1` in the lab hides it locally.

## Tests

`mod/orderhide_test.cpp` (table reading, wire, follow rules; `make -C mod orderhide-test` with mutants and the latest-wins mutant of `orderflags.h`), `world/story_events_test.cpp`.
