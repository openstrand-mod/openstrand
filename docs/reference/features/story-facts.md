# Story facts

The story facts of the allow-list kept in step through the server, so any player's story progress counts for everyone. Engineering
reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). The server side:
[server-api.md](../server-api.md#world-events) (kind `fact`). Status: In development, see [STATUS.md](../../../STATUS.md). The
rules (what is mirrored, what waits, what is never set) come from Stranded Together (TrollTaylor/stranded-together@937adbe),
re-made for many players and credited in [CREDITS.md](../../../CREDITS.md).

Configuration: `story_facts` (on by default; needs the notice token), `story_facts_apply` (off until a live run proves the writes).

## What it does

`data/story/mirror-facts.txt` lists 158 facts: 21 scene conditions (class C), 40 order states (P), 96 earlier-demo flags (F) and one
integer (G, `ldf_story_progression_int`). Each game reads the ones it can resolve four times a second and says a change to the
server (kind `fact`, one entry per fact). The server keeps one value per fact (`world/storyfacts.h`, saved in the world file) and
every game reads them all. With `story_facts_apply` on, a game sets the differences with the game's own setters (bool set
`0x1afd260`, integer set `0x1afce50`).

## Merge rules (the server)

- P, F and G only rise: the server takes the higher value; a lower one is refused.
- C is last writer by server order, except that for 3 s after the leader's write only the leader may change it.
- Play facts are never on the list.

## Rules in each game (`mod/storyfacts.cpp` `decide`)

Refuse a falling rising fact; refuse a success fact (`_success`, `_cleared`, `mission_success`, `porter_rescued`) unless its mission is known not to be in progress here (the order table is not read yet, so these are never set for now); wait while the fact's row cutscene is followed here (and 5 s after); set a scene condition only for a followed cutscene that reads it; wait a falling edge while a scene that reads it is busy; set nothing when more than 24 facts differ (a game far behind gets the group's save instead); at most 8 sets per tick; a value the game puts back is set at most 3 times. A game's own changes are said unless they were its own set read back (no echo).

## Relation to the checkpoint

The checkpoint (story state / shared story saves) moves a whole save. The fact mirror is the small, live complement: it keeps the
allow-listed facts equal between saves and never replaces the checkpoint. The server's story state shows `facts` (known, set, of,
digest) next to the checkpoint fields (`docs/design/group-story-state.md`).

## Not yet

Fact objects are resolved only for boolean facts in the BooleanFact nodes of loaded sequence networks (the cutscene follow's reader); integer facts and scene-condition facts outside a loaded network are "not resolved here". The partner's scene-condition walk is not ported. The order table is not read, so success facts stay unset. `puppet.storyview facts 1` (with `puppet_probe`) logs a read-only diagnosis of a resolution pass: whether the network registry (the manager) and each resource's node list were readable, how many allow-list facts matched and their type (the first match is named), and whether the mission context is available. It never sets a fact.

## Live checks

Three games on one group server, `story_facts_apply` off first. (1) The log says `STORYFACTS on`; note how many of the 158 resolve (`story state` known/set/of). (2) Finish an order step in one game: the fact appears in the server's story state and the others count it. (3) Switch `story_facts_apply` on in one game: expect one `STORYFACTS set` line per fact, no repeats, the fact still set a minute later. Watch first: `ldfp_00020_progress` and `ldfp_00030_after` (orders), then one earlier-demo flag, then a scene condition during a followed cutscene. A fact that falls back after a set is the sign the game's own code owns it.

Live (2026-12-10, `story_facts_apply` off, `STORYFACTS on`): a game standing in the open world with no story scene loaded resolves **0 of 158** facts
(also on a save before order 16, at Port KC, with order 130 started); in the first order's hand-in chain each game resolved **1, then 2 of 158**
(booleans of the networks that were loaded). The line is `STORYFACTS resolved N of 158 here, heard M from others; CATEGORY: DETAIL`, written when N changes; `CATEGORY` is `resolved`, `no-facts`, `missing-manager`, `missing-list` or `type-mismatch`.
Nothing was heard from the other game (`heard 0`): none of the two resolved facts changed while the other game played. Not run: three games,
the order facts `ldfp_00020_progress` / `ldfp_00030_after` (they were not resolved), `story_facts_apply` on. The mirror therefore works
only inside loaded scenes until the integer and scene-condition resolution is ported (see Not yet).

## Tests

`world/storyfacts_test.cpp` (list, merge, HTTP surface, leader, persistence, story state; `make -C world storyfacts-test`, mutants in `world/test_mutants.py`), `mod/storyfacts_test.cpp` (list against the server's, wire, rules, several games with the server's merge, resolver over fake memory; `make -C mod storyfacts-test` with mutants), `tools/gen_story_facts.py --check`.
