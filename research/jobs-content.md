# Game content as jobs: inventory and start mechanisms

> **Research record as of 2026-11-23.** Written on that date; the text below is not rewritten.
>
> **Since then.** Jobs, the job board, story jobs (six Boss Battle replays and standard orders) and Strandbox are built since this was
> written, and passed live checks on 2026-11-23: see [Jobs](../docs/VERIFICATION.md#jobs),
> [Strandbox](../docs/VERIFICATION.md#strandbox), [jobs.md](../docs/reference/features/jobs.md) and
> [STATUS.md](../STATUS.md#orders-races-and-jobs). The catalogue format proposed here is superseded by the job format
> in jobs.md; the inventory of game content and its "unknown" marks still stand unless those records say otherwise.
> Story missions, premium orders, races and drills as jobs are Planned.

Research, 2026-11-23.
Target: Steam Director's Cut, build **13300582**; all addresses below are image-relative RVAs.
This pass read source, existing research and public references only; no executable analysis, builds or game runs.
The requested model is a selectable job, solo or group, independent of the player's campaign checkpoint.
**Finding [V-source]: no general “start any content on any save” mechanism exists in this checkout.**
Available standard orders and private-room boss replays have the strongest existing start primitives.

## Evidence labels and scope

- **V-source**: verified in this checkout's source; establishes implementation, not native-game behavior.
- **V-record**: earlier live evidence recorded in the public repository; not repeated in this pass.
- **V-owner**: live-proven mapping supplied with this task, attributed here rather than independently verified.
- **V-doc**: public documentation establishes the content; PC-build mechanics remain unverified unless separately cited.
- **U**: unverified, unknown, or proposed. A source-backed inference is still U as a runtime guarantee.
- `file:line` references are relative to the repository root and pinned to the commit above.
  Superseding dated evidence takes precedence over older “unknown” statements in the same research file.
- This is a content-family inventory and catalogue design, not an extracted list of every game's resource or script.
  No game assets, saves, raw tables or logic graphs are included. Full per-order prerequisite IDs remain U.

## Content inventory

**Campaign [V-doc for names; U for engine IDs and independently restartable boundaries].**
The [Director's Cut longplay index](https://longplays.org/infusions/longplays/longplays.php?longplay_id=16788)
records the prologue and episode labels below. These are navigation labels, not native mission IDs or fact values.

| Episode / family | Pieces a catalogue must distinguish |
|---|---|
| Prologue: Porter; 1: Bridget | Introductory deliveries, corpse transport/cremation, tutorial and return steps. |
| 2: Amelie | Eastern facilities: deliveries, retrievals, equipment/construction tutorials, Port Knot boss/transition. |
| 3: Fragile | Central facilities: deliveries, collections, infrastructure, special cargo and character-linked errands. |
| 4: Unger | First Cliff battlefield; entry, soldier waves, boss phases, escape/return. |
| 5: Mama; 6: Deadman | Facility and mountain progression, person transport, deliveries and event transitions. |
| 7: Clifford | Second Cliff battlefield, its phases and return. |
| 8: Heartman | Mountain/science deliveries, network expansion and journey west. |
| 9: Higgs | Story BT fight and Higgs encounter as distinct fights with their own transitions. |
| 10: Die-Hardman | Return journey and deliveries/events en route. |
| 11: Clifford Unger | Third Cliff battlefield, phases and return. |
| 12: Bridges | Final return deliveries and whale encounter. |
| 13: Sam Strand; 14: Lou | Beach/story interactions, final journey/cremation and ending transitions. |
| 15: Tomorrow Is in Your Hands | Post-story free play; availability still depends on save state. |

The piece descriptions are **U** catalogue boundaries, informed by the
[story walkthrough index](https://www.gamepressure.com/death-stranding/main-story/zfcc7b) and existing boss research;
they do not claim one order or one native request per listed piece.
**V-source/static:** native category detail 0 = main, 1 = sub; the graph behind an order can react with cargo,
cutscenes, relocation, room changes and further unlocks (`mod/orders.h:18`, `mod/game_offsets.md:7308`).
**U:** sub-step graph node IDs, objective counters, event triggers, phase prerequisites and reversible teardown.
An episode is a grouping; “accept order”, “collect”, “deliver”, “connect facility”, “fight” and “return” need separate
job steps where appropriate. Success on the parent record alone cannot prove every playable sub-step happened.

Concrete candidate jobs [**V-doc**, display numbers only; **U** native IDs, triggers and standalone restart recipes]:

| Example | Playable sub-steps to preserve | Public source |
|---|---|---|
| No. 1, introductory delivery | Recover cargo → shelter/story event → deliver; event and delivery are distinct gates. | [Prologue guide](https://www.gamepressure.com/death-stranding/prologue-and-chapter-1-bridget/zaccac) |
| No. 3, presidential cremation | Receive corpse → reach incinerator → cremation → BT escape/return; cargo completion alone omits the return. | Same prologue guide; sub-step reset U. |
| No. 7, interface recovery | Accept at western distribution centre → retrieve from enemy postbox → return. | [Episode 2 guide](https://www.gamepressure.com/death-stranding/chapter-2-amelie/zbccad) |
| No. 9, Wind Farm delivery; no. 16, Port Knot BT | Separate facility/network delivery from scripted boss entry, defeat and departure. | Same Episode 2 guide; engine event boundaries U. |
| Nos. 19 and 22, Engineer/toolbox | Delivery/unlock at Engineer; retrieval/return for Craftsman; do not substitute stars for equipment unlocks. | [Episode 3 guide](https://www.gamepressure.com/death-stranding/chapter-3-fragile/zcccae) |
| Nos. 25 and 29, construction | Move supplies → satisfy a named road segment or safe-house construction objective. | Same Episode 3 guide. |
| No. 34, person transport | Receive person → transport → destination/story event; requires special cargo handling. | Same Episode 3 guide. |

**Other content families and variants:**

| Unit | Identity / variation | Evidence and limits |
|---|---|---|
| Standard delivery | Native order ID; origin, destination(s), cases, evaluation category. | V-record: no. 414 maps to `0x36330`; starting made two cases (`mod/game_offsets.md:1379`). |
| Standard collection / recovery | Acceptance terminal, pickup site(s), destination; MULE/terrorist, BT, river or vog recovery. | V-source: detail 3 (`mod/orders.h:18`); V-doc: [tracker](https://www.mcaskill.ca/death-stranding/). |
| Premium delivery / collection | Same order ID, premium flag, stricter conditions. | V-source/static: record flag bit 9; not a separate order kind (`mod/game_offsets.md:8046`). |
| Re-order of Sam content | Standard-order adaptation of an earlier story delivery. | V-doc: tracker appendix “Re-Orders”; U: exact DC mappings. Does not replay all story scripting. |
| Facility / equipment unlock | Story/sub order, first delivery, recovery, connection reward, mail/event prerequisite. | V-source/static: connection rewards invoke unlock processing (`mod/game_offsets.md:7362`); full chain U. |
| DC Ruined Factory | Added infiltration/recovery sequence, not just a destination delivery. | V-doc: [official launch guide](https://blog.playstation.com/2021/09/24/what-new-and-returning-players-can-expect-in-death-stranding-directors-cut-out-today-on-ps5/) gives no. 77, Episode 2, K2 West distribution centre; later steps' IDs U here. |
| PC collaboration errands | Half-Life / Cyberpunk themed deliveries and unlocks. | V-doc: same official guide; U: native ID/flag mapping and repeatability per errand. |
| Special Sam cargo / errands | Person/corpse, explosive, fragile/hand-carried, pizza-style restriction variants. | U: full per-order inventory and predicates; do not interpret every case using standard-order layout. |
| Boss Battle / nightmares / memories | Discrete arena replay plus difficulty/ranking variant. | V-record/V-owner: code catalogue below; V-doc: [official Ranked Orders guide](https://kojimaproductions.jp/index.php/en/Ranked_Orders). |
| Open-world catcher encounter | Triggered BT fight, separate from a particular story replay. | V-source: `mod/bts.h:38`, `mod/bts.h:78`; V-record: shared fights (`mod/README.md:2077`). |
| MULE / terrorist camp | Encounter at a persistent camp and actor locator UUIDs. | V-source: down states, camp phases and readers (`mod/enemies.h:14`); U: complete camp/terrorist catalogue. |
| BT area / gazer clearance | Area and gazer locator set, weather and catcher-clear sphere. | V-source: `mod/bts.h:17`; U: universal area reset or respawn. |
| Lost cargo / entrusted cargo | Dynamic offline or online cargo mission; sometimes no local story order. | V-source/static: local arrays `S+0x110/+0x118`, online API (`mod/game_offsets.md:1367`, `world/README.md:189`). |
| Shared-locker supply | Deposited cargo/equipment, claimed by one other porter. | V-source: `world/README.md:1422`; not a repeatable story-order template. |
| Paved road segment | Auto-paver construction ID, material requirements and level. | V-source: type 36; level 1 unbuilt, 2+ built (`mod/roads.h:22`). |
| Timefall shelter / other construction | Build, supply, upgrade, repair, or use a particular structure. | V-record: shelters built/kept (`mod/README.md:3798`); U: native “used shelter” completion predicate. |
| Firing-range drill | Weapon/equipment exercise, ordinary or ranked. | V-source/static: detail 9 (`mod/game_offsets.md:1366`); V-doc: [beginner guide](https://www.kojimaproductions.jp/en/death-stranding-directors-cut-beginners-guide). |
| Fragile Circuit race | Course, vehicle class, difficulty/ranking variant. | V-source/static: detail 8; V-doc: same guide. U: course IDs and direct entry API. |
| Ranked delivery training | Restricted delivery, separate from premium selection. | V-doc: official Ranked Orders guide lists delivery training, nightmares, drills and races. |
| Sightseeing / memory chips / rest | Visit landmark, recover/submit chip, hot spring, photo or private-room memory. | U: complete collectible/location inventory and native start/reset/award readers; boss memories use replay path above. |
| Mod route challenge | Recorded corridor, start/finish, time/vehicle/case rules. | V-source, game-free only: `mod/README.md:4005`; custom job, not an original game mission. |

**Premium conditions [V-doc taxonomy; U numerical PC-build predicates].**
The community [standard-order tracker](https://www.mcaskill.ca/death-stranding/) lists condition,
time, quantity/volume and miscellaneous categories, with stricter premium alternatives.
Capture deadlines, damage ceilings, case/mass minima, fragility, cooling, water/handling restrictions and pickup hazards.
**U design:** separate kg from volume class, acceptance thresholds from final grade, and ordinary from premium conditions.
Illustrative tracker examples (pre-DC publication; **U** until compared with this build): no. 100 has
45/25 minute limits and 1/2-case minima; no. 101 has 5/85 kg minima; no. 102 has <50%/<20% damage thresholds.
These are acceptance conditions, not a universal formula for S/Legend/Legend of Legends/Legend of Legends of Legends.
**U:** difficulty-dependent grade thresholds, elapsed-time origin, partial-delivery penalties, orientation/chilling
state and score formulas. Preserve game-reported final evaluation; do not invent a premium grade from “success”.

## What is stored, and what actually starts it

**Local orders [V-source, backed by V-record for standard requests].**
`S = *(image+0x7c0aff8)`; `*(S+0x108)` is an array header: count i32 +0, record pointer +8.
Each `DSMissionInfo` record is `0xa0` bytes: resource +0, active instance +8, result u8 +0x2a,
state u16 +0x2c, flags u32 +0x30, native mission ID u64 +0x38 (`mod/orders.cpp:5`).
Resource +0x40 is display number, +0x46 category detail. Display number, native ID, resource UUID,
replay code and server mission string ID are **different identities** (`mod/game_offsets.md:1360`, `:7311`).
One earlier Episode 3 snapshot had 1140 records / 723 nonzero IDs, including 485 standard deliveries,
66 collections and 96 main/sub orders. **V-record snapshot, not a total-content count** (`mod/game_offsets.md:1379`).
Result values: 1 not started, 2 under way/failed, 4 completed. States: 1 Available, 2 Ready, 4 Progress,
8 Failed, 16 Success, 32 Cancel, 64 NotAvailable; additional states exist (`mod/game_offsets.md:6599`).

- Start: `0x33b80a0(S,id,premium,notifyOrRanking)`; start check `0x33b0bc0`; queued, not synchronous completion.
  The ordinary wrapper calls `(S,id,0,0)` (`mod/orders.cpp:108`). V-record: start/success/fail in both copies.
- Success: `0x33b82d0`; fail: `0x33b75e0(S,record)` reads ID at record+0x38.
  U: reset to Available, cooldown clearing and arbitrary replay of completed main/sub orders.
- Native scripts call these requests by resource UUID lookup (`0x333b890`, `mod/game_offsets.md:7310`).
  They append to queues at `S+0x814f0/+0x81530`; success normally needs Progress or 0x800 and another check.
- Cargo units: `T=*(S+0x18)`, row pointer +8, capacity +0x14, `0x38` bytes/row;
  key +8 = `mission | unit<<48`, state +0x18 (1 waiting, 2 delivered), packed +0x1c, condition floats +0x28/+0x2c
  (`mod/orders.cpp:21`). Unit uses six bits; preserve the full native mission ID as a string in catalogue JSON.
- Standard-resource destinations: DeliveryPoints +0xc0; point area u16 +0x68, terminal locator i32 +0x70.
  Cargo +0xd0 is refs for deliveries, `0x48`-byte appear rows with resource ref +0x28 for collections.
  Cargo resource +0x20 points to item; item volume u8 +0x3e, mass float +0x50.
  **V-source/static, U live metadata comparison:** `mod/board.cpp:19`, `mod/game_offsets.md:8125`.
  Origin-terminal mapping and localized names are U; the board currently reads destinations, not a full catalogue.

**Terminal availability [partly V-source/static, complete decision U].**
The mod checks `state == Available` before mirroring a start (`mod/orders.cpp:83`, `mod/grouporders.cpp:140`).
The native start also enforces its eligibility/count check; details 0..3 and 5 share an active-order limit path
(`mod/game_offsets.md:7314`). This does not prove “Available” alone makes an order visible at every terminal.
**U:** exact source-terminal filter, active-cap values, order cooldowns, mail-read flags, facility/region connectivity,
premium unlock flag and complete prerequisite expression for every order. No terminal enumeration/force-unlock API
was established here. Native graph logic owns story transitions (`mod/game_offsets.md:7319`).
V-doc examples show the dependencies are real: the official beginner guide gates firing range behind order 14 or 77,
and racetrack behind Episode 3/progression, a message and reconstruction. Neither implies all gates are mapped in code.

**Facts [V-source/static layout; U complete prerequisite graph].**
Fact database `*(image+0x5794720)` is scoped by UUID; integer table reads compare full fact UUIDs.
`CurrentEpisodeHashFact` and `CurrentEpisodeIndexFact` are references, not writable chapter integers.
SetEpisode `0x335f3a0` writes a CRC32C of the selected episode resource UUID via `0x1afce50`;
the optional index clears to -2. The reader resolves the hash against the goals resource's episode array.
**U:** complete correspondence to UI numbering, or changing the hash recreating that episode's world
(`mod/game_offsets.md:2008`). A chapter hash alone is insufficient as a start recipe.
Facility connection is also capped by `DSHouseholdInfoResource.LevelCap`, an IntegerFact ref at +0x58;
adding points recomputes only up to this cap (`mod/game_offsets.md:7411`). Which graphs raise each cap is U.
Replay unlock queries use `0x33ad060(S,7..11)`; replay-running uses `0x33acd40(S,12)`.
Those numeric selectors are not a universal fact-resource ID scheme. Exact unlock UUIDs and safe setters are U.

**Online “missions” [V-source; distinct from local campaign].**
`getOrderedMissions`/`setMissionProgress` service lost cargo and shared lockers, not arbitrary Orders for Sam.
`addMissions` describes cargo (`mt`, `omt`, `mid`, `sid/eid`, area/pot IDs, cases); `findMissions` distributes it.
`setMissionProgress {cr,id,pr,bgs,did,ddi,qid,...}` changes its online state; `pr` is an enum **name**.
`getOrderedMissions` returns the owner's changed online missions, including `Success` and worker `wkr`.
V-source: `world/README.md:195`, `:1422`; static protocol RVAs `0x347f700` / `0x347f8e0`
(`mod/game_offsets.md:6408`). One porter claims a lost/locker mission; rivals get 409.
**U:** server-side independent proof of physical delivery or premium evaluation; reports remain client assertions.
Calling these APIs cannot set a local story order's record, spawn its graph, or unlock its terminal entry.

## Existing mod routes and their boundaries

| Feature | Verified mechanism | Boundary / next work |
|---|---|---|
| `share_orders` | V-record: two-player standard start/success/fail via native request (`mod/game_offsets.md:1379`). | V-source: recipient must be Available/Progress as appropriate (`mod/orders.cpp:83`). |
| `share_order_units` | V-source: packed word and both condition values copied before delivered state; world copy removed (`mod/mod.cpp:4597`). | V-record: split delivery; U: equal premium evaluation, elapsed-time/play-log equivalence. |
| `share_order_load` | V-record: one terminal-created load; partner's world cases removed, tagged dropped cases recreated as genuine order cargo (`mod/README.md:2121`). | Two-player standard orders only; keep carried cases, refuse duplicate handles and delivered units. No general group-load implementation. |
| `share_story_orders` | V-source: main/sub requests host → guest only (`mod/orders.h:20`, `mod/mod.cpp:4621`). | U live; no bypass of save availability or proof the receiving graph reaches a usable state (`mod/README.md:2364`). |
| `group_orders` | V-source/game-free: party per new standard-order start, 30 m join, 120 s freshness, 15 s settle; units and completion (`mod/grouporders.cpp:35`, `:140`). | Same order must already be Available; parties vanish on load; no premium flag in request/events; each game creates cargo (`mod/README.md:1974`). |
| Delivery board | V-source/game-free: active-order summaries, destination IDs, resource cases/classes, premium bit (`mod/board.cpp:19`). | Read-only, no accept button/API; grade `unknown`. `weight` currently names volume classes, not kilograms. |
| `group_together` | V-source: credits helpers near a completed delivery; server checks recent relay proximity (`world/README.md:1485`). | Likes/participation, not starting or completing helpers' orders; no premium grade proof. |
| Checkpoint `load` | V-record: `puppet.story load 100` = manualsave0, `load 400` = autosave0; account-resigned catch-up worked (`mod/README.md:2405`, `:2366`). | Loads a whole world/checkpoint, not an order; U automatic restore after an isolated job or arbitrary episode transfer. |
| `orderload` / `orderput` | **V-record scenario names**, not cargo-command verbs: one load per order; then a dropped case picked up/delivered by the partner and the remainder by the taker (`STATUS.md:202`, `STATUS.md:206`). | Both orders succeeded, equal facility points, no cargo left; this is strong shared-load evidence, not any-save/premium proof. |

V-source command equivalents: `puppet.cargo order N` starts native ID N; add 1,000,000,000 for success,
2,000,000,000 for fail (`mod/mod.cpp:7369`). This decimal test encoding is not suitable for arbitrary u64 IDs.
`loadinfo N`, `loadsave (N*100+unit)`, `loadmake 0`, `unitlose (N*10+unit)` inspect/remember/recreate/remove
cases (`mod/mod.cpp:7271`). They require the current run stamp and test gates; these are not job catalogue APIs.
The `unit` test command alone writes delivered state; production sharing copies evaluation fields too.
Cargo creation must use `0x277fc90` constructor and `0x2c470e0`, including mission/unit handle, type, name and
mission-list registration; writing `missionId` onto arbitrary cargo is insufficient (`mod/game_offsets.md:1384`).

## Boss jobs: strongest arena start route

V-source: `puppet.cargo replaycode (rawCode+256)` first makes the native flag call
`0x273fe10(porter,0x1a,1,0)`, then writes private-room `GF+0x80=rawCode`, `GF+0x8c=1`;
`GF=*(image+0x7c0d6c0)`, room bit 25 at +0x58. The room graph starts the mission
(`mod/mod.cpp:5231`, `:6964`, `mod/game_offsets.md:7497`). It refuses outside the private room.
Direct `replay ID` from the open world started nothing [V-record: `mod/game_offsets.md:7494`].

| Command argument | Raw code | Job | Verification |
|---|---|---|---|
| 287 | 31 / 0x1f | Octopus | V-owner mapping; V-record shared first catcher (`STATUS.md:15`). |
| 288 | 32 / 0x20 | Quad | V-owner mapping; U this pass: shared outcome. |
| 289 | 33 / 0x21 | Titan | V-owner + V-record read-only actor probe (`mod/game_offsets.md:8354`). |
| 290 | 34 / 0x22 | Higgs | V-owner + V-record actor probe (`mod/game_offsets.md:8358`). |
| 291 | 35 / 0x23 | Whale | V-owner mapping; U this pass: shared outcome. |
| 292–294 | 36–38 / 0x24–0x26 | Three Cliff battlefields | V-owner + V-record actor probe (`mod/game_offsets.md:8417`). |
| 295–298 | 39–42 / 0x27–0x2a | Ranking versions | V-owner; U exact variant→boss/difficulty/score mapping. |

V-source/static: recognized mission IDs are 320, 500, 615, 630, 20130, 20430, 20610, 20615, 20640,
25130, 25320, 25430, 25500, 25610, 25615, 25630, 25640 (`mod/game_offsets.md:7492`).
**U:** full mapping of these 17 IDs to codes, difficulty and ranking variants. Do not use command arguments as IDs.
The earlier static “ranking rows 0x24..0x2b” description overlaps live Cliff codes; group replay protocol accepts 31..43.
Prefer the supplied measured mapping; raw 43 / argument 299 and cross-save row stability remain U.
Facts 7..11 determine menu unlocks/row counts (`mod/game_offsets.md:8486`); V-owner proves tested starts,
**not** every code working on a fresh, locked save. Room entry from anywhere remains U (`:7511`).
V-source/game-free: `group_replays` shares starts only from each player's private room, checks resulting mission ID,
and isolates mismatches (`mod/groupreplay.h:7`). With `group_boss_replays`, `group_bosses` owns health instead.
V-record is strongest for the first catcher with one visitor; titan/Higgs/Cliff readers and native defeat effects
remain partly U, despite replay entry/actor probes being V-record (`mod/game_offsets.md:8352`, `:8415`).
**U:** group completion proof for every boss, cutscene/return behavior, replay/campaign encounter isolation,
ranking server compatibility and absence of story-save changes. Rankings are default-off after recorded crashes
(`world/README.md:2339`); a stored score is not an independent defeat verifier.

## Capability matrix and direct “start now” route

Every row answers (a) any-save start, (b) reset/replay, (c) simultaneous assignment, (d) completion verification.
“Conditional” explicitly falls short of the requested any-save guarantee. Routes below are **U proposals** unless labelled.

| Unit | (a) Start on any save | (b) Reset / replay | (c) Several players | (d) Verify / most direct route |
|---|---|---|---|---|
| Main/sub story delivery or scripted sub-step | U; native request requires eligible local state. | U graph reset. | V-source one-way experiment; U live/different saves. | Read order + units; U sub-step facts. Eligible request first; otherwise isolated checkpoint with prerequisite world. |
| Facility/equipment unlock | U; points alone cannot bypass LevelCap facts. | U unlock rollback. | U independent prerequisites and rewards. | Read order, facility level and actual unlock fact; map graph prerequisites before a standalone recipe. |
| DC / collaboration / special Sam errand | U; story/sub-step category must be discovered per order. | U; prefer a documented re-order where available. | U; story sharing is insufficient proof. | Native eligible request plus special-objective reader; otherwise checkpoint route. |
| Standard delivery/collection | Conditional V-record when Available; any-save U. | V-doc naturally repeatable; U force reset/cooldown. | V-record two-player; V-source group party, U live. | Order Progress→Success/result4 + delivered units; native request, cargo/pickup generation, terminal hand-in. |
| Premium variant | Conditional native flag [V-source/static]; any-save U. | Same standard template; U reset. | U premium parity: existing native wrapper starts with flag 0. | Extend start adapter/events with premium flag, read per-case conditions and final evaluation; final grade U. |
| Boss replay (each row above) | Conditional V-owner from tested room/save; fresh-save U. | V-doc replay facility; U all teardown paths. | V-source independent arenas; V-record first catcher pair only. | Room blackboard recipe; confirm actual mission, fact12, boss kind, defeat and return. Health floor alone is not success. |
| Open-world catcher | V-source native command 0 at current location; any boss/area U. | Command 1 clears; U full area rollback. | V-record pair; visitor paths exist. | `bts::nativeCatcher`, active→cleared sphere and native defeat; select encounter ID rather than treating it as any boss spawn. |
| MULE/terrorist camp | Conditional loaded existing camp; U create/reset. | U restoring actors/loot/alarm. | V-source locator-based shared down/alert; U universal objective. | Start custom encounter at camp; verify selected actors' down states, not “no actors read” (`mod/enemies.h:21`). |
| BT area | Conditional existing loaded/weather-active area; U arbitrary setup. | U respawn/clear-sphere removal. | V-source gazer/catcher sync. | Custom area challenge; verify known gazer set or catcher clear, never disappearance during streaming (`mod/bts.h:24`). |
| Lost cargo / locker | Conditional cargo mission and valid area/terminal; U arbitrary placement. | V-source owner changes state; U native recreation/reset. | V-source one claimant; U party semantics. | Native add/find/claim/Success API; fork instances or define one shared claimant rather than multiply ownership. |
| Road segment | Conditional existing paver; availability/connectivity U across saves. | U safely unbuilding/restoring contributions. | V-record pair; server totals V-source, live consumption U. | Job targets paver ID; finish when level≥2 and material totals agree (`mod/roads.h:22`, `world/README.md:148`). |
| Shelter/build/upgrade/repair | Conditional construction primitive; unlock/area rules apply. | U exact restoration; dismantle is a different action. | V-record shared structures; U job attribution. | Target construction ID/type/location/level and read built state; “wait/use shelter” needs a new predicate (`mod/structures.h:4`). |
| Firing drill / race | Conditional native unlocked terminal [V-doc]; direct API U. | V-doc repeatable activities; reset recipe U. | U synchronized session; separate attempts possible. | Discover category8/9 records, native menu entry/exit, final score; ranking receipt alone insufficient (`world/README.md:2339`). |
| Ranked delivery / drill / race | U schedule/unlock/native entry on arbitrary save. | V-doc repeat attempts; server stores best [V-source]. | U shared attempt; independent leaderboard attempts. | Reuse activity entry plus private ranking API after compatibility is fixed; score validation U. |
| Sightseeing / chip / hot spring / photo | U generic native reset/start/award. | U one-time collectible rollback. | U native group credit. | Custom waypoint/dwell challenge first; collecting chip or viewing a memory requires its own state/event reader. |
| Mod route challenge | V-source no campaign prerequisite in checker; region/access still conditional. | V-source new timed run; U live. | V-source countdown/relay start; U live. | Route checker + submitted track rechecked by server (`mod/README.md:4005`, `world/README.md:1657`). |

## First catalogue and implementation proposal [U design]

Use a **content template** plus a distinct **run**; repeat/group attempts must never reuse the game's mission ID as run ID.
Catalogue records need the following fields; unresolved fields are explicit `null`/`unknown`, not defaults posing as facts.

```yaml
id: "dsdc:13300582:standard:36330" # proposed namespace; native ID is hex, display no. is metadata
kind: standard_delivery          # story_step, collection, boss_replay, build, camp, drill, race, visit, ...
game: {build: 13300582, native_id: "0x36330", resource_uuid: null, display_no: 414}
title: null                     # resolve locally; do not bundle extracted game text/assets
start: {area: null, terminal_id: null, position: null, room_required: false}
pickup: []                      # collection sites/locators; distinct from acceptance terminal
destinations: []                # area, terminal/locator ID, optional position
cargo: []                       # unit, item/name hash, count, kg, volume, durability and special handling
conditions: {normal: null, premium: null, difficulty: null, grade_thresholds: null}
prerequisites: []               # mission states, fact UUID/scope/value, facility level/cap, gear, connectivity
steps: []                       # objective, trigger, success/failure reader, transition and teardown per step
adapter: {start: native_order, premium: false, replay_code: null, expected_mission: null}
completion: {reader: order_and_units, final_grade_reader: null, server_proof: client_report}
reset: {method: null, restores: [], persistence_effects: unknown}
party: {mode: independent_cargo, join_window_ms: 120000, shared_grade: unknown}
evidence: {status: V-record, source: "mod/game_offsets.md:1379", any_save: unverified}
```

Store run ID, template revision, participants, coordinator/encounter owner, difficulty/premium choice, readiness,
actual per-player mission IDs, initial states, unit allocation, start time, final native evaluation and teardown result.
**U route order:** (1) catalogue/read-only preflight; (2) available standard request adapter; (3) room boss adapter;
(4) explicit premium start and grade reader; (5) construction/encounter/visit adapters; (6) story graph recipes.
Each start must wait for actual native Progress/arena identity; queued success/fail returning true is not observed success.
For groups, preflight every player's prerequisites before coordinated start; keep independent solo runs possible.
Persist run state separately from transient `group_orders` parties; define late join, cancellation and cargo ownership.
Use native hand-in for grading. Request-success is useful for state mirroring, but evaluation uses local packed units,
condition values and play log (`mod/game_offsets.md:7379`); **U:** fair shared grade from split play logs/time.
Do not replace that evidence with a board snapshot, server `Success` string, likes, health floor, or ranking receipt.
For story independence, the only already-live load primitive is a whole checkpoint. A temporary job checkpoint with
return-to-player-checkpoint is **U design**, not implemented save isolation or an any-save solution.
Next evidence needed: source-terminal/prerequisite map; repeat/reset path; premium evaluation result/threshold reader;
each replay's raw code→mission mapping on locked/unlocked saves; native finish/return; cargo and story restoration.
