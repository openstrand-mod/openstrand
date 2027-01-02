# Cutscene vote

How players in the same cutscene skip it together: the rules, the planner in the mod, the server's event and the
guarantees that nobody is left waiting. Engineering reference, for contributors and server hosts. Paths are relative to
the repository root; a file name without a folder is in `mod/`. Configuration keys:
[configuration.md](../configuration.md). Server rules: [server-rules.md](../../hosting/server-rules.md). Status:
[STATUS.md](../../../STATUS.md).

Status: Experimental. The planner, server event and game-thread adapter are connected. Skipping by vote ran with two games
in a game; more than two players, `host` and `each`, a controller and a real network are not checked
([VERIFICATION](../../VERIFICATION.md#cutscenes-together-with-a-vote-to-skip-cutscene_skip)).

- [Rules](#rules)
- [Who is in the group](#who-is-in-the-group)
- [Guarantees](#guarantees)
- [The planner](#the-planner)
- [Game adapter](#game-adapter)
- [The server event](#the-server-event)
- [Ready phase](#ready-phase)
- [Limits](#limits)
- [Tests](#tests)

## Rules

`cutscene_skip` is the player's setting and the host's rule. The host's rule `players` (the default in every preset)
uses each player's own setting; any other value applies to everyone.

| Value | A cutscene is skipped for the whole group when |
|---|---|
| `each` | never by a vote: each player skips for themselves, as without this feature (the player default). It only means nobody votes: the cutscene is still read, so [cutscene follow](cutscene-follow.md) works under it (`tickMode` in `cutscenevote.h`; a server whose rule is `each` is another matter: it drops the plans) |
| `majority` | more than half of the players in it voted to skip |
| `all` | every player in it voted to skip |
| `host` | the host voted to skip; if the host is not in it, more than half voted |

- A single player in a cutscene skips at once, under every rule.
- A vote can be taken back until the group has decided.
- A player who leaves the cutscene, disconnects or is not heard for 45 s is taken out of the count.
- When the required number is reached, every player in the group skips, including those who did not vote.
- A player who enters a cutscene the group has already decided skips at once if their rule is the rule that decided it.
  They never count as a vote for the others.
- `cutscene_vote_seconds` (10 to 120, default 60) is how long a vote waits. When it has run out the vote is withdrawn
  and the player's own skip works, for them alone.
- Players whose rule is `each` say nothing and are not counted.

## Who is in the group

A group is the players whose game is in the same cutscene (the 62-bit key of the game's id for it) and who entered it
within `cutscene_window_seconds` (default 120) of each other. Consecutive entry times closer than the window form one
group; every player computes the same group from the same events. A player in another cutscene, or in this one outside
the window, or in an earlier viewing of it, is not in the group and their votes count for nothing. A cutscene that the
game does not let the player skip is not voted on and is never in a group.

Personal death, faint and return scenes are never entered into the group. While the game state has
`PlayerDied` (bit 42), `PlayerFainted` (43), `KnotSpace` (9), `Faint` (14) or `GameOver` (13), skips belong to
this player alone, as with `each`. The bits follow `mod/ui.h`'s names table (the second word starts at 31).
The configured group rule resumes after these states clear.

Each player entering a cutscene gets a new generation number. An entry of an earlier generation, or an older sequence of
the same generation, is ignored.

## Guarantees

Each guarantee has a test and a mutant ([Tests](#tests)).

| Guarantee | What happens |
|---|---|
| Holding skip for 3 s | The glue reports the held input separately; after 3 s the game's skip is triggered for this player alone, under every rule. They leave without a vote. |
| Lost server connection | When the glue says the connection is lost, or nothing was heard for 15 s, the rule is `each`: the game's own skip works. |
| Refused skip | The planner permits three requests; the game adapter caps native attempts at two per occurrence. After failure the player's own skip works. |
| Vote expiry | After `cutscene_vote_seconds` the vote runs out; the player's own skip works. |
| Cutscene end | Leaving the cutscene clears its votes; seeing it again starts a new generation and counts nobody from the earlier viewing. |
| Alone | A player with nobody else in the group has their own skip at once. |
| Disconnects | A player not heard for 45 s, or named gone by the glue, leaves the count. |

## The planner

`cutscenevote.h` is pure: no game, no I/O. The glue passes the game's facts in and applies what `Vote::step` returns.

| Call | Meaning |
|---|---|
| `Vote::enter(id,kind,skippable,now)` | The game enters a cutscene. `id` is the 64-bit hash of the game's identity for it; `kind` is movie, realtime or acting. Entering another cutscene leaves the first. |
| `Vote::leave(id,why,now)` | The game leaves it (ended or skipped). |
| `Vote::vote(id,skip,now)` | The player pressed skip (true) or took their vote back (false). Ignored for a cutscene this game is not in. |
| `Vote::holdSkip(down,now)` | The separate hold-to-skip input is down or up. Held for 3 s it skips alone. |
| `Vote::ready(id,view,now)` | Optional: `Go` or `Wait` before a cutscene may start ([Ready phase](#ready-phase)). |
| `Vote::hear(answer,now)` | The server's events, as read by the courier. |
| `Vote::step(view,now)` | Returns the events to say, a skip to trigger, whether the game's own skip may act, the vote counts, the HUD text and log lines. |
| `Vote::apply(step,ops,now)` | Sends, logs, shows and triggers; false when the game refused the skip. |

`Policy::read` takes the server's rule from its policy answer (`GET .../coop/policy`, about every 10 s) and
`Policy::settings` combines it with the player's own choices. Without a good answer for 60 s, `players` applies.

`Step::allowLocalSkip` tells the glue what to do with the player's skip input: when true the game's own skip acts;
when false the press is a call to `vote`.

## Game adapter

`cutscene_game.*`, `cutscene_native.cpp` and `mod_runtime_cutscene.cpp` connect the planner to the serialized game
callbacks. The player default is `each`; without group play this default does no adapter sampling or network work.
The server rule uses the existing policy reader, and cutscene events use the existing event courier.

- Movies use the resource UUID read from GameMovie. A movie without a readable UUID leaves native input alone.
- A universal scene/player root listing playing real-time sequences is unproven. Real-time and acting segments use
  `story-order-segment-fallback`: a deterministic hash of the last observed main/sub order state change, the segment
  ordinal since gameplay and the kind. Before any observed order change the order hash is zero. Matching assumes
  both players observed the same story changes and segment boundaries; this is weaker than resource identity.
- A dedicated bit in the 62-bit wire key separates fallback identities from UUID identities. Every load, kind
  change and observed resource change starts a new segment and local occurrence. The conditional master traversal
  can detect resource changes but is not used to assert which real-time sequence is the scene.
- A new fallback segment counts only once it held `Identify::SettleMs` (500 ms); until then the scene before it stays
  (or none). Live, one game of two sampled a one-frame fallback state between a load and a movie: it took a segment
  number in that game only and every later fallback id of the chain differed, so no vote could be counted. Movies count
  at once (their id is the UUID). Test `settle()` in `cutscene_game_test.cpp`, mutant `CUTGAME_SETTLE`.
- Only a non-`each` rule needing a vote installs instance-owned copies of the DemoPause and MovieMenu vtables.
  Update slot 14 checks the skip-state class and clears exactly request bit 1 before native consumption, converting
  the request to a vote. Every update still calls the original. The deleting destructor restores the original table
  before the object dies. Exit, replacement, load and rule changes restore live tables too. A failed check leaves
  native input available under `each` and logs once. No executable bytes are patched.
- **F10** is a separate hold-to-skip input: hold it for 3 s to skip alone. It uses the same scripted-key reader as the
  other mod keys. The transient OnSkip bit does not measure a hold.
- The trigger checks the current identity, occurrence, scene and policy, opens DemoPause with `0x3112570`, waits
  for DemoPause or MovieMenu, then queues the game's OnSkip (`0x327b090`). It makes at most two native attempts per
  occurrence. It never writes the consumed byte `0x7be630a`. Credits, loads, dialogue choices and an observed
  NotSkippable policy prevent dispatch. Native authored skip checks still apply when the policy is unknown.

The planner's text uses the existing common-telop HUD API. The host bit comes from the server's acknowledgement of
this player's cutscene event. A full event snapshot removes previously heard parties absent from it. Nearby-roster
departures do not prove disconnection: the relay also removes a player whose pose is hidden by a cutscene. Explicit
cutscene leaves and the planner's timeout cover those departures.

The existing `puppet.ui` command gate accepts `cutvote state <stamp>` and `cutvote skip <stamp>`, with a trailing
newline. State reports identity source, id, occurrence, skippability, local-skip permission and native attempt count.
Skip asks the same trigger directly for a one-game test; it does not create a group vote.

## The server event

Kind `cutscene` of [world events](../server-api.md#world-events). The mod says its state when it changes, twice more
within 4 s, and then every 5 s while it is in the cutscene; it says its leave for 30 s. The server keeps one entry per
cutscene and player, sets the player's number as the party, and tells the readers which sender is the owner of the
server (the host). Entries expire after 2 minutes, are not saved with the world and are never exchanged with linked
servers.

## Ready phase

`cutscene_together` (off by default) lets the glue ask `ready(id,...)` before a cutscene may start. The answer is `Wait`
while players near (the glue's count) have not said they are ready or in, for at most `cutscene_vote_seconds`. It
answers `Go` at once when the setting is off, the rule is `each`, nobody is near, or the connection is lost. The mod
does not use it unless the glue asks.

## Limits

- Unknown: native adapter behavior across movie/menu reconstruction, special scenes and different player histories,
  the HUD's visibility during playback, and a universal real-time sequence root. A simultaneous-start barrier is
  not connected; `cutscene_together` remains a planner setting.
- The server cannot tell a forged state from a true one beyond one vote per player: a player who says a decision for a
  cutscene before others enter can make a later joiner with the same rule skip.
- Players with different rules each count for themselves.
- A group never covers a player who is elsewhere, so a player who walks into the cutscene late and alone skips alone.

## Tests

- `cutscene_game_test.cpp`: fallback identity, resource/load segmentation, fake-memory vtable ownership, replacement,
  destruction, request filtering, reentrancy, allowed/held input, and the bounded trigger with stale-occurrence,
  loading, choice and policy checks. Run `make -C mod cutscene-game-test`; its `CUTGAME_*` mutants must fail.
- `cutscenevote_test.cpp` (mod): every rule, every guarantee, joins, leaves, late joiners, hostile and reordered
  events, a server restart, and a simulator of two and three games over a lossy, reordering link. Run
  `make -C mod cutscenevote-test`; its mutants (`CUTSCENE_*`) must fail.
- `cutscene-config-test` (mod): the configuration keys and their mutants.
- `world/cutscenevote_test.cpp`: validation, order, limits, expiry, the rule, the host flag, a kick and the planners on
  the real server. Run `make -C world cutscenevote-test`; mutants are in `world/test_mutants.py`.
