# Players on the map

Other players on the game's map and, far away, on the HUD. Engineering reference. Paths are relative to the repository
root; a file name without a folder is in `mod/`. The server side: [Players on the
map](../server-api.md#chat-map-pins-travel-board-colours-and-statistics). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

## Players on the map

Configuration: `player_map` (off by default; the launcher turns it on for group play).

On a server whose rules say `map` on, the game's own map shows the other players with its "Porter" icon, and the icon's
label under the cursor is the player's name. The list comes from `GET .../coop/map` with the `strand_token`
([Players on the map](../server-api.md#chat-map-pins-travel-board-colours-and-statistics)), on a thread of its own. The request gives this porter's place and map, so a
crowded server answers with the nearest 128 on that map. The game asks every 2 s, or after the longer wait the server gives
(at most 30 s); after three failed reads in a row it waits 15 s. Under `map` off nobody is listed.

The server knows a player's place only from their presence to the relay, and a game with nobody near sends none unless it
asks to (`soloPresence`, `config.h`): `player_map`, `player_stats` and `travel` each ask, so a player far from everyone
still moves on the others' maps (before, a `player_map` config without `player_stats` left them where they last had someone
near; test in `unit.cpp`, mutant `CONFIG_SOLO_PRESENCE`).

The icons are added to the list the map menu builds at each update, through one retargeted call, and read from a lock-free
copy, so the menu never waits for the network. Each carries a place, a kind and an id of the mod's; no marker, entity or
mission is made, so nothing reaches the save or the world and walking to the place triggers nothing. If the game's code
differs from what is expected the mod logs `MAP unavailable` and the map stays as it was. Selecting an icon does nothing.

`mapicons.h`; `game_offsets.md`, "Icons on the device map". `mod_status` has `player_map` (`ready`, `on`, `reads`, `shown`,
`area`, `updates`, `taken`, `refused`, `shown_area`, `mode`). The lab's `puppet.map` takes `kind N`, `ring METRES COUNT` and
`clear`, each with the run stamp. The mod also tells the relay which map its porter is on, which is what lets a server filter.

## Far players on the HUD

Configuration: `player_hud` (off by default; needs `player_map`; the launcher turns it on for group play).

The players on the map who are not drawn here as bodies get a marker in the game's own HUD marker list, added every frame
through the list's sort call (`hudmarkers.h`; `game_offsets.md`, "HUD markers"). They use the HUD's "last known MULE" kind
(`0x98`), the one drawn at any distance and pinned to the screen's edge. Lab-only options, all off by default, each through
`puppet.map` with the run stamp:

- `hudicon KIND` / `hudicon off`: the markers keep kind `0x98`'s placement but show the icon of another kind. After the game
  assigns a slot to one of the mod's markers, the mod has the game's own slot assignment run once more with that kind; the
  game's markers, its icon resource and real MULE markers are left alone. A slot the game assigns anew shows the MULE icon
  for one frame. `0xaf` (the user marker) and kinds without an item are refused. The pings of group play (`group_pings`), a second set on the
  same hook and kind, get the same icon. The command is read with the map's (`player_map` on).
- `hudicons`: logs every kind's icon item once (address, height, scale, each texture's size and name), read only.
- `hudnames N` (at most 3): the nearest N far players get a name label (the hologram-name records of "Names over heads")
  at the place the server gave, counted in the same limit as the bodies' labels, after them.

The periodic `HUD markers:` log line gives the icon source, the slots restyled and the far names shown.
