# Story facts

The story facts of the allow-list kept in step through the server, so any player's story progress counts for everyone. Engineering
reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). The server side:
[server-api.md](../server-api.md#world-events) (kind `fact`). Status: In development, see [STATUS.md](../../../STATUS.md). The
rules (what is mirrored, what waits, what is never set) come from Stranded Together (TrollTaylor/stranded-together@937adbe),
re-made for many players and credited in [CREDITS.md](../../../CREDITS.md).

Configuration: `story_facts` (on by default; needs the notice token), `story_facts_apply` (on with `story_facts` since the live run of
2026-12-16; `false` keeps the mirror read-only).

## What it does

`data/story/mirror-facts.txt` lists 158 facts: 21 scene conditions (class C), 40 order states (P), 96 earlier-demo flags (F) and one
integer (G, `ldf_story_progression_int`). Each game looks four times a second at the ones it can resolve (the network objects
live, the FactDatabase maps from a once-a-second snapshot) and says a change to the server (kind `fact`, one entry per fact).
The server keeps one value per fact (`world/storyfacts.h`, saved in the world file) and every game reads them all. The local
values come from two read-only sources: the BooleanFact nodes of the loaded sequence
networks (the cutscene follow's reader), and the Global context's bool and int value maps in the game's FactDatabase (the
runtime's fact lists), which also hold facts that no loaded network references, such as the order facts. The maps hold only facts
that were ever set. A boolean that only rises and is absent from a readable map has not risen in this game, so it reads 0; any
other absent fact stays unresolved, because its resource default is not known. With `story_facts_apply` on (the default), a game sets the differences with the game's own setters (bool set `0x1afd260`,
integer set `0x1afce50`); the setter takes a BooleanFact object. When a loaded network holds the fact, its
own object is used. Otherwise the mod raises a rising boolean through an object of its own in the layout of the game's constructor
(`0x1af89c0`, pinned): the fact's GUID, its saved flag from the list and default 0. A set counts only when the game's map then
holds the value. Scene conditions, the integer and any lowering still need the game's own object.

## Merge rules (the server)

- P, F and G only rise: the server takes the higher value; a lower one is refused.
- C is last writer by server order, except that for 3 s after the leader's write only the leader may change it.
- Play facts are never on the list.

## Rules in each game (`mod/storyfacts.cpp` `decide`)

Let a rising fact wait until this game's own story is past the fact's order (below); refuse a falling rising fact; refuse a success fact (`_success`, `_cleared`, `mission_success`, `porter_rescued`) unless its verified order record shows it is inactive; wait while the fact's row cutscene is followed here (and 5 s after); set a scene condition only for a followed cutscene that reads it; wait a falling edge while a scene that reads it is busy; set nothing when more than 24 facts differ (a game far behind gets the group's save instead); at most 8 sets per tick; a value the game puts back is set at most 3 times. A game's own changes are said unless they were its own set read back (no echo).

## Own story first

