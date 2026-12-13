# Story cases on the map

Where the cases of a shared story order are, on the HUD and on the map. Engineering reference. Paths are relative to the
repository root; a file name without a folder is in `mod/`. Status: [STATUS.md](../../../STATUS.md); configuration keys:
[configuration.md](../configuration.md). Design: [case-ledger.md](../../design/case-ledger.md); the story orders:
[Story cargo through the case ledger](group-orders.md#finishing-through-the-story-host).

Configuration: `case_markers` (on with `case_ledger`, which group play turns on); needs `case_ledger`. The HUD half also
needs `player_hud` and the map half `player_map`; with either off, that half draws nothing. The server's rules `cargo`
and `story_cases` still decide whether a case reaches the ledger at all.

A story order under way in several games keeps one case per unit in the case ledger (`u<mission>.<unit>`,
[case-ledger.md](../../design/case-ledger.md)). The ledger knows each case's holder, its place and (for a held case) the
holder's name; the story view knows the order's displayed number. This feature reads those facts and draws them; it makes
no game object and moves no case.

## The HUD (`case_markers` with `player_hud`)

Every case of an order this game has under way that lies on the ground within 300 m of the porter is added to the game's
HUD marker list, at the case's place, with the label `Case K . dropped by NAME` (`Case K` when no name is known). `K` is
the case's number in its order, as the story panel words it: the unit number plus one. A friend's marker (a far player on
the HUD) gains `carries case K, L` for the cases they hold of those orders; no second marker is made for a player. The
labels are the mod's own name records (`nametag.h`), like the names over far players; the markers use the far players'
kind, and a marker of the game's is never touched.

The dropped-by name is the ledger's holder name when it has one; for a case on the ground the ledger has cleared its
holder, so the name is the case owner's, resolved from the story view's players (the account's party); unknown: no name.

## The map (`case_markers` with `player_map`)

One pin for each known ground case of a shared order, at the case's ledger place and in its map area, labelled
`Order N case K (ground)`; `N` is the order's number in the story document when known, else the mission id's short form
(the low 16 bits in hexadecimal). The pin goes when the case is taken, delivered or gone: there are never pins for cases
on a porter. The pins keep stable ids per case, so the map's set is added to and removed from, not rebuilt each tick.
With `group_markers` on, the group's pins and the case pins share the map's second icon set.

## Axes and data

The ledger keeps its places in the wire's axes (x, y up, z); the game and its markers use the game's (z up). The runtime
swaps the axes going in and out of `casemarkers::Input` / `casemarkers::Result` (`swapAxes` in `mod_runtime_cases.cpp`).
The module is game-free: `casemarkers.h` takes the cases, the porter's place, the order numbers and the players' names and
returns the HUD markers, the friend texts and the pin set with its added and removed keys.

Code: `casemarkers.*` (the labels, ranges and the pin tracker), `mod_runtime_events.cpp` (`tickCaseMarkers`: the ledger
cases, the map's players and the labels), `hudmarkers.h` (`attachCases`), `config.*` (`case_markers`). The config switch
is on the launcher's Group settings page as **Story cases on the map**; the config key is written with the case ledger.

## Tests

`casemarkers_test.cpp` (game-free) checks the labels, the 300 m range (a case at 400 m is not marked), a friend's marker
gaining their cases and no marker or pin for a case on a porter, and the pin added and removed with stable keys; its two
mutants (`CASEMARKERS_RANGE`, `CASEMARKERS_PIN_KEEP`) must fail. The fake-world test `test_group_markers.py` adds one
ground story case and checks its HUD marker and map pin, their place and label. `make -C mod casemarkers-test` runs the
game-free suite.
