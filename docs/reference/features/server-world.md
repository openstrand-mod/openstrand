# A world that is the server's

Only the server's structures stand in the world. Engineering reference. Paths are relative to the repository root; a
file name without a folder is in `mod/`. The server side: [A world that is the
server's](../server-api.md#object-curation-and-server-world-tagging), [Which objects a game is
handed](../../hosting/server-rules.md#which-objects-a-game-receives). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `server_world` (off by default; the server's rule `world` sets it).

The structures a save holds, the player's and other players', stay out of the world while the game is on such a server. Nothing
is deleted or marked: each stays a record in the game's table, so the game saves it whole, and without the setting it stands
again. The six calls of the test a record must pass to leave the game's Inactive state are led through the mod
(`game_offsets.md`, "Keeping structures out of the world"), so a refused record never gets a body, a collision shape or a map
marker, from the first frame of a load. If the code is not what the mod expects it says `SERVERWORLD unavailable` and changes nothing.

| Record | Stands |
|---|---|
| The game's own (owner 0: delivery terminals, road rebuilders) | always |
| With an id that carries this server's tag (`world/idtag.h`), or one the server lists | yes |
| Any other with an id: the save's, another server's | no |
| Another player's, no id (the mod's copies in two-player play) | yes |
| The player's, no id | only if built since the save was loaded |

The list is read from `GET .../coop/world-ids` on a thread of its own, at the pace the server asks. A structure built on this
server but saved before the server answered has no id; it stays hidden at the next load. Roads, signs, cairns, shared vehicles
and cargo are other systems and are not covered yet.

What the server handed stays out of the save the other way round: a record of another player (owner Net) with an id of this
server, or one it lists, is left out of every save written while the game is here, so the save played alone later does not
hold the server's world. The player's own records are saved whole, whatever their id. The game's records' save writer
(`0x2ccec10`, one call) skips a record with bit 8 of `+0xad`; the mod sets that bit on those records only while the writer
runs and clears it after (`game_offsets.md`).

What another player builds reaches a game only when it loads that area, and only for the kinds the game asks for
there ([Which objects a game is handed](../../hosting/server-rules.md#which-objects-a-game-receives)): a generator never does.

`serverworld.h`; `mod_status` has `server_world` (`on`, `listed`, `reads`, `asked`, `refused`, `loads`, `saves`,
`left_out`: records left out of the last save); the log says `SERVERWORLD on`, after each save how many records were left out
(`SERVERWORLD save: left out N`), and, each minute it changed, how many were kept out.
