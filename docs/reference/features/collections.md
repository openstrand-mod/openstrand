# Collections

Engineering reference for OpenStrand's structure collections (`DSK1-...`): server HTTP calls, the owner/collection-builder
split, OpenStrand link behaviour, spot tracking and validation rules. For contributors and maintainers. Player
instructions are in [Collections](../../players/collections.md); the `DSK1` binary and base32 format is in
[Text and binary formats](../formats.md#the-dsk-string-dsk1).

- [Server HTTP calls](#server-http-calls)
- [Owner and collection builder split](#owner-and-collection-builder-split)
- [Relay spot tracking](#relay-spot-tracking)
- [Validation and safety rules](#validation-and-safety-rules)
- [Not built and open questions](#not-built-and-open-questions)

## Server HTTP calls

Implemented in [`world/collection.h`](../../../world/collection.h), [`world/collections.cpp`](../../../world/collections.cpp)
and [`world/api.cpp`](../../../world/api.cpp). Both endpoints live under the server's prefix and require signatures
under `identity=keys`:

| Call | Request body | Response fields |
|---|---|---|
| `POST …/coop/collection` | `{"player":KEY,"objects":[ID,...]}` or `{"player":KEY,"near":METRES}`, optional `"name":TEXT`, `"relay_id":"N"` | `collection` (`DSK1-...`), `count`, `left_out` (`id`, `why`), `anchor` |
| `POST …/coop/import` | `{"player":KEY,"collection":"DSK1-...","place":"here"\|"original"}`, optional `"relay_id":"N"` | `imported`, `ids`, `shared`, `held`, `kept`, `waiting`, `left_out` (`index`, `why`), `anchor` (`area`, `x`, `y`, `z`, `turned`), `materials` |

### Creating a collection

- Only the caller's own objects built on this server are eligible (in any state except a remnant, including collections
  the player previously imported). Other players' objects, imports from a linked server and objects without a position
  are excluded.
- `objects` names 1..200 object IDs; `near` selects all eligible objects within 1..2000 m of the player's current relay
  spot (must be no older than 10 minutes).
- The anchor is the player's spot with its heading (`near`), or the midpoint of the selected objects with their most
  common area and no heading (`objects`).
- Any structure more than 2 km from the anchor is listed in `left_out`. If the encoded string exceeds 16384 characters,
  the request is refused so the player can select fewer structures.

### Importing a collection

Processed in order:

1. **Policy check.** Server rule `import` (`everyone`, `members`, `owner`, `nobody`; Public preset default `members`)
   determines who may import; unauthorised callers receive `403`.
2. **Decode and validate.** Invalid `DSK1` strings are refused (`400`) with a reason before any state changes.
3. **Placement.**
   - **Here (`"place": "here"`):** requires a relay spot newer than 10 minutes (otherwise `409`, instructing the player
     to start the game and move). Structures rotate about the anchor by `(player heading - collection heading)` when
     both headings are known (otherwise unrotated), translate to the player's spot, and take the area (`q`), cell and
     map of the nearest positioned object on the server within 1.5 km (any player's; otherwise `409`, instructing the
     player to use Original place).
   - **Original place (`"place": "original"`):** keeps the anchor and each structure's recorded area, cell and map.
4. **Hard cap.** If importing would exceed 4000 total objects for the player, the entire import is refused (`403`).
5. **Per-structure filtering.** A structure closer than the server's `spread` setting to another of the same kind in
   the same area (another structure in this import, any shared structure, or any of the player's own structures) is
   left out as `too-close`. A structure outside the game's coordinate bounds (beyond about 21 km on an axis) is left
   out as `outside`.
6. **Creation.** Remaining structures become objects owned by the importer (shared, held by `build` or per-player
   `limit`, kept, or waiting for review according to player choices and server rules) and record the collection name
   (or `DSK1-<crc>`) as `collection` in `world.json` and `mine`.

`import_cost` (`free` in all presets, or `materials`): when set to `materials`, the server records the summed six
material counts on each object and in the response; no materials are deducted from players yet.

## Owner and collection builder split

The game does not rebuild an own-player object that is missing from its save (confirmed live on 2026-11-18: when the
server handed imported structures to the importer's game under their own player ID, the game placed them in its own
objects list in state 4 `Fail` and did not build them; see [`mod/game_offsets.md`](../../../mod/game_offsets.md),
"Own objects served back").

To make imported structures build in the importer's own game as well as other players' games, each imported structure
separates its server **owner** from the **told builder** reported to games (`world/world.cpp`):

- **Owner**
  - Identity: The importer (`creator` in `world.json`)
  - Used for: Per-player `limit`, 4000 hard cap, withdrawal, `mine`, offer, owner review, kick/ban/remove, like history,
    `per_builder` cap, friends-first ordering, OpenStrand link export.
- **Told builder**
  - Identity: Importer's **collection builder**: `collectionBuilderId = playerId(<player id> + "/collection")` (`zygo_`
    + 27 chars), deterministic per importer, never a real player ID
  - Used for: The `c` field in gateway answers (`findQpidObjects`, `getQpidObjects`, `createObject`, `updateObject`);
    `lookup` returns `"<Name> · collection"` with no account.

- Because the told builder is not the importer's own player ID, every game (including the importer's) receives imported
  structures in its other-players list and builds them via `build_received`.
- `findQpidObjects` still hands an owner's unshared imports (kept, held or waiting for review) to their owner alone so
  the importer sees what they imported regardless of sharing state.
- **Label truncation.** Player names are trimmed to fit the game's builder label (24 characters / 32 bytes) while
  keeping `" · collection"` intact. A withdrawn import that stays as a remnant (`withdrawal=stay`) keeps its told
  builder.
- **OpenStrand link.** Linked export uses the owner (player ID and name); the receiving server labels it
  `"<Name> · <Home>"` like any remote builder. The collection builder ID never travels across a link.
- **Compatibility.** Neither `mod.dll` wire identity (`mod/build_id.py`) nor `world.json` schema changes: `creator`
  remains the owner and the collection builder ID is derived on demand.

## Relay spot tracking

The relay tracks each local player's most recent position and (for broadcast players sending presence updates) facing,
forwarding them to `World::noteSpot` about once per second (`RelayConfig::spotted`; relay axes `x`, `up`, `y` map to
game axes `x`, `y`, `z`).

- Under `identity=keys`, the spot is keyed by the relay ID derived from the player's key. Under `identity=none`, the
  HTTP request passes `relay_id` explicitly.
- Spots are held in memory only and not saved to `world.json`.
- A game sends broadcast presence updates only while another broadcast player is nearby; a player alone on a server has
  a position from `HELLO` but no facing, so collections created alone omit heading and **Here** imports do not rotate
  structures (each structure keeps its original `rz`).

## Validation and safety rules

| Rule | Reason |
|---|---|
| Only the caller's own objects built on this server may be collected | Prevents packaging and copying another player's work. |
| Whole-string validation (ranges, canonical order, CRC-32, no trailing bytes, canonical encoding) before any write | Truncated or altered pastes create nothing. |
| Hard limits of 200 structures and 16384 characters | Prevents one paste from exhausting server memory or world storage. |
| Imports obey `import` policy, per-player `limit` and 4000 hard cap | Imports follow the same governance rules as normal building. |
| Structures too close (`spread`) or out of bounds are omitted and reported | Avoids storing objects no game can place. |
| **Here** requires a fresh spot and a nearby positioned object for area lookup | Avoids placing structures at guessed coordinates or areas. |

## Not built and open questions

- **Solo (no server):** exporting and importing without an OpenStrand server is not built; it would require the mod to
  read structures via `mod/own_strand.h` and construct imported ones directly.
- **In-game UI:** no key or in-game menu creates or imports collections; all controls live in the launcher.
- **Area near borders:** the server infers area `q`, cell and map from the nearest known object. Unknown: whether the
  game places a structure whose `q`, cell and map belong to an adjacent area.
- **Like history on own imports:** likes on an import appear in the owner's `getLikeHistory` referencing an object the
  game treats as another player's. Unknown: how the game displays such an entry.
- **Turning structures with info blocks:** rotating by heading adjusts `rz` by minus the heading
  (`mod/game_offsets.md`, "What the body holds"), while info blocks pass through unchanged; a climbing rope's `ri.h` or
  bridge's `bi.a` may remain in original world axes after rotation.
- **Received placement checks:** imported structures built via `build_received` skip the game's spacing and area checks
  just like other received structures.

Live runs, test suites, mutants and remaining live checks are in
[Verification: tools and releases](../../verification/tools.md#collections).
