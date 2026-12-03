# Orders taken together

Standard orders taken together at one terminal and opt-in story case splitting. Engineering reference. Paths are relative to the repository root; a
file name without a folder is in `mod/`. The server side: [Orders taken
together](../server-api.md#world-events). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `group_orders` (off by default; the server's rule `cargo`).

The hand-in gate (`handin_gate.h`) can replace a confirm at the delivery page with the game's own Back. It is used by
`story_early_finish` ([Finishing early](#finishing-early)) and by the `puppet.handin` test verbs, which win while set;
otherwise nothing is hooked. Partial and unknown batches always pass. Unknown: whether Back restores a usable page in
every input and animation variant.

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

The host's [story rules](../../hosting/server-rules.md#presets-and-settings) may set sharing, the
take-order behaviour, finish style, last-case behaviour and delivered-cargo behaviour for the group. Each rule defaults to
`players`, using the player's setting. `story_cases=on` needs no local sharing setting but still requires `group_orders`; `off`
stops sharing and recovers absent cases. The mod reads policy every 10 s. An unreadable answer keeps the last good
one until it is 60 s old; after that, before any good answer, and for a rule the server does not know, `players` applies.

`share_story_cases` (on by default with `case_ledger` and `group_orders`, otherwise off; `false` opts out) splits the cases of a shared
main or sub order among players on one server. With the case ledger on (the default in group play) the ledger keeps each case as one
object: `story_take_cases`, `story_last_case` and `story_delivered_cargo` are accepted and ignored, the launcher no longer offers them, and the
sections below on those three describe only the older behaviour that `"case_ledger":false` brings back. Every player must already have that same mission under way in their own save. Different
story points stay separate. This is group play; the two-player link is unchanged.

A story party is implicit: `2^52 + mission id`, outside standard orders' random party range. The mod never sends
or applies a story start, success or failure. The server rejects those requests for story parties. Completing or
giving up an order here changes only this save's story.

When a unit goes from not delivered to delivered here, the mod sends its packed word, two condition values and,
when known, its item, case name, flags and type. Another player's hand-in becomes an **arrived** case here while
that order is under way and its row is still not delivered. The mod never writes story unit rows. A hand-in of an
already delivered row is ignored. Every player hands in their own full requirement at the terminal, including
cases their friends delivered, through the game's own delivery and story sequence.

An arrived case is made only when this porter stands within 60 m of the order's destination and no record of that
unit exists here: carried, lying in the world or stored. It appears within 1.5 m of the goal, spread by unit number,
at the goal's height. A destination arrival makes at most one case per look; failed creation is retried. If a made
case vanishes while its row remains open, it waits 15 s before being made again. An unknown goal waits and logs once.
An unknown item or case name skips creation and logs once; the friend's tag can supply these even if this game
never saw the case. Orders with fewer than two cases or several delivery destinations are excluded.

The info log says "N cases of your story order wait at the destination: hand them in yourself." when the waiting count
changes to a positive number. A porter can finish alone when all open units are carried or lying by the terminal,
including arrived cases. No friend's hand-in completes an order or advances this game's story by itself.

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
and only for 60 s after the porter is back in the world. The terminal loads the cases on the porter while the row
still reads available, so what counts as carried before is what they carried in the world before those screens.
Loading or reconnecting with an order already under way is a baseline. Records carried before, the last open row,
gated states and game events are excluded.
A just-released unit is kept. The journal stores each removed case at the taker's place before deletion; recovery
uses that place after release, loss, departure or timeout, with the existing 15 s wait. Once per order the player
sees "Your group already carries N of these cases."

`story_finish` (default `"each"`; requires `share_story_cases`) chooses how the group reaches the hand-in.
`"each"` keeps independent finishing and the existing last-case setting. `"together"` waits for every participating
porter to stand within 60 m of their own destination. Participation means a fresh announcement that the same order
is under way; players who never take it do not count. Every sharing game announces participation, including games
using `"each"`, so the finish style can change during play. `"host"` uses the continuation offer below.

The first-class `caseready` event uses the mission id as its key. The server assigns the player party; value 0
withdraws, 1 means under way and 2 means ready. Positive sender sequences reject duplicate and reordered states;
server stamps reject reordered read pages. Announcements renew every 10 s and expire locally after 120 s, using
the server's event age, like holds. Leaving the destination changes ready to under way. Ending the order, loading,
disconnecting or stopping sharing withdraws participation or lets its lease expire. Server epochs discard leases.
An older server's unsupported-kind refusal disables these announcements for the session, logs once that `each` applies,
and keeps independent finishing available. A cargo-policy 403 remains retryable when the server enables cargo
again. Peers without announcements do not count.

While some participating players are away, friends' arrived cases wait and cases still held by others are not made
at the destination. Ordinary recovery, world-copy removal and carried-duplicate rules still apply. When everyone
is ready and at least two players participate, the game latches that meeting for this order and makes every open
unit without any local record at its own destination, including cases friends still carry. It uses the same
spread, one-per-look limit, retries and missing-case waits as arrivals. Friends keep their carried cases.
With one participant the game behaves as `"each"`. The `"always"` last-case setting also waits while a group is
waiting; alone or after the meeting it retains its usual destination behavior.

At the destination the info log says "R of N players are at the destination. Waiting for the others." once per
count change, then "Everyone is here: hand in now." once when the meeting latches. After that, walking away,
disconnecting, finishing first or changing the finish rule cannot undo the meeting. Creation still requires this
porter at the destination and waits for terminal screens or game events to clear. Loading
screens (a private room, fast travel, the order's own scenes) and process restarts keep the meeting; only the
order's end clears it.
The game's own confirm remains available throughout ([unless early finishes are held back](#finishing-early)): a player
may finish a Min 1 order early. Only what that player
handed in arrives for the others; nothing is taken off another porter's back, and cases the finisher still held come
back through the ordinary recovery. Both Min 1 and all-cases orders use the game's own delivery and story sequence.

`story_last_case` (default `"delivered"`; requires `share_story_cases`) waits for a friend's hand-in while that
friend holds the missing case. The hand-in then arrives at the destination. `"always"` makes missing cases at the
destination as soon as this porter is within 60 m, even while another player carries them. Existing local records
still prevent duplicates. The log says "waiting for another player to bring unit U" once for the last unit nobody
has handed in yet; the holder's identity is unknown.

Ordinary absent cases are recreated when their hold expires, their holder releases or loses them, or sharing stops.
After release, loss or expiry the other games wait 15 s, so a player carrying a duplicate can claim its hold first.
A disconnected holder's lease expires within 120 s of its last accepted heartbeat. Ordinary recovery uses the last
known world position, or the holder's put-down position. Arrived cases always wait for the destination. A local
case on a shelf or vehicle is kept.

`story_delivered_cargo` (default `"remove"`; requires `share_story_cases`) removes this porter's carried duplicate
of an arrived unit, including the final open unit. It uses the same deletion as a world copy and tells the player
once per unit: "Case already delivered by your group". After removal that unit arrives at the destination as above.
`"keep"` keeps the carried copy and makes no destination copy while any local record exists. Stored records from
a partial delivery are kept. A friend's hand-in never removes a world copy; ordinary holder rules still apply to
units that have not arrived. Hold logs say "held" or "released" only when holder state changes. A normal `casehold`
409 refusal is logged once per unit until a hold or release succeeds; other refusal statuses keep their logging.

The mod writes remembered tags to `story-cases-<save account>.json` in its data folder before removing world
copies. Journal format 3 adds arrivals and reads formats 1 and 2. Its optional `together` mission list stores meetings;
older journals without that list have no latched meetings. Arrivals survive save loads and server restarts, and apply
again after loading an older save while the order is under way. Completing or giving up the order clears arrivals.
Tags remain available after completion or give-up because a later load may use an older save. A quit,
late join or server restart therefore leaves recovery possible. An unwritable recovery file keeps world copies
in place. Failed case creation is retried. Read-only observations, arrival journalling and carried hold renewals continue while gated or in a game event;
creation and removal wait until both clear. A load resets the local observation baseline, suppressing false hand-ins.

`mod/storycases_test.cpp` covers the pure planner and journal ordering. `world/storycases_test.cpp` connects two
and three planners to the real event server with packet loss and reordered pages. It checks that absent open
copies have a holder or a persisted recovery tag, and that each game can finish alone after recovery. Disconnected
holds have a bounded recovery interval; these tests do not claim immediate recreation after a crash. Live
verification of the complete group feature remains open.

### Finishing early

With the case ledger on, the others' hand-ins are not told as unit events, so the units another porter delivered are read from the ledger (`Core::deliveredByOthers`) and counted as not missing, as the told hand-ins were.

`story_early_finish` (default `"allow"`; requires `share_story_cases`; server rule of the same name) decides whether a
shared story order may be handed in with cases missing (`earlyfinish.h`). A hand-in is early when a group the player
chose to complete is a shared story order under way here (two or more cases, one known destination) and at least one
of its open units is neither on the page nor handed in by a friend nor already stored by this terminal. Partial
deliveries, other orders and everything unknown (rows, page, destination, participants, no connection) pass.

- `"allow"`: the game decides; nothing is hooked.
- `"all"`: an early confirm returns to the terminal's menu with nothing handed in, and the player reads "Every case is
  needed: N still missing. You can make a partial delivery." With no other player taking part it passes.
- `"ask"`: with no other player taking part it passes. Otherwise the first early confirm returns to the menu and asks
  the group: "Asking your group to finish early: N cases missing." Every other player with a fresh `caseready` for that
  order reads "NAME wants to finish the order with N cases missing. Hold F10 to agree." and agrees by holding F10 for
  1 s. A cutscene vote on the screen has the key and the line first. Not answering is not agreeing. The asking player
  reads "2 of 3 agreed, 41 s". When everybody who takes part has agreed: "Your group agreed: confirm again to finish."
  The next early confirm within 120 s passes when it misses no other unit than the ones asked for. The permission is
  used up by it; a second confirm of the same hand-in (the page may show one) passes for 15 s. After 60 s: "Your group
  did not agree in time." A new attempt asks again, at most once per 10 s for an order.

Who takes part is counted all the time: a player who leaves, finishes or whose announcement ends stops counting, one
who joins counts. When the last of the others leaves, the player is told to confirm again and is alone. Taken back: at
the timeout, a hand-in of the order, its end, a load, sharing or the rule off, a lost connection. A rule change applies
at once. A player whose own choice is `"allow"` is asked too; with the server's rule `allow` nobody is. One question
per order is answered at a time: a second player's question appears when the first is over. After a server restart
nothing is counted for 15 s, until the others have announced themselves again.

The events `finishask` (value a number that is never used twice, data the missing unit numbers, value 0 takes it back)
and `finishvote` (value that number, data the asking player's party) use the mission id as the key; the server sets the
sender's party, keeps one entry per order and player and refuses older sequences
([World events](../server-api.md#world-events)). Both are repeated (after 2 s twice, then every 5 s; a withdrawal three
times). An older server refuses them: logged once, then `"ask"` behaves as `"allow"` in that session. A player with an
older mod takes part in the order but cannot answer, so a question waits for them until it times out. Log lines start
with `EARLYFINISH`.

`mod/earlyfinish_test.cpp` covers the gate's answer, the question, the votes and the permission;
`world/storycases_test.cpp` runs two and three players over the real event server with loss, duplicates and reordering.
Not run in a game yet.

### Finishing through the story host

With `story_finish="host"`, the player authorised to publish the group's story save hands in, and the others continue
from that save. Cases behave as with `"each"`, at everyone's own destination, so a friend can still finish
independently. Completed orders cannot recreate cases from remembered tags, arrivals or case holds;
unfinished orders keep their recovery information.

The host mod takes its baseline of completed orders from two looks at the order table that agree, and forgets finished work
only when the same orders are missing in two looks in a row. After observing a story order change to Completed, it notes
the order whenever this player publishes the group's story (also while the server rule or the connection is not ready: the
note waits). The notes are written to a small file with the playthrough id, and the next run restores those that are still
completed, so quitting before the capture loses nothing. The capture itself waits for 3 s of quiet gameplay: no menu,
scene, load, setup or private-room transition, with the porter present and no pending save. It requests a native save,
waits for a file strictly newer than the newest one at the request and 2 s of stability, and names that exact file and its
SHA-256 in a local manifest. In the settled private room, the normal end of an order, nothing asks the game to save: a
checkpoint the game wrote there after the completion was seen (a newer file time than the newest one at that moment, the
order still completed, 2 s stable) is the capture. Completions waiting together share one request. Loading screens only
pause it; an order that is no longer completed in two looks (the host loaded an older save) clears pending work and starts
another timeline. Bit 31 "Night" is not in the game's stopping mask, so an ordinary night never blocks a capture; a radio
call (CallingRadio) does, for its few seconds. The host sees "Saved; sending to your group." when the manifest is written, and
"Your group can continue from your save." only after the launcher has written a published file for that file's SHA-256 and
place in the timeline.

The launcher publishes the named file with its completed-order coverage. Launching again forgets nothing by itself: a
manifest not yet published stays while its file is unchanged, and the group's finished save is forgotten only when it
belongs to another playthrough, when the host stops sharing the story ("each player's own story"), or when the mod finds a
covered order no longer completed (the session file lists the covered orders, and the new coverage continues the old
timeline and sequence). A round publishes the covered file first and always runs the ordinary newest-save round after it: a
covered upload does not end the sharing phase, and a failing one never blocks ordinary sharing. The launcher decides
whether it may publish in a background job and tries again with a growing pause. Saves without coverage never announce a
finished order. Guest launchers download (one fixed `.part` file, other leftovers removed), check and re-sign covered saves
into staging outside the active save slots, and keep what they staged and the mod announced across runs, so a staged offer
is neither fetched nor announced again. Each guest sees one notice per publication.

Continuation is offered at the next start of that shared playthrough. Every take of the host's save records its generation,
bytes and place in the timeline, and so does the answer "use my own" to an offered finished save (not Cancel); a finished save
that is not newer than that, or whose generation the server cannot have made yet, is never offered. The finished save stands in
only for a plan that would keep the guest's own save under `host_first`: plans that take or ask about the host's save use the
server's newest save. The first-time start setting asks before taking a later finished save; explicit `story_start` rules still
apply. When the host's finished save belongs to another story playthrough than the one the guest took before, the question
says so ("The host now plays another story playthrough. Continue from its save?"). Taking it uses the existing transaction
and keeps the guest's previous save set in history. Own-story playthroughs and ordinary saves stay separate.
`story_save=off` disables continuation transfer. Earlier servers and launchers keep their existing behaviour.

When the feature stays idle the mod log has one `STORYFINISH` line and the launcher shows one line for: a guest whose start
rule keeps their own save or whose save set is not the group's, a host who plays "each player's own story", a launcher that
cannot confirm it is the server's owner, and a save folder that is missing or ambiguous (two account folders; completions are
still noted).

Live installation, the hold-to-load key and post-load order verification are not implemented. The native save
adapter reports pending work but does not reserve a period in which the launcher can replace an active slot
without racing a game save. Staging therefore always falls back to the next start, including when `manualsave0`
already exists. The host's checkpoint contents after a real story completion remain unverified.
