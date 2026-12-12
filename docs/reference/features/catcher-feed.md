# Catcher event feed

The mod's feed of catcher events: when a catcher (a boss BT) spawns, is defeated, is annihilated or goes away. Engineering
reference. Paths are relative to the repository root; a file name without a folder is in `mod/`. Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); research:
[game_offsets.md](../../../mod/game_offsets.md#the-catcher-notify-feed-and-the-craters-server-write-stranded-together-static).

Configuration: `catch_feed`.

The feed (`catchfeed.h`) has no new player-visible native effect: it stays capture only, writing nothing to the game except
one jump at the entry of the game's catcher notify (`0x2a1c0e0`), which queues the event and calls the original. On by
default with the game provider and `game_thread`; `"catch_feed": false` keeps the jump out and leaves every consumer on
its record/life fallback, and a config that asks for it without them is refused.

Two sources feed one set of edges every tick:

- **The notify.** The game reports every catcher event through `DSCatcherManager::Notify(manager, id, hash)`. The mod
  knows four hashes: SPAWN `0x63DB9ED5` and GONE `0x2FC57393` (seen live by Stranded Together), DEFEAT `0x4C8F5A9D` and
  ANNIHILATE `0x033DB880` (read from the code, not yet seen). The detour runs on whichever game thread raises the event, so
  it only pushes `{id, hash}` into a lock-free ring of 64; the game thread drains it. A full ring drops the push and counts it.
- **The fight records.** Every 250 ms, and at once when a notify came, the mod reads the catcher manager's records (id, type,
  running, territory). A fight already running when the hook went in is seen as a spawn; a record that ends without a
  GONE gives a gone. With the hook unavailable (a byte differs from the pinned build) the records alone give both.

Edge rules (`Feed::step`, pure):

- A spawn notify waits for its record to be seen running, as the game ignores a notify for an id without a record; with no
  record in 20 reads (5 s) it is dropped without an edge. With the records unreadable it is taken as it is.
- A second spawn for a live id is a duplicate. Defeat and annihilate are edges on a live id and mark it; gone ends it and says
  what marked it. A gone for an id never seen spawn is a `late` edge (the feed started during the fight); a gone for an id
  that ended a moment ago is a duplicate.
- A record still running after a gone notify is the same fight, not a new one, until the game marks it ended.
- At most 32 ids are tracked; the rest are counted as `overflow`.

Consumers call `Runtime::listenCatchEdges` with a function taking a `mod::catchfeed::Edge` (kind, id, type, source,
`late`, `defeated`, `annihilated`, territory UUID); it runs on the game thread, in order. The id is this game's own; the
cross-game identity of a catcher is `catcherKey` in `bts.h` (territory UUID, type, `nth`). On a load or world change
(catcher manager or porter change), the feed drains stale notifies and resets tracked ids and consumer outcomes so old
actor ids never match another world.

Wired consumers (all use existing authority/session ids and wire formats; plain `Gone` without `Defeat` or `Annihilate`
leaves existing record, cleared-sphere and life fallbacks in place):

- **Fights with visitors (`fights.h`).** Matches edges strictly against the active fight's tracked catcher record ids.
  When every tracked catcher is defeated and the fight ends, the owner resolves `Phase::Cleared` immediately (even on a
  one-shot kill from above `KillLife` or before the cleared sphere appears) and a visitor reports `killed` on its own
  copy. An `Annihilate` on any tracked catcher overrides `Defeat` and resolves `Phase::Lost` without waiting `ClearWaitMs`.
- **Story bosses (`storyboss.h`).** Matches edges strictly against tracked BT story boss catcher record ids (never human
  bosses Higgs or Cliff). When every tracked catcher is defeated and no active catcher remains (including when
  `BossBattle` lingers into the ending cutscene), the owner posts `Phase::Defeated` immediately without waiting
  `MisreadGraceMs` or falling through to an unknown-boss refusal. An `Annihilate` never credits defeat.
- **Jobs (`jobs.h`, `catchfeed.h` `OutcomeTracker`).** Matches edges by low 21-bit local actor id against the active
  arena boss trap (`arenaFightId`) or open-world catcher trap (`spawnMade.fight`). A matched `Defeat` beats an arena
  titan/whale trap even if the 500 ms life poll missed the final drop below `ArenaBeatenPercent`; a matched `Annihilate`
  prevents a catcher or arena trap from counting as beaten.
- **Wakeup.** Any emitted edge resets the poll throttles of `tickFights`, `tickStoryBoss` and `tickJobs` so those
  consumers read updated state promptly.

The mod log has `CATCHFEED` lines: the hook result, one line per edge, and rate-limited counters (other hashes with the last
one, duplicates, ignored, late, overflow, ring losses). The status screen shows the notifies, spawns, gones and live catchers;
`mod_status` reports `catch_defeats` and `catch_annihilates` under `fights` and `group_bosses`.

Game-free checks: `catchfeed_test.cpp` (hashes, the ring with producers on other threads, the record reader over fake
memory, every edge rule, the pins, `OutcomeTracker`) with fifteen `CATCHFEED_*` mutants; consumer checks and guards in
`fights_test.cpp` (four `FIGHT_CATCH_*` mutants), `storyboss_test.cpp` (five `STORYBOSS_CATCH_*` mutants),
`jobs_test.cpp` (three `JOB_CATCHFEED_*` mutants), and the config mutant `CONFIG_CATCH_FEED_DEFAULT`.
Not run in a game: the hook has never been installed, so the live checks are open: the log line "hook in", a SPAWN and a
GONE edge from a real fight (for example `catcherat` and `catcherat_end 7`), whether `DEFEAT` (`0x4C8F5A9D`) and
`ANNIHILATE` (`0x033DB880`) fire live in this build, and that the game runs on for a minute with the jump in place.

The dskit acceptance is `dskit smoke catchfeed TAG`: one cold, god-moded copy reads the feed's own `CATCHFEED` lines.
It requires the hook line and a spawn edge from `puppet.cargo catcher 0`; the defeat is the game's own
(`storyplay.catcher` hematic grenades until life 0) and must emit a `defeat` edge, with the following `gone` recorded.
A second fight is forced off (`catcher 4`) and ended (`catcherend 7`) for the never-yet-seen `annihilate` notify; its
absence, or a kill recipe that does not end the catcher, is a documented skip naming the exact counters, never a pass.
