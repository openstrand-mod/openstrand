# Order gate

In a shared story the server decides who leads a main or sub order, so two games never complete the same order and a game's own mission graph does not run ahead of the group. Engineering reference. Paths are relative to the repository root. Configuration: [configuration.md](../configuration.md). The
server side: [server-api.md](../server-api.md#world-events) (kind `orderclaim`). Status: Experimental, see [STATUS.md](../../../STATUS.md).
The order start and success addresses, the guest lock and the wide lock after a followed cutscene come from Stranded Together (TrollTaylor/stranded-together@937adbe, `native/mod/story_lock.cpp`, `cut_diff.cpp`, `story_rules.hpp`), re-made for many players with no host. Credited in [CREDITS.md](../../../CREDITS.md).

Configuration: `order_gate` (on; needs the notice token), `story_lead` (`each` or `one`; `each` by default in every play style: nobody is refused), `order_gate_apply` (the detours; on in the launcher's group play), `order_gate_wide_s` (30; 0 off, 300 most). The server's rule `story_lead` (`players`, `each`, `one`) overrides the player's choice. Shared story is `share_story_cases`.

## What it does

The gate refuses only with `story_lead` `one`. With `each` (the default) every player starts and finishes their own orders and nobody is refused: the claims are still said and counted, so the story panel can show who is on which order, and the wide lock never opens. The detours stay installed with `order_gate_apply` and let every call through. The rest of this section describes `one`.

A game that has a main or sub order in progress claims it at once and every 10 s (`orderclaim`); the holder is the live claim with the lowest `since` (`world/orderflags.h` `holder`, the same code on the server and in the games). With `order_gate_apply` the order start 0x1433B80A0 and success 0x1433B82D0 are detoured (`mod/ordergate.cpp`): when another player holds the order, this game's call is refused (start returns 0, success is skipped) and the game takes the outcome from the group (fact mirror, group orders). The mod's own calls (`orders::nativeRequest`, the lab, the spawner start) pass through a thread-local bypass. A claim not renewed in 40 s is free, so a holder who goes quiet loses the order. The wide lock: after a followed cutscene ends, every story order's start and success wait `order_gate_wide_s` seconds, kept 5 s past the last pending fact difference (never more than 300 s from its opening), and suspended while a followed cutscene plays. A followed scene ends quietly when its cutscene state falls, except the Order 16 arrival (`cs02_s03300`, catalogue row 60): it runs into its catcher fight while the follower's cutscene state stays Cutscene+BossBattle, so its exact persistent fact `ldfp_00130_demo_finished_Cs02s03300` (GUID `def01188-4317-4648-aef4-4b0d10d6bc07`, read only from the FactDatabase) ends it: the mod uses that true only after reading a false before this game started the follow, in the same area and world. Every other row keeps the quiet end. Standard deliveries are never gated. Without `order_gate_apply` claims are said and counted and nothing is held back.

## Repeating a refused call

The game asks for an order's start or success once and goes on, so a refused call is never asked again by the game. With `one` the mod keeps each refused call (the order, which call, the game's own two flags) and repeats the follower's own call with those flags when all of these hold: nobody else holds the order (the holder finished it, went quiet for 40 s, or this game took the claim) and the wide lock is off; the group's changes have all been applied here (the fact mirror has nothing pending); and 4 s passed since then. A repeat is the mod's own call, so the gate lets it through. A call is dropped, and logged, when the order moved on here without it (the group completed it, it was given up or not started: a success of an order that is not under way, a start of one that is). At most 3 tries, 10 s apart; then `ORDERGATE gave up repeating` is logged and the mod status counts a failure of `story_lead`. A pending call is forgotten after 10 minutes. The log has `ORDERGATE repeating the refused success of order N (try 1 of 3): the order is free`. `ordergate status` shows `waiting`, `repeated`, `dropped` and `gave_up`.

## Not yet

The refusals of a native start or success and the repeat have not been checked in a game (the detours and the wide lock have run, [VERIFICATION](../../VERIFICATION.md#shared-story-order-claim-gate)). A refused start in a shared story may leave the game's mission graph waiting for the call; the refusal is logged (`ORDERGATE refused`) so the first run shows it. Order kinds come from the order table's category; an order not yet in the table is not gated.

## Live checks

Two games, same main order, `order_gate_apply` and `story_lead` `one` on in both (`story_lead` `each` must log `ORDERGATE story_lead is each` and refuse nothing). (1) One log says `ORDERGATE claimed order N`, the other `... is held by NAME: this game follows`. (2) The follower's mission graph success shows `ORDERGATE refused success of order N: another player holds the order` and the game stays stable. (3) The holder completes it; the follower's order completes through the group within a few seconds. (4) Let the holder quit: after 40 s the follower claims. (4b) After the holder quit, the follower's log says `ORDERGATE repeating the refused success of order N` and the order completes. (5) After a followed cutscene, no story order starts for the wide window; on the Order 16 arrival the wide lock opens from the exact completion fact while the follower still reads Cutscene+BossBattle, and a save that already has the fact true is not taken for this play.

- **Focused two-copy acceptance (dskit):** `dskit smoke ordergate TAG` runs two copies on the C1 Port Knot checkpoint
  (`story-20-order14-split` per slot and the `story-22-order14-friends-done` server world; native mission 120, display
  order 14). The default run reuses the titleflow recipe: the host holds `titleflow gate`, the guest's own `pad.script`
  Continue is refused, the host releases Continue/Load and both copies enter the world with their own saves. In the
  world one copy logs `ORDERGATE claimed order 120` and the other `ORDERGATE order 120 is held by NAME: this game
  follows` (the follower's `GET /coop/events` is read for the claim when it answers). The holder is then stopped by its
  recorded identity only; after the 40 s claim lease the follower logs `ORDERGATE claimed order 120`.
  `ORDERGATE_RELEASE=giveup` instead gives the order up from the holder through the game's own fail request and the
  follower claims at once (`ORDERGATE let go of order 120`). A second run with
  `ORDERGATE_APPLY=off` requires the log line that the detours are off, still sees claims said and counted, and
  requires that no refusal line exists. The order table is read with the read-only `ordertimers_read.py`; no order is
  completed and no save or mission field is written.
- **Wide lock (`ORDERGATE_MODE=wide`):** reuses the `order16` story recipe (`story-recipes.json`, `storysteps.py`) and
  follower staging on `story-25-order15-done` (Order 15 done, mission 130 not started, arrival cutscene `cs02_s03300`).
  Before staging, a read-only preflight checks `ORDERGATE on`, `CUTFOLLOW on`, `puppet.cargo ordergate status`
  (read-only counts and detour state), `ordertimers_read.py` and `objectives.py --json`; a missing baseline or unmet
  precondition stops without moving either porter and names the exact checkpoint state needed. After the follower enters
  `cs02_s03300` through `CUTFOLLOW` with its own trigger untouched, the smoke checks `ORDERGATE wide lock opened for N s
  after followed cutscene ...` and `ORDERGATE wide lock closed (...)` on the follower (and none on the leader). With
  `ORDERGATE_APPLY=on`, a native call taking a different story order inside the window must log
  `ORDERGATE refused ... the wide lock after a followed cutscene` and leave that order unchanged while locked.
  The scene script starting the same followed order counts as shared progress: the smoke permits only mission
  130/display 16 going from Available/result 1 to Progress/result 2, after the exact local `cs02_s03300` follow and
  completion fact, with mission 130 also in Progress on the leader. Its verdict is `followed_order_allowed`, with
  `suppression_proven=false`; a different-order refusal still needs a separate observation. The snapshots bracket
  both the scene and the window, so they do not date the start request to the lock. A different order advancing fails
  even if another call was refused or `ORDERGATE_EXPECT_NATIVE_MISSION` selects a specific order.
  With `ORDERGATE_APPLY=off`, detours
  are absent (`installed=0`), zero refusals may appear, the same exact completion fact opens the
  wide-lock state, and native order-table transitions prove unblocked passage. When
  a checkpoint makes zero native story-order calls during the window, the smoke records the full read-only diagnostics
  and skips naming the exact checkpoint state needed rather than faking a call.

## Tests

`world/story_events_test.cpp` (claims, limits, `make -C world story-events-test`, mutants in `world/test_mutants.py`), `mod/ordergate_test.cpp` (verdicts, claims, holder, wide lock, counters, status/lifecycle formatters, hooks; `make -C mod ordergate-test` with mutants including the stale-claim and first-claim mutants of `orderflags.h`), `mod/labverbs_test.cpp` (`ordergate` read-only status verb). Kit: `dskit smoke ordergate TAG --dry` and `ORDERGATE_MODE=wide dskit smoke ordergate TAG --dry` (plans; game-free) and `tools/dskit/tests/test_ordergate_smoke.py` (plans, parsers, fake two-copy lease and wide scenarios and mutants).
