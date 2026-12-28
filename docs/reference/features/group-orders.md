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

An order is shared by the players who were there when it was taken (`grouporders.h`):

- A standard order (a repeatable delivery or collection; never a main or sub order) this porter takes at a terminal
  starts a **party**: the start is said to the server ([Orders taken together](../server-api.md#world-events)) with a fresh
  party number and where the porter stands. An order under way when the game loads starts none.
- A game whose porter stands within 30 m of that place, within two minutes of the start, with the same order available
  in their own world, takes it on too with the game's own start request and is in that
  party; the game makes their own cargo for it. The info log says "A porter here took this order: it is under way for you
  too. Give it up to go alone." A start the game does not show within 15 s is dropped.
- A unit anyone of the party hands in is marked delivered in the others' games (the row's packed word and the cargo's two condition values, then its state; only a row still not delivered),
  and their copy of that cargo lying in the world is removed (never one on a porter).
- A success said by anyone of the party completes the order in the others' games (the game's success request); a
  give-up by the one who took it gives it up in theirs; a member who gives up leaves the party alone, and is not taken
  back into it.
- Each game decides about its own world only: a start only for an order available there, a unit only for a row of the
  party's order under way there, an end only for the party's order under way there. Nothing done for the party is said
  back. A load leaves every party (they are kept in memory only). Nothing is written to the save but through the game's
  own requests and the unit rows.

Requires `online_server`, `strand_token`, `game_thread` and `puppet_probe`. The launcher writes it when the server gives a
notice token. It uses the same courier as `group_enemies` (one read of `…/coop/events` every 2 s). A server whose rule `cargo` is
off refuses the events and the log says so once. Log lines `GROUPORDER`. Tests `grouporders_test.cpp` (leader,
member, who joins and from where, a refused or stuck start, a load; mutants ECHO, FAR, STALE, NOT_MINE, MEMBER_FAIL,
UNIT_ANY, REJOIN, OLD_START, STATE in `test_game_thread_mutants.py grouporders`), `groupevents_test.cpp` (the extra
fields), config mutant CONFIG_GROUP_ORDERS.

What a live run must check: that the start request takes an order on in a second game whose porter stands at the same
terminal (the request worked live from another game, 2026-11-12); what the joiner's game makes of the cases it
lays out; a unit handed in by one player marked delivered in the other's game and that copy gone; the success reaching
the other game; the leader's give-up; and that nothing is told twice.

## Shared story cases

The cases of a main or sub order that several players have under way are kept by the server's case ledger
([group-cargo.md](group-cargo.md#the-case-ledger-case_ledger), [design](../../design/case-ledger.md)): each unit is one
object for the whole group, taken by one porter and delivered once. Every player must already have that same mission
under way in their own save. Different story points stay separate.

`share_story_cases` (on by default with `case_ledger` and `group_orders`, otherwise off; `false` opts out) is the gate that
tells the ledger which orders are shared. The mod shares an order when it is a main or sub order under way here, has at least
two cases and one delivery destination, and is not completed. Each look it gives the ledger the shared orders, their
delivered rows and their destination. Without the ledger (`"case_ledger":false`) no story case is shared: each game keeps
its own cases and nothing is removed or made. The finish choices below and the readiness announcements still work.

The host's [story rules](../../hosting/server-rules.md#presets-and-settings) may set sharing, the finish style and the
early-finish rule for the group. Each rule defaults to `players`, using the player's setting. `story_cases=on` needs no
local sharing setting but still requires `group_orders`; `off` stops sharing. The mod reads policy every 10 s. An
unreadable answer keeps the last good one until it is 60 s old; after that, before any good answer, and for a rule the
server does not know, `players` applies. The story cargo choices `story_take_cases`, `story_last_case` and
`story_delivered_cargo` and the transport they chose between were removed in v0.3.5.

Completing or giving up an order here changes only this save's story. The mod never sends or applies a story start,
success or failure, and never writes story unit rows. Every player hands in their own full requirement at the terminal,
including cases their friends delivered, through the game's own delivery and story sequence.

`story_finish` (default `"each"`; requires `share_story_cases`) chooses how the group reaches the hand-in.
`"each"` keeps independent finishing. `"together"` waits for every participating porter to stand within 60 m of their own
destination. Participation means a fresh announcement that the same order is under way; players who never take it do not
count. Every sharing game announces participation, including games using `"each"`, so the finish style can change during
play. `"host"` uses the continuation offer below. `"one"` finishes an order for everyone who has it when one player hands it
in; it is the one exception to the paragraph above ([one hand-in for everyone](one-hand-in.md)).

The `caseready` event uses the mission id as its key. The server assigns the player party; value 0 withdraws, 1 means under
way and 2 means ready. Positive sender sequences reject duplicate and reordered states; server stamps reject reordered read
pages. Announcements renew every 10 s and expire locally after 120 s, using the server's event age. Leaving the
destination changes ready to under way. Ending the order, loading, disconnecting or stopping sharing withdraws
participation or lets its lease expire. Server epochs discard leases. An older server's unsupported-kind refusal disables
these announcements for the session, logs once that `each` applies, and keeps independent finishing available. A
cargo-policy 403 remains retryable when the server enables cargo again. Peers without announcements do not count.

With `"together"` the info log says "R of N players are at the destination. Waiting for the others." once per count change,
then "Everyone is here: hand in now." once when everyone is ready and at least two players participate. The game latches that
meeting for this order: walking away, disconnecting, finishing first, changing the finish rule or a loading screen (a private
room, fast travel, the order's own scenes) cannot undo it; only the order's end clears it, and a restart of the game does. With one
participant the game behaves as `"each"`. The game's own confirm remains available throughout ([unless early finishes are held
back](#finishing-early)): a player may finish a Min 1 order early.

`mod/storycases_test.cpp` covers the tracker, the announcements and the server rules. `world/storycases_test.cpp` connects
two and three trackers to the real event server with packet loss and reordered pages. The cargo is tested with the ledger
(`caseledger_test.cpp`, `world/cases_test.cpp`, `test_cases_group.py`).

### Finishing early

The units another porter delivered are read from the ledger (`Core::deliveredByOthers`) and counted as not missing. Without the ledger no hand-in of another player is known here.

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
  The group's rule is everyone who takes part: **a friend who declines ends the question at once** ("A friend declined:
  your group did not agree to finish early."), because the agreement can no longer be reached; nothing is permitted,
  and a new attempt asks again after the 10 s gap. Declining is possible on the dialog below; the key only agrees.

Who takes part is counted all the time: a player who leaves, finishes or whose announcement ends stops counting, one
who joins counts. When the last of the others leaves, the player is told to confirm again and is alone. Taken back: at
the timeout, a hand-in of the order, its end, a load, sharing or the rule off, a lost connection. A rule change applies
at once. A player whose own choice is `"allow"` is asked too; with the server's rule `allow` nobody is. One question
per order is answered at a time: a second player's question appears when the first is over. After a server restart
nothing is counted for 15 s, until the others have announced themselves again.

The events `finishask` (value a number that is never used twice, data the missing unit numbers, value 0 takes it back; this
is also how the asker withdraws, which closes the friends' dialogs) and `finishvote` (value that number, data the asking
player's party, and a second number `1` when the answer is no) use the mission id as the key; the server sets the
sender's party, keeps one entry per order and player and refuses older sequences
([World events](../server-api.md#world-events)). Both are repeated (after 2 s twice, then every 5 s; a withdrawal three
times). An older server refuses them: logged once, then `"ask"` behaves as `"allow"` in that session. A player with an
older mod takes part in the order but cannot answer, so a question waits for them until it times out. Log lines start
with `EARLYFINISH`.

#### Dialogs (`story_dialogs`)

With `story_dialogs` (on by default with the split story cargo; `"story_dialogs":false` or `story_dialogs=0` in
`launcher.ini` turns it off) the two sides of a question are questions: cards of the [overlay](overlay.md#questions), or, where it cannot draw, dialogs
of the game's own common dialogue (`storydialog.h`), opened without a pause, with the buttons in one row (LEFT and RIGHT to choose, ENTER to confirm).
The group menu's **Story** page answers the same question. In the game's dialogue:

- A friend asks: "NAME wants to finish ORDER early: N cases not delivered. Agree? (41 s)" with **Agree**, **Decline** and
  **Later**. The game focuses the last button when the dialog opens, so ENTER alone is Later (the safe answer); LEFT
  once and ENTER declines, LEFT twice and ENTER agrees. Later (or backing out) closes it and keeps the question pending; a tap of F10 (shorter than the 1 s hold)
  opens it again, and holding F10 still agrees. The seconds in the title are rewritten once a second where the game takes
  it. Where the order is called by name or its missing cases are placed, the line says so (the mod has no catalogue of
  either yet, so it says "the order" and leaves the place out).
- The asker confirms at the terminal: instead of returning to the menu with nothing to see, "Waiting for your friends: 1
  of 2 agreed (41 s)" with **Withdraw** (takes the question back: the friends' dialogs close and nothing is
  permitted) and **Keep waiting** (focused on open; closes it; confirming again at the terminal opens it again). While the
  terminal's menu is up the dialog does not open (seen live): the caption "Asking your group to finish early: 0 of 1
  agreed, 58 s. Hold F10 to withdraw." serves there, and holding F10 for 1 s withdraws; the dialog opens once the menu
  has closed.

A dialog never opens over a cutscene, a loading screen, Game Over, the pause menu or another menu: it waits, in order,
and one is up at a time. While a dialog is up its caption is not shown. The two handler slots the
dialogue needs are put back as soon as it closes and when the mod unloads. The game is not paused, so its own controls
still read the keys: from the open until the dialog has closed and Esc, Enter, Space, Backspace and the mouse buttons have
been up for 250 ms, the mod holds the game's input lock on the player's controls (the same hold as the mod's own menus,
`dialog.h`), so the Esc that backs out of a dialog does not also open the pause menu. If a pinned function differs, the
questions stay captions and the key.

`mod/earlyfinish_test.cpp` covers the gate's answer, the question, the votes and the permission;
`world/storycases_test.cpp` runs two and three players over the real event server with loss, duplicates and reordering,
and three fake games with dialogs (ask, two dialogs, one agree and one decline, the question ends for all; a withdrawal
closes the friends' dialogs); `mod/storydialog_test.cpp` covers the dialog layer. Not run in a game yet.

### Finishing through the story host

The launcher does not offer `story_finish="host"` until this is ready: its list, the server-rule screen and the play styles have only `each` and `together`, and a `launcher.ini` that says `host` reads as `each`. The server and the mod keep the code (lab and tests can still set it). With it, the player authorised to publish the group's story save hands in, and the others continue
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