A rising fact says that a piece of the story is over. Set in a game that still has that piece to play, it makes the game skip
it. Live, 2026-12-19, with the writes on: one player handed in order 10, its cutscenes raised ten facts of orders 10 and 20 in the
group, and they were set in the other game, which still had order 10 open. That player then handed in order 10, got none of the
cutscenes behind it, and order 20 had not begun a minute later. The same run with `story_facts_apply` off passed: both
players got the cutscenes and order 20. With the wait below and the writes on it passed too: the second game held back eleven
facts until then (kit `storyledger`). It passes with the shared cutscenes on as well ([cutscene-follow.md](cutscene-follow.md#the-follower)).

So a rising fact is set only once a later main order is under way or completed in this game (`storyfacts.h` `Reach`). The number in
a fact's name is the order's record id, and the ids of the main orders rise in story order. Sub orders do not count, since
they can be done out of turn; a Director's Cut order (1010 on) counts by its own completion. A fact that names no order
(`ldfp_after_ending`, the progression integer) is not set. What the mirror then still does is make up a fact this game
missed in a part it has already passed. Scene conditions are not affected: a followed cutscene gets them as before.

## Relation to the checkpoint

The checkpoint (story state / shared story saves) moves a whole save. The fact mirror is the small, live complement: it keeps the
allow-listed facts equal between saves and never replaces the checkpoint. The server's story state shows `facts` (known, set, of,
digest) next to the checkpoint fields (`docs/design/group-story-state.md`).

## Not yet

A scene condition or the integer that is absent from both sources is "not resolved here": the lookup does not guess a resource
default. The partner's scene-condition walk is not ported. Setting one needs the game's own object from a loaded network. `puppet.storyview facts 1` (with
`puppet_probe`) logs a read-only diagnosis of a resolution pass: whether the network registry (the manager) and each resource's
node list were readable, whether the FactDatabase's context table and the Global context's two value maps were readable, how
many allow-list facts each source matched and their type (the first network match is named), and whether the mission context is
available. It never sets a fact.

## Mission context

The success gate maps `ldfp_00020_success` to native order record 20 (displayed order 2).
The static order table must contain one matching story record, with matching resource
metadata and a consistent state, result and active instance. Multi-mission facts and facts
whose exact record identity is unknown stay gated. The read-only `puppet.storyview facts 1`
probe lists candidate matches for the remaining success facts.

## Live checks

Three games on one group server, `story_facts_apply` off first. (1) The log says `STORYFACTS on`; note how many of the 158 resolve (`story state` known/set/of). (2) Finish an order step in one game: the fact appears in the server's story state and the others count it. (3) Switch `story_facts_apply` on in one game: expect one `STORYFACTS set` line per fact, no repeats, the fact still set a minute later. Watch first: `ldfp_00020_progress` and `ldfp_00030_after` (orders), then one earlier-demo flag, then a scene condition during a followed cutscene. A fact that falls back after a set is the sign the game's own code owns it.

Live (2026-12-10, `story_facts_apply` off, `STORYFACTS on`, before the FactDatabase map source): a game standing in the open world
with no story scene loaded resolves **0 of 158** facts (also on a save before order 16, at Port KC, with order 130 started); in the
first order's hand-in chain each game resolved **1, then 2 of 158** (booleans of the networks that were loaded). The line is
`STORYFACTS resolved N of 158 here, heard M from others; CATEGORY: DETAIL`, written when N changes; `CATEGORY` is `resolved`,
`no-facts`, `missing-manager`, `missing-list` or `type-mismatch`. Nothing was heard from the other game (`heard 0`): none of the
two resolved facts changed while the other game played.

Live (2026-12-16, `dskit smoke storyfacts` with `STORYFACTS_STAGES=facts,set,reload`, two runs): the writes on in the
receiver. One persistent earlier-demo flag (`ldfp_00060_tmn_event_02_end`) raised in the sender reached the receiver,
which logged `STORYFACTS set ldfp_00060_tmn_event_02_end 0 -> 1` once and still read 1 a minute later. The receiver then
made a checkpoint (in one run the save manager declined the first request and the second wrote it), was started again from
it with `story_facts_apply` off and read the fact 1 from the save, with no `STORYFACTS set` line, no fault record and
both copies verified. The setter (`0x1afd260`) stores the fact's GUID, value and flags in the FactDatabase map, not the
object (static RE), so the mod's own stand-in object is never part of a save. A fact the list marks not persistent
(`ldf_00010_Cs00S00110_finished`) is not kept in a save by the game: it read 0 again after the same reload. Not run:
three games, an order step played with the writes on.

The [story fact mirror verification](../../VERIFICATION.md#story-fact-mirror-reads) records the
FactDatabase probe. Next check that an order step changes an allow-listed fact and the other games
receive it. A native setter check of a success fact requires known mission context.

The dskit acceptance is `dskit smoke storyfacts TAG`: two copies on one save, `story_facts` on, the writes off in s0
and on in s1, `story_steps` on. It reads `puppet.storyview facts 1` in both (the diagnosis and the mission context),
then sets one F-class allow-listed fact through the lab setter `puppet.storyview "set NAME 1"` (the game's own boolean
setter and readback) on s0 and requires the receiver's own `STORYFACTS set NAME 0 -> 1` and FactDatabase readback, once
and still set after the stability wait; it also refuses a play fact by name. `STORYFACTS_STAGES=facts,set,reload` adds
the save check: the receiver makes a checkpoint, starts again from it with the writes off and must read the fact from
the save (a persistent fact 1, one the game does not save 0). Any story point has candidates,
because a rising fact the game never set reads 0 and can be raised.

## Tests

`world/storyfacts_test.cpp` (list, merge, HTTP surface, leader, persistence, story state; `make -C world storyfacts-test`, mutants in `world/test_mutants.py`), `mod/storyfacts_test.cpp` (list against the server's, wire, rules, several games with the server's merge, resolver over fake memory; `make -C mod storyfacts-test` with mutants), `tools/gen_story_facts.py --check`.
