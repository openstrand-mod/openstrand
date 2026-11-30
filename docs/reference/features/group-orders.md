# Orders taken together

Standard orders taken together at one terminal and opt-in story case splitting. Engineering reference. Paths are relative to the repository root; a
file name without a folder is in `mod/`. The server side: [Orders taken
together](../server-api.md#world-events). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_orders` (off by default; the server's rule `cargo`).

Two-player play shares every standard order with the partner (`share_orders`, `share_order_units`). In a group there is
no partner, so an order is shared by the players who were there when it was taken (`grouporders.h`):

- A standard order (a repeatable delivery or collection; never a main or sub order) this porter takes at a terminal
  starts a **party**: the start is said to the server ([Orders taken together](../server-api.md#world-events)) with a fresh
  party number and where the porter stands. An order under way when the game loads starts none.
- A game whose porter stands within 30 m of that place, within two minutes of the start, with the same order available
  in his own world, takes it on too with the game's own start request (the one `share_orders` uses) and is in that
  party; the game makes his own cargo for it. The info log says "A porter here took this order: it is under way for you
  too. Give it up to go alone." A start the game does not show within 15 s is dropped.
- A unit anyone of the party hands in is marked delivered in the others' games as `share_order_units` does for the
  partner (the row's packed word and the cargo's two condition values, then its state; only a row still not delivered),
  and their copy of that cargo lying in the world is removed (never one on a porter).
- A success said by anyone of the party completes the order in the others' games (the game's success request); a
  give-up by the one who took it gives it up in theirs; a member who gives up leaves the party alone, and is not taken
  back into it.
- Each game decides about its own world only: a start only for an order available there, a unit only for a row of the
  party's order under way there, an end only for the party's order under way there. Nothing done for the party is said
  back. A load leaves every party (they are kept in memory only). Nothing is written to the save but through the game's
  own requests and the unit rows, as in two-player play.

Requires `online_server`, `strand_token`, `game_thread` and `puppet_probe`, and no `peer`. The launcher writes it when the server gives a
notice token. It uses the same courier as `group_enemies` (one read of `…/coop/events` every 2 s). A server whose rule `cargo` is
off refuses the events and the log says so once. Log lines `GROUPORDER`. Tests `grouporders_test.cpp` (leader,
member, who joins and from where, a refused or stuck start, a load; mutants ECHO, FAR, STALE, NOT_MINE, MEMBER_FAIL,
UNIT_ANY, REJOIN, OLD_START, STATE in `test_game_thread_mutants.py grouporders`), `groupevents_test.cpp` (the extra
fields), config mutant CONFIG_GROUP_ORDERS.

What a live run must check: that the start request takes an order on in a second game whose porter stands at the same
terminal (the request worked live from the partner's game, 2026-11-12); what the joiner's game makes of the cases it
lays out; a unit handed in by one player marked delivered in the other's game and that copy gone; the success reaching
the other game; the leader's give-up; and that nothing is told twice.

## Shared story cases

Experimental. The host's [story rules](../../hosting/server-rules.md#presets-and-settings) may set sharing, the
take-order behaviour, last-case behaviour and delivered-cargo behaviour for the group. Each rule defaults to
`players`, using the player's setting. `story_cases=on` needs no local sharing setting but still requires `group_orders`; `off`
stops sharing and recovers absent cases. The mod reads policy every 10 s. An unreadable answer keeps the last good
one until it is 60 s old; after that, before any good answer, and for a rule the server does not know, `players` applies.

`share_story_cases` (off by default; requires `group_orders`) splits the cases of a shared main or sub order among
players on one server. Every player must already have that same mission under way in their own save. Different
story points stay separate. This is group play; the two-player link is unchanged.

A story party is implicit: `2^52 + mission id`, outside standard orders' random party range. The mod never sends
or applies a story start, success or failure. The server rejects those requests for story parties. Completing or
giving up an order here changes only this save's story.

When a unit goes from not delivered to delivered here, the mod sends its packed word and two condition values.
Other games mark their waiting row delivered, except when it is their last open row. An info-log message tells
that player to hand in the last case themselves. Each player finishes through the terminal, with the game's own
delivery and story sequence. Several unit reports received together still leave one row open.

Carrying a case renews a 120 s hold every 10 s. The first holder wins on the server. A second player already
carrying the same unit keeps their copy until another player hands it in, unless they chose `story_take_cases=share`
for a fresh take. Other games remove copies lying in the world, after remembering their story tag, case name and
position. A put-down releases the hold and those copies are recreated at that
position. Sender sequences and server revisions reject reordered holds, releases and read pages. Unit hand-ins
and releases are repeated to repair lost messages.

`story_take_cases` (default `"keep"`; requires `share_story_cases`) controls cases received when taking an order.
`"keep"` keeps every carried copy. `"share"` removes fresh carried duplicates whose units another player holds
under a fresh server lease. The first taker keeps all cases; later takers get none of those units until they are
released. An order is fresh only after this session observes its row change from not under way to under way,
and only for 60 s after that change. Loading or reconnecting with an order already under way is a baseline.
Records already on this porter before the change, the last open row, gated states and game events are excluded.
A just-released unit is kept. The journal stores each removed case at the taker's place before deletion; recovery
uses that place after release, loss, departure or timeout, with the existing 15 s wait. Once per order the player
sees "Your group already carries N of these cases." This choice is not yet tried in a real game.

`story_last_case` (default `"delivered"`; requires `share_story_cases`) keeps the last open unit waiting while
another player holds it. Its case is recreated when another player hands that unit in, or nobody holds it any
more. The log says "waiting for another player to bring unit U" once for that unit; the holder's identity is
unknown. `"always"` recreates the last case immediately, even while another player holds it.

An absent case is also recreated when its hold expires, its holder releases or loses it, or sharing stops.
After a release, a loss or an expiry the other games wait 15 s, so that a player who carries a duplicate can claim the
hold first; a last case that another player handed in comes at once.
A disconnected holder's hold expires within 120 s of its last accepted heartbeat, so each player can finish
after the holder leaves or times out. Recovery
uses the last known world position. For the final unit it uses this porter's position when they are within 30 m
of the goal or a reported hand-in position. A local case on a shelf or vehicle is kept.

`story_delivered_cargo` (default `"remove"`; requires `share_story_cases`) removes this porter's carried copy of a
unit handed in by another player. It uses the same deletion as a world copy and tells the player once per unit
in the info log: "Case already delivered by your group". It never removes the last open row's case or acts
while gated or in a game event. `"keep"` keeps carried copies as before. Hold logs say "held" or "released"
only when the holder state changes; renewed heartbeats do not repeat them. A normal `casehold` 409 refusal is
logged once per unit until a hold or release succeeds; other refusal statuses keep their existing logging.

The mod writes remembered tags to `story-cases-<save account>.json` in its data folder before removing world
copies. Tags remain available after completion or give-up because a later load may use an older save. A quit,
late join or server restart therefore leaves recovery possible. An unwritable recovery file keeps world copies
in place. Failed case creation is retried. Read-only observations continue while gated or in a game event; game effects wait until both clear.

`mod/storycases_test.cpp` covers the pure planner and journal ordering. `world/storycases_test.cpp` connects two
and three planners to the real event server with packet loss and reordered pages. It checks that absent open
copies have a holder or a persisted recovery tag, and that each game can finish alone after recovery. Disconnected
holds have a bounded recovery interval; these tests do not claim immediate recreation after a crash. Live
verification of the complete group feature remains open.
