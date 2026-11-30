# Map markers shared

Map pins shared between players in group play. Engineering reference. Paths are relative to the repository root; a
file name without a folder is in `mod/`. The server side: [Map markers
shared](../server-api.md#chat-map-pins-travel-board-colours-and-statistics). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_markers` (off by default; the server's rule `map`).

In group play the pins each player puts on his game's map appear on the other players' maps, labelled "Ann's marker", and
go when he removes them. With `"group_markers": true`, `online_server` and `strand_token` in a group config (no `peer`;
`groupmarkers.h`):

- **His own pins.** About once a second, in the world only, the mod reads the game's 50 user-marker records (the pool the
  map menu's "place marker" writes: five groups of ten points, a group one pin or a route; `marker.h`), read only. The
  pins in use, but for the partner path's own fingerprinted ones, are said whole to the server (`POST .../coop/pins` with
  the notice token; [Map markers shared](../server-api.md#chat-map-pins-travel-board-colours-and-statistics)) when they change, at most once a second, and the same set
  again every 20 s so the server keeps it. A read that is not the whole block (a menu, a load) says nothing.
- **The others' pins.** Read every 3 s (or the longer wait the server asks, at most 30 s) on a thread of its own, with
  this porter's place and map, so a crowded server answers with the nearest players' whole sets first (128 pins at most).
  They are a second set of icons in the map menu's own list, beside the other players (`mapicons.h` `attach`), with the
  map's "Custom Marker" kind (`0xae`), each labelled with its owner's name. Without `player_map` the map's hook is
  installed for them alone.
- **Nothing is made in the game.** The others' pins are never user markers: nothing reaches the save, nothing is
  reached or removed by walking to it, and the player's own pins are never written. The game's paths that treat a
  "Custom Marker" icon look its id up as a user marker first and go on without one when there is none (`game_offsets.md`,
  "Map markers shared").
- **Which map.** The game keeps no map with a user marker (its set routine drops the area it is handed), so the mod tags
  each pin with the map its porter is in when it first sees it, and a pin keeps that tag. A pin placed before this
  session on another region's map is tagged with the map of the moment the game loads (unknown how the game itself keeps
  pins across regions).

Log lines: `PINS on: ...`, `PINS own: N`, `PINS shown: N of P players (server on, reads, said, refused, last status)`,
`PINS map open: updates U pins taken T refused R map area A porter area B` (every 5 s while the map updates),
`PINS unavailable: ...`. `mod_status` has `group_markers` (`ready`, `hooked`, `on`, `own`, `reads`, `said`, `refused`,
`shown`, `players`). The lab's `puppet.pins` takes, each with the run stamp, `kind N` (another of the map's icon kinds for
the pins), `place X Y Z GROUP POINT` (a pin of this player's own, game axes, with the game's own set routine: the call the
map menu makes; its signature is checked first, beside the game) and `remove GROUP` (his pins of that group, one at a
time with the game's own remove), so a test needs no hand on the map. The launcher writes it when it is chosen on Group settings (with the notice token).

Tests: `groupmarkers_test.cpp` (which records are his pins, their map, when the set is said, the answer on the map, the
labels, the ids, the link with a refused post and a server gone) and eleven mutants (`GROUPMARKERS_PARTIAL`, `_UNUSED`,
`_STAMPED`, `_AREA`, `_REFRESH`, `_GAP`, `_SPLIT`, `_IDS`, `_OFF`, `_MANY`, `_STUCK`); the config rule in `unit.cpp`
(`CONFIG_GROUP_MARKERS`); `test_group_markers.py`: two fake-world games through the real `openstrand-server`: Ann's three pins
on Bob's map with place, map and label, the mod's own pin never, a removed pin gone, a menu changing nothing, all removed
gone, and nothing said or shown under `map=off` (a build with `MUTANT_GROUPMARKERS_STAMPED` fails it); the server's
`pins_test.cpp`. Not done: the others' pins in the world's HUD (as the game draws its own), route lines between a route's
points, and enemies one player tags shown to the players near (`game_offsets.md`, "Map markers shared", what is known).
