# Joiner cargo and cargo without a GUID

Design for group play through the OpenStrand server. Engineering reference, for contributors. Status: the joiner part
(the marker, the stash, the four rules, the question, the way back) is built and not yet run in a game (2026-12-14);
the ground items without a GUID are planned and not built. See [Joiner cargo](../reference/features/joiner-cargo.md) for
what is built. The document covers two gaps in the [case ledger](case-ledger.md): cargo that a joining player gets twice,
and ground items that have no stable key.

- [Summary](#summary)
- [How the duplicate arises today](#how-the-duplicate-arises-today)
- [Who sees it](#who-sees-it)
- [Options for joiner cargo](#options-for-joiner-cargo)
- [Ground items without a GUID](#ground-items-without-a-guid)
- [Settings and defaults (owner decisions)](#settings-and-defaults-owner-decisions)
- [Effort](#effort)
- [Unknowns and the checks that settle them](#unknowns-and-the-checks-that-settle-them)

## Summary

- The duplicate is not made by the server's `adopt`. It is made by the launcher: on a player's first join of a shared
  story the game is started from the host's save, so the joiner's game already holds the host's carried and stored
  cargo. `adopt` only means the ledger does not know those items, so nothing removes them.
- The ledger never turns an `adopt`ed item into a case (`world/cases.h:535-562` creates no case). The copy stays
  private to the joiner's game until they set it down; then it is a second, unrelated case.
- Later joins use the joiner's own playthrough and do not repeat it.
- Ground records that were never set down in a session (no GUID, no ledger case) are in every game loaded from the same
  save and are never matched, so each game keeps its own copy.

## How the duplicate arises today

**1. The joiner starts from the host's save.** `joinStory` reads the rules `story_save` and `story_start`
([launcher reference](../reference/launcher.md), Joining). The first time, `Take` downloads the host's save, makes a
playthrough for that server and calls `takeHostSave` (`launcher/playthroughs.h:132`). With `story_start=host_first`
(the shared-story launcher default, [server rules](../hosting/server-rules.md)) this happens once; afterwards the
joiner's own save of that playthrough is used. The joiner's old playthrough is untouched and the replaced save set goes
to history (`launcher/playthroughs.h:58`).
So the host's porter, vehicles, lockers and private room are the joiner's after the take. Nothing about cargo is looked at
in the launcher.

**2. The mod sends a `hello`.** After a join and after every load the mod lists what its porter carries and stores
(`Core::sendHello`, `mod/caseledger.cpp:516-538`):
- a unit of an order under way is named by `(mission, unit)` (`:519-521`): exact, one object for the group
  ([story units](case-ledger.md#story-units-in-the-ledger));
- generated lost cargo is named by its generator (`:523-525`);
- every other shareable item with no ledger tag is sent by item and condition only (`:526-529`, `untagged`, filled up
  to `HelloMax=200`, `mod/caseledger.h`). World-placed cargo (`l.world`) is left out.

**3. The server answers `adopt`.** `World::hello` (`world/cases.h:527-562`) starts every item at `adopt` (`:535`). An
untagged item is `keep` only when the ledger already has a case of the same item that this account holds, or a
`dropped` ground case of their (`:536-538`, `:549-553`). A new account has none, so every host-save item is `adopt`.
The test pins this: a second item of the same kind, or a different item, is `adopt`, and so is the same item for
another account (`world/cases_test.cpp:110-111`; an unknown tag, `:121`).

**4. The mod does nothing with `adopt`.** `applyHello` maps only answers that carry a case (`mod/caseledger.cpp:548`,
`:559`). The comment at `:559` ("adopt: their own, now in the ledger") is not what the server does: `hello` makes no case.
Such an item stays untracked. `convergeLocal` (`:661-690`) makes a case only from a record that this porter sets down
(`fresh`, `putDown`, near the porter, settled): "what they picked up from the game is their own until they set it down"
(`:674-675`).

**Result.** The host holds item X in their game and in the ledger (when they set it down or moved it in a session). The
joiner holds a second X from the save. Neither is the other's. When either sets X down, the ledger gets one more case.

**Not duplicated:**
- Order cargo (`mission` != 0, units): named by `(mission, unit)`; the ledger keeps one; a unit held elsewhere is removed
  from the joiner's game by `hello` `remove` (`:553-558`, test `world/cases_test.cpp:263-267`).
- Cargo the host set down earlier in a ledger session and that is still lying near the same place: `matchLedger`
  (`mod/caseledger.cpp:331-356`) maps the joiner's record to the host's ground case (same item, within
  `matchRange=0.5` m, same area).
- With `story_start=mine` the joiner keeps their own save and gets no host cargo.

**Unknown:** whether untagged items in vehicles, carts and shelves later become shelf cases on the joiner's side
(storage moves have game-free checks only; [case-ledger.md](case-ledger.md) header).

## Who sees it

| Who | First join (host save taken) | Later join (own save) |
|---|---|---|
| Joiner | Starts with a copy of the host's carried and stored cargo (and their old playthrough's cargo is not there at all). Sees no warning. | Their own cargo; `hello` keeps it (`keep`) |
| Host | Sees nothing at the join. Sees an extra crate when the joiner sets a copy down, hands one over or loads it into a shared vehicle. | No change |
| Other players | Same as the host. Each further joiner adds one more copy of whatever the host held at the time of the save. | No change |
| Group total | Inflated by the host's cargo once per first join (N joiners: N copies). Bounded by `PerPlayer=200` and `MaxCases=20000` (`world/cases.h:16`). | No change |

Nobody loses cargo. The harm is balance and trust in the shared world: free cargo, and "that crate is mine / their".

## Options for joiner cargo

All options keep the rule "never delete a player's own items without a backup and an explicit choice". The host's cargo
in the joiner's game is not their own, but it sits in their playthrough, so the same rule is applied.

### (c) Current behaviour

Joiner keeps the copy.

- Experience: simple; the joiner starts equipped like the host. Nothing is asked.
- Server data: none.
- Risk: duplicates (above). No loss.
- Tests: exist (`world/cases_test.cpp:110-111`). A test for "first join of an account keeps every item" would pin it
  before any change.
- Effort: none.

### (b) Order cargo from the host only

On the first hello after a host-save take the mod keeps the order units (named, shared) and puts aside the host's other
carried and stored cargo.

- Experience: the joiner starts with the story's cargo and an empty back and lockers. Worn gear is a question: stripping
  weapons and equipment can leave a player unable to play; keep gear (`cargo::gearKind` kinds, worn items) unless the
  owner decides otherwise.
- Data the server needs:
  1. A first-hello marker for the account, saved in `world.json`. It must come from the launcher, not from the server
     guessing: the hello carries `origin: "host-save"` and the host-save generation id the take used
     (`storysave` generation). Without that, a player who lost `world.json` or switched account would have their real
     cargo put aside. Rule: only an explicit `host-save` origin that the server has not seen for that account and
     generation can trigger it.
  2. A stash: the item, condition (`life`), amount, place and carrier of each item put aside, per account, so it can be
     restored. `Held` has no amount today (`mod/caseledger.h`, `struct Held`); it must gain one.
  3. A restore operation (`restore`, from the stash to the porter or to the ground at their feet) and a way to ask for it
     (launcher button, or an in-game dialog).
- Risks:
  - Put-aside is not deletion only if the stash is written and acknowledged by the server before the mod removes the
    record. Order: hello, server stashes, answer `aside`, mod deletes. If the answer is lost, nothing is deleted.
  - Wrong first-hello detection removes a player's real cargo. This is the worst outcome; hence the explicit origin, the
    stash, and a cap (never more than the items the hello named).
  - A stale save of the host's ground and world records stays (see the next section).
- Tests: `world/cases_test.cpp`: first hello with origin puts aside untagged items and keeps units and gear; a hello
  without origin never does; a repeated origin for the same generation never does; the stash restores byte-equal
  condition and amount; a dropped answer deletes nothing. Mutants (`MUTANT_CASES_ASIDE_WITHOUT_ORIGIN`,
  `MUTANT_CASES_ASIDE_AGAIN`, `MUTANT_CASES_ASIDE_BEFORE_ACK`, `MUTANT_CASELEDGER_ASIDE_GEAR`). Mod core test with the
  fake world. A live check with two games: first join strips; second join does not.

### (a) The server marks the first hello; the player chooses

The same marker as (b); the answer to the first hello is a question instead of an action. The player picks:
- **Keep the host's cargo** = (c). The items stay and are made cases when set down.
- **Start with the story's cargo only** = (b). The rest is put aside in the stash.
- **Keep my own cargo.** Their own cargo lives in their other playthrough and is not in this game. Two ways:
  1. Join with `story_start=mine`. That exists today and shares the orders but not the host's world and save.
  2. Bring their cargo into the host-save game: the launcher reads the item list from their own save, and the mod creates
     the items on their back (create-at-holder, `H8` confirmed for the porter, subsystem notes). The launcher parsing
     cargo out of a save is **unknown**: `storysave::describe` reads title, place, play time and date; whether the
     cargo section can be read is not established. The alternative is the ledger itself: a player who was in this server
     before has their cases saved by account (`world/cases.h`, `holder`), so a returning player already gets their own
     back on `keep`. A first-time joiner has none to bring.
- **Merge.** Keep what is not a duplicate. Define it as: put aside each host-save item that matches, by item and
  condition, a case the ledger holds for the host (`where` porter or shelf); keep the rest. The ledger can answer this
  at the first hello with no new key. It is a heuristic: the host may have moved on since the save, and the server
  cannot know. The player sees the list before choosing.

- Experience: one question at the join, with a default and a count ("34 items would be put aside, kept safe, you can
  take them back"). Two places can ask: the launcher's join window (it already has the Ask/Warn window for the save choice
  with **Use my own save** and **Use the host's save**, `launcher/main.cpp:991-997`) before the game starts, or the game
  itself (the early-finish dialogs use the game's own dialog, `mod/storydialog.h`). The launcher is simpler but cannot
  show the item names the server has not seen yet; the in-game dialog sees the real list and works for any join path.
  A headless or invite join has no window and must fall back to the setting's non-destructive default.
- Data: the marker, origin and stash of (b), plus a pending-choice state per account (the first hello is `held`
  until answered; the game must not report anything for those items meanwhile) and the host's holdings for merge.
- Risks: the pending state blocks cargo reporting if the player never answers (time out to the non-destructive
  default, with a notice); two answers from two games of the same account; a question in the middle of loading.
  Everything of (b) applies to the part that puts items aside.
- Tests: those of (b), plus: no answer in time keeps everything; each answer produces exactly its action; merge puts
  aside only matches; a reload during the question asks again and repeats nothing. Fake-world mod test for the
  dialog; launcher test for the window text and the default (`launcher/options_text_test.cpp` style).

## Ground items without a GUID

**What is there.** The record has no key shared across games for most ground cargo
([world cargo](world-cargo.md#cargo-families)): the origin GUID (`+0xde`) is non-null only for map-placed locator cargo,
and the lab found it for 8 prologue locators only (`world-cargo.md` notes). Everything else has the null GUID.
The record's other identity-like fields (RE notes, `state/death-stranding/re/subsystem-cargo.md` sections 2 and 7):

| Field | Usable as a key? |
|---|---|
| `+0x18` handle | Differs per game for records made after a load: the counter at `manager+0x46d1d0` was not equal in two copies after the same load (check H10, refuted). Records restored from a save carry their saved handle (the first field the writer saves); equality of those across two copies of one save is **not yet checked**. |
| `+0xd4` array index | Per game. Unknown whether a load restores the saved index. |
| `+0xc8` item hash, `+0x30`/`+0x34` condition, `+0x100` amount, `+0xc4` area, `+0x38` position | Equal across copies of one save, and the same for every unrelated crate of that item. A key only with position. |
| Creation time | **No field.** None is documented in the record or the creation structure (0x118 bytes). A "creation tick" key does not exist in the game; the server's `made` time is the only one. |
| `+0xde` GUID | Writable: the ledger writes it (`caseTag`, `mod/mod_runtime_cases.cpp:168`, `:228`) and the fill drops a second creation with the same non-null GUID (check H9, partly confirmed, also for a ground crate). |

**What the mod already does for ground cargo.** `matchLedger` ties a local record to a ledger case by item and
distance (`matchRange=0.5` m, same area; `mod/caseledger.cpp:331-356`) and a ledger case is made only from a record that
a porter set down. A ground record that came with the save and was never set down is not a case in any game.

**Key proposal (derived, only for save-origin records).** For records every game got from the same save, a key all
games compute alike is possible:

`s<generation>.<item hash>.<area>.<qx>.<qy>.<qz>.<n>`

- `generation`: the id of the host save the take used (known to the launcher and the server; the mod must be told).
- position quantised to a 0.5 m grid (the same figure as `matchRange`), `n` the rank among records with equal item, area
  and cell (sorted by exact position then condition).
- When the cell boundary splits one record in two games (float noise), the games compare the neighbouring cells too;
  the first `make` wins and the others `existing` (the `make` answer already says `existing`,
  `mod/caseledger.h` `Reply::existing`).
- Valid only while the record is where the save put it. A record moved, picked up or created later is not a save-origin
  record and is not keyed this way.
- If the handle check above proves that saved handles match across copies, `s<generation>.<handle>` is exact and
  replaces the grid. That is the cheaper and better key.

**Who claims them.** One game must `make` the save-origin ground records, once per generation. Today nothing does. The
host's mod, at its first load of that generation, would report ground records of shareable kind and area (cap:
`WorldPerPlayer=5000`, `world/cases.h:21`). The joiners then match them by `matchLedger` or by the derived key. This
needs a rule: `world_cargo` already covers map and generated cargo; a new source `save` would sit beside it. Whether
the host's own ground drops from a solo session should be shared at all is an owner decision (setting below).

**Duplicate detection and tolerance.**
- Detect: two ground cases of the same item, within 0.5 m, in one area, one with source `save` and one set down
  later. The server flags the pair and reports it in the log and the dashboard. It does not merge: two genuine crates
  set down together would be merged, which loses cargo.
- Tolerate: the second case is kept. A notice (warn, not refuse) tells the player that this crate may be a copy.
- A player-visible fix is the `Take` of either case; the other stays lying. The owner can remove the extra with a
  server command later; none exists for this today.

**Reverse engineering still missing.**
1. Do restored records keep their saved handle, and do two games loaded from one save agree? (read-only; compare the
   handle sets of two warm copies with the cargo census, `rr.py cargo`; check H10 covers only the counter.)
2. Does a restored record keep its array index (`+0xd4`)?
3. Whether any record or creation field is a time stamp (none documented; the census shows none).
4. H11 (prologue locator GUIDs) is not run; it matters only for map cargo.
5. H6-H9 follow-ups already listed in the notes: GUID write on an existing record is used by the ledger but a second
   copy of H7 is not done.

The RE atlas tools (`kit/re/code.py`, `re.py`) hold no cargo-specific entries; the cargo facts are in
`state/death-stranding/re/subsystem-cargo.md`. No new addresses are given here.

## What was built (2026-12-14)

The owner chose `ask` as the default and the fallback `host`. The built behaviour is in
[the feature reference](../reference/features/joiner-cargo.md). Where it differs from the text above:

- The generation id is the take's host-save fingerprint (the save's crc32 and size), which the launcher gives the mod
  as `joiner_generation` only while the playthrough is still the host's copy. A later join with the player's own save
  sends nothing and is never marked.
- `merge` puts aside the copies that match a case the ledger holds for another account (porter or storage, same item,
  condition within 0.001), each case once. It does not look at the host's own holdings beyond that.
- A question that has nothing to put aside is not asked; the rule acts as `host`.
- Every answer is saved on the server before it is sent, and the game deletes only after it has applied the answer and
  confirmed the batch to the server (`confirm`); a lost answer deletes nothing and is replayed on the next hello.
- Not built: ground items without a GUID and the `save_ground_cargo` rule. The launcher has no restore button; the way
  back is the key F9 in the game.

## Settings and defaults (owner decisions)

Names are proposals. Server rules, in `policy` beside `story_start` and `cargo` (`world/world.cpp:1773-1814`; a new rule
needs the usual `pick`, `docs/hosting/server-rules.md` row and launcher `owner_rules.cpp` entry).

| Setting | Values | Proposed default | Meaning |
|---|---|---|---|
| `joiner_cargo` | `host`, `order`, `merge`, `ask` | `ask` (owner decision) | What a player's first hello does with the host-save cargo in their game |
| `joiner_cargo_fallback` | `host`, `order` | `host` (owner decision) | The answer when nobody can be asked (headless, timeout) |
| `joiner_cargo_gear` | `keep`, `aside` | `keep` (owner decision) | Whether worn weapons and equipment are put aside by `order` and `merge` |
| `joiner_cargo_timeout_seconds` | 10..600 | 120 (owner decision) | How long the question stays open |
| `save_ground_cargo` | `off`, `host`, `all` | `off` (owner decision) | Whether ground records from a save are made cases, by the host only or by every game |

Player-side: a launcher key (`joiner_cargo`) is the player's preference when the server's rule is `ask`; a stash
restore button on the Playthroughs window and a chat/dialog command in game. Every rule is reversible: `host` is
today's behaviour, and a put-aside item stays in the stash until restored.

No hard refusal: nothing here blocks a join. A failed stash write means nothing is put aside (the host copy stays).

## Effort

Estimates for one developer including game-free tests and mutants; live two-game checks are extra and serial.

| Item | Effort |
|---|---|
| (c) keep, plus a pinning test | 0.5 day |
| First-hello marker (origin from the launcher, saved in `world.json`) | 1.5 days |
| Stash and restore (server, mod, `Held` amount) | 3 days |
| (b) order only on top of those | 2 days |
| (a) question: launcher window | 2 days |
| (a) question: in-game dialog, pending state, timeout | 4 days |
| Merge heuristic | 1 day |
| Ground items: handle check (live, read-only) | 0.5 day |
| Ground items: host claim of save-origin records with derived key and detection | 4-6 days |
| Live verification of the whole (two PCs) | 2 days |

(b) alone: about 7 days. (a) with the launcher window: about 9-10 days. With the in-game dialog: 12-14 days. Ground
items: 5-7 days after the handle check.

## Unknowns and the checks that settle them

| Unknown | Check |
|---|---|
| Do untagged stored items (vehicle, shelf) become cases on the joiner's side | Fake-world mod test of the first hello with stored items; then a live check |
| Can the launcher read a save's cargo | Read `storysave` and the save format notes in the lab; a spike |
| Saved handles equal across copies of one save | Read-only census on two warm copies |
| Can a worn item be told from a carried one in a hello | `cargo::location` and the gear records (`mod/gear.cpp`); fake-world test |
| What a player expects at a join | Ask the first testers who joined; the owner decides the defaults above |
