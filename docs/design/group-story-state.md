# The group story state

Design for one document that says what a group's story co-op is doing now: who is on which order, who is ready, what is
waiting and on whom, which questions are open and until when, and what a player can do next. Engineering reference, for
contributors and anyone building a display (an in-game panel, the dashboard, an overlay). Status: Released in v0.3.7
(2026-12-06), Experimental: the builder, the mod's snapshot, the server's `GET .../coop/story-state` and the replay tools are built
with game-free and fake-world checks; the story cards and the group panel ([story-panel](../reference/features/story-panel.md)) and the group menu read it; the display was run in the game in part (2026-12-05, [STATUS.md](../../STATUS.md#story-panel)); the endpoint was checked against a fake world only.

- [Why one document](#why-one-document)
- [Where it is built](#where-it-is-built)
- [Players](#players)
- [The document](#the-document)
- [Order names](#order-names)
- [Blockers](#blockers)
- [Options](#options)
- [Decisions](#decisions)
- [Freshness](#freshness)
- [Reading it](#reading-it)
- [Replay and recording](#replay-and-recording)
- [Tests](#tests)
- [Not yet](#not-yet)

## Why one document

The story features each keep their own state: the announcements of who is under way or at the destination
(`mod/storycases.h`), early-finish questions and answers (`mod/earlyfinish.h`), cutscene votes (`mod/cutscenevote.h`),
the host's group save (`mod/storyfinish.h`) and the story units of the [case ledger](case-ledger.md). Each shows its own
line in the game. A display that wants "why can't we finish?" has to ask all of them, and would derive the answer
differently from the next display. The group story state derives it once, in one game-free builder
(`world/storystate.h`) that the mod and the server both compile, and every display reads the result.

## Where it is built

`world::storystate::build(Inputs)` takes facts with times in the producer's own milliseconds and returns a `State`;
`document(State, now, wall)` writes the JSON. Nothing in the builder reads a clock, a file or the game.

| Producer | Facts | When |
|---|---|---|
| Mod (`mod/mod_runtime_storystate.cpp`) | its own order table (story orders under way, their number, category and localized name from `mod/ordernames.h`, units, delivered rows, destination known or several), what it announces, the announcements heard, its own and the others' early-finish questions, answers and permissions, the cutscene it is in with the tally, the host's save in progress, the ledger's story units, its effective rules, the server connection | at the end of each story look: 1 Hz on the game thread, published whole (copy on write) for any other thread |
| Server (`world/dashboard.cpp`, `World::storyStateRead`) | the events `caseready`, `finishask`, `finishvote` and `cutscene` it keeps, the ledger's story units, the player list, its policy | at each read |

The server sees every player's announcements but no game's order table: its orders have no unit count, no destination
and no "here". The mod sees its own orders exactly and the others only through what they announce.

## Players

A player is named by their **party**: the number the server puts on every event of their (`supplyParty` in
`world/world.cpp`, `partyOf` in `storystate.h`: a 52-bit FNV-1a hash of their player id). A document never carries an
account, a player id, a token or an address. Names come from the server: in the server's document every player has
one; in the mod's, only players whose name the mod was told (an early-finish asker, a ledger case's holder).
`players[]` lists the names known; `me` is the reader's own party (0 when unknown).

## The document

Format 1. Top level:

| Field | What |
|---|---|
| `format` | 1 |
| `source` | `mod`, `server`, `replay` (a [replay](#replay-and-recording)) or `none` (the mod before its first story look) |
| `at` | wall clock of the read (ms since 1970) |
| `revision` | counts changes of the state (not of the clock); the server adds `version` and `changed` ([Reading it](#reading-it)) |
| `epoch` | the server's epoch (the server's document) |
| `me` | the reader's party |
| `rules` | `story_cases`, `story_finish`, `story_early_finish`, `story_save`, `cutscene_skip`, `cargo`, `known`, `age_ms` (how old the mod's last good policy read is) |
| `players[]` | `party`, `name`, `you`, `host` |
| `orders[]` | one per story order known here or announced ([below](#orders)) |
| `decisions[]` | open questions ([Decisions](#decisions)) |
| `blockers[]` | `code`, `mission` (null: global), `detail` ([Blockers](#blockers)) |
| `options[]` | `id`, `mission`, `enabled`, `decision` (an index into `decisions`), `input`, `why`, optional `missing`, `expires_s` ([Options](#options)) |
| `health` | `server_ok`, `sharing`, `loading`, `announcements_refused`, `finish_refused`, `stale_sources` |

### Orders

`mission`, `kind` (`main`, `sub`, `unknown`), `number` (the order's DisplayNo, null when unknown), `category` (`main`,
`sub`, `standard_delivery`, `standard_collection`, `race`, `firing_range`, `unknown`) and `name` (the localized order name
when it was found, null otherwise), `here` (this game has it under way), `shared`, `destination` {`known`, `multiple`},
`units` {`total` (null when unknown), `delivered_here`, `delivered_group`, `missing`, `pick_up` (a friend handed them in, and this player's own copies still lie at the destination)}, `participants[]` {`party`, `name`,
`you`, `status` (`under_way`, `ready`), `stale`, `heard_age_s`}, `ready` {`count`, `of`, `latched`}, `finish` (the rule),
`by_itself` (true and only then: a friend's hand-in finishes it here too, [one hand-in](one-hand-in.md))
and `cases[]` (the ledger's story units: `id`, `unit`, `where`, `holder`, `holder_name`, `mine`, `delivered_by`,
`delivered_by_name`, `changed_age_s`). Caps: 32 orders, 64 units and cases an order, 64 players, 16 decisions; a document
is meant to stay under 8 KiB.

### Order names

The number is the order resource's DisplayNo (`+0x40`) and the category its `+0x46` byte (game_offsets.md, "Orders").
The name is a `LocalizedTextResource` (`vtable` image`+0x3c1e730`, text at `+0x20` and its length at `+0x28`) on the same
resource, but its member offset (`NAME_OFF`) is not established. `mod/ordernames.h` searches the resource's first 0x200
bytes for 8-byte pointer members whose target has that vtable, reads each text (at most 1024 bytes, UTF-8 or UTF-16,
detected) and takes the **first** candidate that yields a text as the name (`mod/ordernames.h`'s `NameOffset`, 0 for
"scan", pins the established member); every candidate with its offset, length,
encoding and text is logged by the lab verb `puppet.storyview orders` (with `puppet_probe`, refused in a release build).
One live run fixes `NAME_OFF`. Numbers, categories and names are cached per mission id and mission-system generation and
are read again after a load. A game reports the text on its readiness announcement (`caseready`), and the server keeps
what the mod reports: its document then has the same number, category and name without reading a game.

## Blockers

What stops an order (or everything) from finishing now. Global (`mission` null): `server_unreachable`, `rule_off`,
`loading`, `older_server`, `host_save_pending`, `cutscene`. Per order:

| Code | When | `detail` |
|---|---|---|
| `multiple_destinations` | the order has several goal points | |
| `no_destination` | its destination was never read | |
| `not_shared` | it is not shared | `reason`: `single_case`, `sharing_off` |
| `missing_units` | units not delivered here, by the group or carried by this player | `units` |
| `other_porter_holds_case` | another player holds a missing unit | `units`, `players` |
| `waiting_for_players` | `story_finish` together, not latched, two or more players, not all at the destination | `players` (not ready), `ready`, `of` |
| `not_at_destination` | this player is not at it | |
| `decision_open` | an early-finish question waits for answers | `players` |
| `stale_announcement` | a player's announcement is older than 30 s | `players` |

## Options

What the reader can do, each `enabled` or not with a `why`:

| Id | What | `input` |
|---|---|---|
| `answer_yes` | agree to another player's early-finish question | `F10 hold 1 s` |
| `confirm_again` | the group agreed: confirm at the terminal again before `expires_s` | |
| `skip_cutscene_vote` | vote to skip the cutscene | `skip` |
| `skip_alone` | skip it for this player only | `F10 hold 3 s` |
| `go_to_destination` | go to the order's destination | |
| `wait_for_ready` | at the destination: wait for the others | |
| `finish_now` | finish with what is delivered | |
| `finish_early_ask` | ask the group to finish early (`why`: `asking`, `server_unreachable`) | `confirm at the terminal` |
| `partial_delivery` | hand in what this player has | |

## Decisions

| `type` | Fields |
|---|---|
| `early_finish` | `mission`, `asker`, `asker_name`, `nonce`, `missing_units`, `votes[]` {`party`, `name`, `answer` (`yes`, `pending`)}, `agreed`, `of`, `mine` (`asker`, `answered`, `can_answer`, `not_asked`), `started_age_s`, `deadline_at`, `deadline_s` |
| `early_finish_permit` | `mission`, `mine`, `deadline_at`, `deadline_s` |
| `cutscene_skip` | `key`, `rule`, `total`, `votes`, `required`, `voters`, `host_in`, `decided`, `mine` (`can_vote`, `voted`, `not_in`), `deadline_at`, `deadline_s` (null when unknown) |
| `host_save` | `state`: the host is saving the group's checkpoint |

A deadline is kept absolute in the state (when the question was asked plus 60 s, or when the permission ends);
`deadline_s` and `deadline_at` are computed at the read, so a document read late counts down correctly.

## Freshness

| Source | Fresh for | Then |
|---|---|---|
| A readiness announcement | 120 s after it was said | dropped (the sender left, loaded or lost the server) |
| | 30 s (three missed 10 s heartbeats) | still counted, `stale` true and the blocker `stale_announcement` |
| An early-finish question | 60 s | dropped |
| A cutscene vote (server) | 45 s since the player's last state | out of the count |
| The mod's policy read | 60 s | `health.stale_sources` has `rules`; the last known rules apply |

## Reading it

- **Mod:** `mod_status` field `story_state`; the lab's `puppet.storyview` (with `puppet_probe`): `print 1` logs the
  document as one `STORYSTATE` line, `replay FILE` shows a recorded file instead of the live state, `live 1` ends it.
  `facts 1` logs the read-only fact diagnosis and the mirror's decisions; `set NAME VALUE` is the lab's one-fact
  acceptance setter (the game's own boolean setter and readback, refusing a name not on the allow-list, a value out of
  range, or a fact the game does not take).
  Debug menu: World, time and weather, **Story: log the group story state** and **Story: end a story state replay**.
- **Server:** `GET .../coop/story-state` ([server API](../reference/server-api.md#route-challenges-collections-and-live-web-dashboard)),
  with the dashboard's credentials and rule: the owner, and under `dashboard=players` a player of the server who is not
  banned; `dashboard=off` refuses everyone. A public server keeps the dashboard the owner's unless its host says
  otherwise. The answer adds `version` (epoch and revision) and `changed`; `?since=VERSION` answers
  `{"format":1,"version","revision","changed":false,"wait_ms"}` while the group's state is unchanged. The revision is
  counted over the group's state, the same for every reader, so the clock and reads alone never change it. With the rule
  `cargo` off the orders are empty (the story events are refused then).

## Replay and recording

A session is a JSON Lines file, one frame a line: `{"t":MS,"state":DOCUMENT}`, `t` the milliseconds since the first
frame, never going back; empty lines and lines starting with `#` are skipped; a frame's state must be format 1.
`tools/story_state.py serve FILE` answers `GET /coop/story-state` from such a file as the server would (frames in time
from the first request, `since` included); `tools/story_state.py record URL TOKEN FILE` writes one frame for each
changed document of a server. The mod shows the same files in the game (`replay FILE`). The goldens in
`world/testdata/storystate/` are ready-made states.

## Tests

- `world/storystate_test.cpp` (`make -C world storystate-test`, mutants with `storystate-mutants`): 17 golden documents
  for the scenarios a display must show (no order, a shared order, together waiting / not there / everyone there /
  alone, an early-finish question asked, to answer, answered, the permission, the rule `all`, a cutscene vote, the host
  saving, the server offline, stale and older server, not shared, the server's view), revisions, replay frames, and the
  server's endpoint through its HTTP front (who may read it, what it shows, `since`); 11 mutants.
- `mod/test_story_state_group.py`: three fake games on one order through the real server; the documents on both sides
  (including the number, category and name the fake game reports and the server keeps), replay, live and print; 2 fake
  mutants.
- `mod/ordernames_test.cpp` (`make -C mod ordernames-test`, mutants with the same target): the number, category and
  state/result fields, the name scan (UTF-8 and UTF-16, the first member, a wrong vtable, the 0x200 bound, an oversized
  length, a null text), the per-(mission, generation) cache and fail-closed reads; 8 mutants.
- `tools/test_story_state.py`: the replay server and the recorder.

## Not yet

- The name member offset is not established yet; the reader's first-candidate rule is a hypothesis until
  `puppet.storyview orders` confirms it in one live run (a wrong pick shows as the wrong text, never as a crash).
- Player names in the mod's document come only from early-finish questions and the ledger; the readiness announcements
  carry none.
- Orders a game has not shared (a single case, sharing off) appear only in that game's document.
- Guests' progress beyond what they announce: the server knows no game's order table.
- Boss fights and their participants are not in the document.
- The cutscene vote's deadline is given by the mod only: it counts down this player's own vote, or, before they have voted,
  the first vote the others cast (`deadline_s` null while nobody voted, and in the server's documents). `voters` and
  `me` are the same server parties as `players[].party`; the mod learns its own from the event answer's `you`, and the
  voters' names from the `name` the server puts on each cutscene event.

## Facts (B5)

When the server holds story facts (kind `fact`, `docs/reference/features/story-facts.md`), the state document gains `facts`:
`known` (facts held), `set` (of them true or above zero), `of` (the list size, 158) and a digest in the stable key. It is a
complement to the checkpoint, not a replacement: the checkpoint moves a save, the facts keep the allow-listed ones equal live.
