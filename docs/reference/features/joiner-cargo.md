# Joiner cargo

What happens to the host's cargo in a joining player's game. Engineering reference. Paths are relative to the repository
root; a file name without a folder is in `mod/`. Design and the reasoning: [docs/design/joiner-cargo.md](../../design/joiner-cargo.md).
Configuration keys: [configuration.md](../configuration.md). The server's rules: [server-rules.md](../../hosting/server-rules.md).
Status: [STATUS.md](../../../STATUS.md); not yet run in a game.

Configuration: `joiner_origin`, `joiner_generation`, `joiner_cargo` and `joiner_restore_key` (the launcher writes the first
three); server rules `joiner_cargo`, `joiner_cargo_fallback`, `joiner_cargo_gear`, `joiner_cargo_timeout_seconds`.

## The problem

On a player's first join of a shared story the launcher starts their game from the host's save, so their game already
holds a copy of the host's loose cargo. The case ledger does not know those items (`adopt`), so nothing tracks them and the
group gets duplicates.

## What happens

1. The launcher knows when a start loads the host's save as taken (`Store::hostGeneration` in `launcher/playthroughs.cpp`,
   true only while the playthrough is still that copy) and writes `joiner_origin` (`host-save`) and `joiner_generation` to
   the mod's config. Later joins from the player's own save write nothing.
2. The mod's first `hello` carries the origin and generation. The server (`world/cases.h`, `joinerHello`) keeps one marker
   per account and generation, so only the first hello of a generation can ever put anything aside. A hello without an
   origin, or a repeat of the same generation, never does.
3. The server's rule decides, per item of the hello that has no id or tag (units of orders and gear are never touched unless
   `joiner_cargo_gear` is `aside`):

| Rule `joiner_cargo` | Effect |
|---|---|
| `host` | Nothing is put aside (the behaviour before this feature). |
| `order` | Everything untagged is put aside; story cargo and gear stay. |
| `merge` | Only untagged items that match a case the ledger holds for another player are put aside. |
| `ask` | The game asks the player (below). The player's own standing answer, if set, answers it. |

4. Put-aside items go to the player's stash on the server (`world.json`) before the answer is sent. The answer marks each
   such item `aside`; the game deletes them only after it has applied the answer and then tells the server (`confirm`).
   A dropped answer deletes nothing; the next hello replays the same answer for the same items and never stashes twice.
5. Caps: 64 batches, 100000 items per account; a full stash puts nothing aside and logs a warning.

## The question

With the rule `ask` and something to put aside, the server answers the first hello with a question (how many items, how
many each answer would put aside, the seconds left). The mod holds those items out of every report and shows the game's own
question (`joinerask.h`, `storydialog.h`; a [card of the overlay](overlay.md#questions), else the game's dialogue): **Put it aside**, **Only what they carry** (left out when the others carry
none of it) and **Keep it**. Gear is not counted: weapons and equipment, and whatever sits in a gear place on the body, such as the
spare boots on their clip, so a friend who joins at the first steps of a new story is asked nothing. Keep it is the last button, the one the game focuses, and backing out only asks again after 15 s. The question
ends with the answer, with the time running out (`joiner_cargo_timeout_seconds`, then the rule's fallback
`joiner_cargo_fallback`, with a notice), or when the player's other game of the same account answers first. A reload during the
question asks again and repeats nothing. If the game's dialogs are off or refused, the fallback decides at once.

The player can answer in advance with the launcher's setting Host's cargo in my game (`joiner_cargo` in launcher.ini:
`ask`, `host`, `order`, `merge`; the Group settings page, personal).

## Getting items back

Items put aside are kept for good. Press F9 in the game (`joiner_restore_key`, 0 turns it off) and the server turns the
confirmed batches back into cargo on the player's back, with their condition and amount; a batch given back is erased. What
lay in a private locker goes back into that locker, and gear goes to the place on the body it was worn at when that is known. The
game makes the items through the normal ledger (a notice says how many). The caps of the ledger apply; what does not fit
stays in the stash.

## Tests

- Server: `world/cases_test.cpp` (marker, stash, restore, rules, question, HTTP front), `world/policy_test.cpp`.
- Mod: `mod/caseledger_test.cpp` (end to end against the real server store with a fake world), `mod/joinerask_test.cpp`,
  `mod/unit.cpp` (config).
- Launcher: `launcher/core_test.cpp`, `launcher/playthroughs_test.cpp`, `launcher/owner_rules_test.cpp`,
  `launcher/options_text_test.cpp`.
- Live: `dskit smoke joinercargo` (two games; see `tools/dskit/kit/joinercargo_smoke.py`).
