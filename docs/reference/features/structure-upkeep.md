# Materials, repairs and wear

Materials, repairs and timefall wear on shared structures kept in step. Engineering reference. Paths are relative to
the repository root; a file name without a folder is in `mod/`. The server side: [Materials and repairs on shared
structures](../server-api.md#world-events), [Timefall wear kept in
step](../server-api.md#world-events). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

## Materials and repairs on shared structures

Configuration: `group_materials` (off by default).

Levels are shared with `group_enemies` (kind `level`, above). With `"group_materials": true` (needs `online_server`,
`strand_token`, `game_thread`, no `peer`) what a porter puts into a structure short of a level, and what he repairs,
reaches the same structure in the other players' games, through the server's world events ([Materials and repairs on shared structures](../server-api.md#world-events), kind `supply`). `game_offsets.md`, "Materials and repairs of a
structure", has the fields and routines.

- **What is said.** Every 2 s the mod reads each built structure with an online id: this porter's materials
  (`+0x210`), its contributors list (`+0x228`, what a served object's `mt` brought), other players' materials
  (`+0x248`) and this porter's repair materials (`+0x260`). When this porter's totals for a structure change they are
  said under the hash of its online id (the key the levels use): his own counts, and for his own structure the
  contributors list too (it came with his save). Not before the porter has settled after a load (10 s), at most 16 a
  look, again after the server's full answer (a server that started again). Pavers are left to `group_roads`.
- **Materials heard.** The server keeps one entry per structure and player; the mod sums the others'. What they put
  in, less what this game already counts from others (`+0x248`, and on another player's structure its contributors
  list, which the builder's totals include), is given with the game's routine for other players' materials (`0x2c321a0`), never past the top level's need, nothing at the top level. A rule on the game's
  own state: the same answer read again, a `level` event's raise that came first, or a reloaded save cannot make it
  count anything twice. When a give leaves the next level supplied, the level-up is queued as the menu does after a
  delivery (`0x2c69170`), once per structure and level.
- **Repairs heard.** The others' repair counts not applied here before are turned into durability with the
  structure's own repair values and its repair method (vtable `+0x140`, `0x2ca2d30`: capped at the level's full
  durability), only where the structure wears and is worn. What was applied is kept per server in
  `repairs-applied-<hash>.txt` beside the config, so neither a restart nor a reload repairs twice.
- **Not shared here:** wear itself. Each game's timefall wears its own copy (its own rain and time); sharing the lowest
  durability would undo a repair still on its way. `group_wear` (below) keeps the copies in step.
- **The builder is told:** when another player's materials or repairs reach one of this porter's own structures, the
  info log says "A porter put materials into one of your structures." (or "... repaired one of your structures.").
  Likes are not given (they are real, saved likes; `group_pings` gives those by hand).

The server decides: a player's entries are taken and listed only while what he puts into pavers would be shared there
(he offers his builds, the server takes offers without review, he may build). Log lines `SUPPLY ...`; status
`group_materials` (said, heard, given, repaired, level_ups, credits, players). `groupsupply.h`; tests
`groupsupply_test.cpp` (mutants LIST_ANY, SAY_AGAIN, TOP, ADDS, PAST_TOP, TWICE, CREDIT_ANY, CREDIT_FIRST,
QUEUE_AGAIN; two games through a server, without a game), `test_supply_group.py` (two copies of the real mod in the
fake world through the real `openstrand-server`; mutant build `fake-supply-adds.so`); config mutant CONFIG_GROUP_MATERIALS.
Not run with a game; the launcher writes `group_wear` when it is chosen on Group settings.

Test commands in `puppet.cargo` (lab only, each `VERB N <stamp>`): `supply 0` lists every structure with an online id
(key, record id, type, owner, level/top, durability, own, listed, net and repair counts); `supply 2000000+ID*10+M`
repairs record ID with 50 of material M as this porter (the repair method, then `0x2c41cb0`; not the menu, so no
`setConstructionMaterials`); `supply 3000000+ID` writes half its level's full durability into record ID (to see a
repair arrive). Materials as this porter: `upgrade 1000000+ID*10+M` (above).

## Timefall wear kept in step

Configuration: `group_wear` (off by default).

Repairs are shared (`group_materials`), but each game's timefall wears its own copy of a structure, so the copies'
durability drifts apart. With `"group_wear": true` (needs `online_server`, `strand_token`, `game_thread`, no `peer`;
independent of `group_materials`, which it complements) one game's durability is the one the others follow, through
the server's world events ([Timefall wear kept in step](../server-api.md#world-events), kind `wear`).

- **What is said.** Every 2 s, outside events, the mod reads each built structure with an online id (as
  `group_materials` does) and, for those within 300 m of the porter that wear (a full durability at their level,
  config `+0xa0`), says its durability (`+0xd8`) and whether this porter built it: when it changed by the threshold
  since it was last said, else every 20 s (the server forgets a say after 60 s). Not before the porter has settled after
  a load (10 s), at most 16 a look. Pavers are left out.
- **Who is followed** is the server's choice, so every game agrees: the builder's game while it says the structure (he
  is near it), else the lowest player number among the games near it that said it in the last minute. The followed
  game hears nothing for it and never changes its own copy.
- **Following.** When the server hands a durability for a structure near the porter and it differs from this copy's
  by more than the threshold (2% of the full durability at its level, at least 1), this copy is set to it: one write of
  the float at `+0xd8` on the game thread (the place the lab's `supply 3000000+ID` writes), after checking that the
  object is a construction object (its table's `+0x140` is the structure repair method `0x2ca2d30`, whose bytes are
  checked first) and through the mod's committed-memory check. Never on this porter's own structures, never past the
  full durability, never below 1 (a structure collapses by its own game's wear), once per durability heard (one heard
  more than 45 s ago is dropped), and no lower value for 60 s after the durability rose here (a repair here, or the
  others' repair that `group_materials` applied, is newer than a durability said before it).

Log lines `WEAR ...`; status `group_wear` (said, heard, set, held). `groupwear.h`; tests `groupwear_test.cpp` (mutants
GRACE, NEAR, READY, OWNER, CLAMP, THRESHOLD; two games through a server, without a game), `test_wear_group.py` (two
copies of the real mod in the fake world through the real `openstrand-server`; mutant build `fake-wear-threshold.so`); config
mutant CONFIG_GROUP_WEAR. Not run with a game; the launcher writes `group_wear` when it is chosen on Group settings. Unknown: whether the game's own wear or its
structure state reacts to a durability written from outside (the lab's half-durability write was followed by a repair
live, 2026-11-20, so the field is the one the game reads), and how fast timefall wears a structure (so whether 2% is
the right threshold).
