# Verification log

The evidence behind [STATUS.md](../STATUS.md): what was checked in the real game or in the game-free suites, how,
and what happened. For contributors, and for anyone who wants to check a status claim. Feature descriptions live
in [docs/reference/](reference/) and the players' and hosts' guides; this file and the files under
[verification/](verification/) keep the run history out of them.

- [How entries are written](#how-entries-are-written)
- [By area](#by-area)
- [Milestones by date](#milestones-by-date)
- [Group play and the OpenStrand server](#group-play-and-the-openstrand-server)
- [Two-player link and foundations](#two-player-link-and-foundations)
- [Running the game-free tests fast](#running-the-game-free-tests-fast)
- [Suites, research runs and open checks](#suites-research-runs-and-open-checks)

## How entries are written

Each feature has one section, linked from its STATUS row. A new check adds a paragraph to that section:

> **2026-11-24, live, two copies on one PC, Episode 3 save.** What was done. What was read back, and from where
> (process memory, the mod's log, the server's records). Result: passed, failed, or partly, with the numbers.

- Date in ISO form (YYYY-MM-DD). Say whether the check was live (the real game) or game-free.
- Name the setup: one copy and a stand-in, two copies on one PC, two PCs, a rented server.
- State what was read and where it came from. Write "unknown" for what was not checked.
- Then update the feature's entry in [status/features.toml](status/README.md) (its `status`, `verified` and `record`)
  and run `make status`, which rewrites its row in STATUS.md.

Entries marked **reported check** are written from a run's reported result. What was read back, and the save used,
are unknown unless the entry states them.

The records below were moved from STATUS.md on 2026-11-23 without changing their content, except for two
corrections: internal run labels were removed, and a paragraph about MULE positions that had been copied by mistake
into three unrelated rows (the launcher setting, builder names and likes, player statistics) now appears only under
[MULEs in the same place](#mules-in-the-same-place-in-group-play). Older records use "partner" for the other player
of the two-player link and "group play" for players on one server.

## By area

- [The mod's features](verification/mod.md): dated evidence and former status notes moved from `mod/README.md`.
- [Game research](verification/offsets.md): the first static pass's commands and timings, and the sections of
  `mod/game_offsets.md` with live evidence.
- [Core, launcher, voice and proxy](verification/launcher-proxy.md): the core's simulation and link-model results,
  the launcher's live runs, the voice acceptance checklist, the proxy's live evidence.
- [OpenStrand server (`world/`)](verification/server.md): live checks of the server, measurements, open checks.
- [Installer, release and tools](verification/tools.md): Setup, packaging, diagnostics, the rented server, route
  challenges, collections, the debug menu and the two alpha releases.

## Milestones by date

| Date | First verified in the real game |
|---|---|
| 2026-11-02 | The mod's work runs on the game thread. A first attempt to create a second Sam crashed. |
| 2026-11-03 | The game's resident Sam double borrowed as the partner's body. |
| 2026-11-07 | Cargo and structures shared with a stand-in partner; unattended one-copy regression. |
| 2026-11-08 | The partner's own body, gear, vehicle and map pin. |
| 2026-11-09 | Shared rain, carried cases, names, likes, driving at speed between two copies. |
| 2026-11-10 | Scripted input without the window focus; returning to the title screen while connected. |
| 2026-11-11 | The game signs in to the players' own server. |
| 2026-11-12 | Shared orders, MULEs, BTs; a slow and lossy link. |
| 2026-11-13 | Full live suite: 24 regressions passing. Animation mirror, poses, roads, structure upgrades. |
| 2026-11-14 | Riding along on a bike, turning wheels, floating carriers, the guest starting from the host's save. |
| 2026-11-15 | Full live suite: 31 regressions passing. Story catch-up, connection levels, one load per order. |
| 2026-11-16 | Group play on one server: two games and stand-ins, 16 others shown; the broadcast relay. |
| 2026-11-17 | Fights with visitors; received structures built; offering a save's structures; linked servers; two PCs. |
| 2026-11-18 | Closed alpha published. Two PCs met through a rented server over the internet. Route challenges, test mode, collections. |
| 2026-11-19 | Text chat, players on the map, the server page, the F1 page, the server's own world, others' builds at once. |
| 2026-11-20 | Cargo set down for others, enemies and timefall, vehicles and carriers, roads paved together, free build, pings. |
| 2026-11-21 | Cargo handed to another player. |
| 2026-11-22 | A BT story boss fought with a visitor; MULEs in the same place; watching another player; the debug menu; Photo Mode. |
| 2026-11-23 | Jobs, convoy traps, Strandbox, hostile actions and scores, story jobs and both job boards; debug vehicle driving. |
| 2026-11-24 | Titans and whales at will; soldiers, Higgs and Cliff streamed into the open world; job spawn traps. |
| 2026-11-25 | Every boss and enemy kind at will; trap options; instant despawn; whale, octopus and quad held. |
| 2026-11-26 | The live matrix, 73 of 73; hot reload of feature code; mod-owned patrol paths; several Higgs. |

## Group play and the OpenStrand server

<a id="story-bosses-in-group-play"></a>
### Story bosses in group play (`group_bosses`, on by default in group play since 2026-12-16; 2026-11-21)

**2026-12-22, live, two copies on one PC, Boss Battle replays of the BT Titan (289) and Higgs (290, one phase).**

- Titan: the owner's hit of 10 % reached both games. A visitor's hit of 500 on its asleep copy (life 200,000) was taken from the
  queue there, relayed, and applied once by the owner's titan with the porter as attacker: 90 to 89.7 % in both games, no hang.
  Two runs; in the first the smoke's threshold was above the hit's size. Before the queue capture the same hit changed nothing.
- Titan's tar: the terrain pool read the same in both games (radius 200) throughout, and no hunter request was made in three fights,
  so the sharing of either is not proven by these runs.
- Higgs: hits by owner and visitor and his defeat counted in both games in one of three runs. In the other two the visitor's hit
  was sent and never reached his damage applier. v0.4.4 did the same in one of two runs, so this is older than these changes.
  A fight with several phases has not been run: no test save starts near Order 65.
- Higgs with hits matched to their arrival: four runs of four passed (owner's and visitor's hits, his defeat in both games). In two of them
  the first hit on the visitor's copy was missed ("Higgs consumed hit without applier") and its one retry landed.
- Cliff (292), one run: passed, defeat in both games. On the owner's side some relayed hits missed his damage applier twice
  ("game gate or delay unknown"), so they were lost. The reason is not known.
- Order 16, three copies, from the save after Order 15: the arrival scene was followed and skipped by all, and one catcher was shared. Each
  500-point lab hit by any player took 7.14 % in all three games. The order succeeded in all three and was saved. At a rest of life
  below 0.05 % visitors' hits did nothing until the owner hit. The owner's game now ends such a catcher after two seconds: tested
  without a game only.

**2026-12-16, live, three copies on one PC, Order 16 on the default keys.** The copies began at Order 15 complete
(`story-25-order15-done`, per-slot saves) with the kit's group config and no `group_bosses`, `group_boss_higgs`,
`group_boss_cliff`, `host_fights`, `join_fights` or `catch_feed` key written (only `lab_godmode`, which keeps the Sams
alive). Each game's log said `STORYBOSS ready (group_bosses on; kinds 110..114)`, `FIGHT ready: hosts fights joins fights`
and `CATCHFEED hook in`. After the Port Knot City arrival trigger every game held one catcher with the same id and place
(`57345`, `-1920.47 -621.09 145.05`, read from each process); the fight's owner moved to the second game by the
hand-off (`STORYBOSS owning BT Catcher fight 1 (hand-off successor, distance 47.6 m)`) and the other two followed it
asleep (`CATCHERCOPY asleep`). One hit of 10 through the game's hit path on a visitor's asleep copy
(`BOSSMIRROR strike: delivered 10 to the story catcher (an asleep copy)`) took the catcher from 100 to 92.86 in all
three games. The rest of its life went through the owner; `ldfp_00130_defeated_catcher` and `ldfp_00130_success`
became 1 in all three games, each logged `CATCHFEED defeat id 0xe001`, the visitors `CATCHERCOPY woken: the owner's
catcher was defeated`, and the owner's and a visitor's game both showed the Order 16 results screen ("Target
Eliminated!"). No `STORYBOSS` refusal in any game.

Live 2026-11-22 for a BT catcher (two copies in the Boss Battle replay of the first catcher, code 287): one owner, one joined visitor, each player's hit applied once on both games (100 → 90 → 75), no refusal. Whale, titan and human bosses not run live (`mod/storyboss.h`, [Story bosses together](reference/features/story-bosses.md#story-bosses-together)). Static synthesis in `mod/game_offsets.md` ("Story bosses in group play"): `BossBattle` (bit 15 of `[*(image+0x7bf6e88)+8]`, excluding private-room replays where fact 12 is set) with BT story bosses (catcher types 0 octopus, 1 quad, 2 whale, 3 titan, 4 ghost) read and written via the verified catcher manager (`0x7bee060`) and base component (`0x3daf340`, floor 0.05 %, entity pose `+0xc8` for distance); the titan (type 3, no base component; Boss Battle replay 289 live-probed 2026-11-23) is read and written through its `DSCatcherTitanDamageComponent` state block (`*(comp+0x880)`: life `+0x50`, full `+0x54`; static 2026-11-23, unverified live). Human bosses (`HiggsFistfight` bit 34, `MemoriesOfCliff` bit 51, `WW1` bit 32, `M650Beach` bit 33; Higgs and Cliff also on a bare `BossBattle` with their actor up, as in replay 290) have experimental single-part readers/writers behind independent `group_boss_higgs` / `group_boss_cliff` flags, both off by default. Higgs: unit `0x3e2b878` (measured live, the default of `group_boss_higgs_unit_rva`), actor `0x3e2b738`, life on the actor (phase `+0x154`, life `+0x158`, phase full lives `+0x160..+0x168`; static, unverified live). Cliff (replays 292-294, live-probed 2026-11-23: one `DSCliffGameActor` alone in a `DSCliffGameActorUnit`, body with `DSCliffDamageComponent`; 292 sets `WW1`, 293 and 294 a bare `BossBattle`): unit `0x3e2a8b0` (the default of `group_boss_cliff_unit_rva`) and actor `0x3e2c958`, life on the actor `+0x160` out of his config's `MaxLife` (`*(actor+0xb8)+0x20`; static, unverified live). The destructibility candidate (`D = *(entity+0xc0)`) read 0 on every boss and the porter live and is gone. An exact unit with exactly one live LOD-2 actor is required; ambiguous, unreadable or invalid health refuses. Direct-store bar/phase/defeat effects and stagger are unverified (`mod/game_offsets.md`, "Titan and Higgs health", "Cliff health", "Human story boss readers"). A bare `BossBattle` (no catcher, no human-boss flag) is a fight still starting and is refused only if still unrecognised 30 s after the last loading, setup, pause or cutscene flag (2026-11-22: live, a Boss Battle replay of the first catcher showed the refusal notice before its supported fight; test and mutant `START_REFUSES`; live after the fix: no refusal, `start_waits` 1 on each copy). An enabled human boss whose actor is not found yet (2026-11-23 live, replay 292: `WW1` up before Cliff spawned, a refusal notice before a fight that then was shared) gets the same grace; with its flag off it is refused at once (test `humanStartGrace`, mutant `HUMAN_START_REFUSES`; live re-run pending). Over the broadcast relay fight channel using `FightInfo::kind` 110–114 only (`110` BT Catcher, `111` BT Whale, `112` BT Titan, `113` Higgs, `114` Cliff; `world/relay.cpp` sends Offers between simultaneous owners of the same story boss kind so they merge onto one owner): nearest player to the boss owns authoritative health, other players send cumulative damage events (format 111), owner mirrors health (format 110) with rate (`200 ms`) and threshold (`0.25 %`), active nearest-player hand-off with hysteresis (`15 m` margin, `2 s` hold, `5 s` cooldown) and automatic takeover on owner death/disconnect. Tests: `core/tests/broadcast.cpp`, `world/fight_test.cpp` (+ mutant `RELAY_STORYBOSS_MERGE`), `mod/storyboss_test.cpp` (35 mutants, including native-layout fake titan and human health through the real in-memory relay and default-off config checks), `mod/unit.cpp` (`CONFIG_GROUP_BOSSES`), and fake-world `mod/test_storyboss_group.py` through real `coop-world` (3 mutant `.so` builds). Unknown until a live run: live BT story boss (Whale/Titan) defeat cutscene behaviour at floor `0.05 %`, Cliff/Higgs actor unit vtables and destructibility safety, and boss stagger offsets.

> **2026-11-22 and 2026-11-23, live.** All six story bosses of the Boss Battle replays fought together:
> the two BT catchers, the whale, the titan, Higgs and Cliff. Result: passed.

> **2026-11-23, live (reported check), two copies.** A Boss Battle replay fought together, run again as a
> regression. Result: passed. Unknown: which opt-in settings the run used; it does not establish replays started in
> the other players' rooms (`group_replays`), a story BT boss on demand (`group_boss_replays`) or fight hand-off.

**2026-12-17, live, two copies on one PC, the Boss Battle replays of Cliff (292), Higgs (290), the whale (291) and the
titan (289), one owner and one visitor each, the default `group_bosses` with `group_boss_replays` and `lab_godmode`.**
The visitor's hit on Cliff or Higgs went through the game's hit path on its frozen copy (`bossstrike`): caught there
(`BOSSMIRROR hit captured on the copy: attack 71` / `260`), applied once in the owner's game through its hit path, and
both games then read the same life (Cliff 87.595 %, Higgs 83.389 %: the pinned attack's raw damage times
`damageScale(2)`). The fight was then driven to its end: each round the owner's life went to the 0.05 % floor with the
lab's life writer and the visitor's relayed hit was the blow. Cliff ended his four sections in the owner's game
(75, 50, 25 %) and died (state 2, `AfterBeatBoss`, the results); the owner posted the defeat; the visitor's game gave
its own Cliff the real defeat (his section count to the last, one hit through the game's hit path) and its Cliff died
too (state 2, `AfterBeatBoss`, 76.8 s after the stage began in both). Higgs's replay has one phase: the owner's Higgs
reached 0 on the relayed blow (`AfterBeatBoss` 3.1 s), and the visitor's own Higgs after its first defeat hit (3.9 s).
No Game Over, no fault records, saves unchanged. The whale: the owner's hit (10) and the visitor's game-path hit on its
asleep copy (90 to 88.61) each counted once, the same life in both games. The titan: a game-path hit with no attacker
on the visitor's asleep copy faulted the titan's notify handler (a first-chance null read in
`DSCatcherTitanComponent::OnMsgDsNotify`) and the visitor's game hung for 15 s, so the lab's hit refuses the titan;
with the lab's life writer instead, the owner's hit (10) and the visitor's (15) each counted once (100, 90, 75 % in both
games, no fault). A game-path hit on a titan is not run.
Two mod bugs were found and fixed: the owner's game closed a beaten human boss's fight as an unsupported type
(BossBattle stays on through the ending while the boss can no longer be read), so the visitors never heard of the
defeat; and the visitor's copy was given one hit and counted done at a life of 0, which only ends one of Cliff's
sections. The earlier `hit_converged` failures of these replays were the test's: it wrote life on the visitor's frozen
copy, which is not damage (the copy keeps the owner's life), and Higgs's fire ended both games without god mode. Not
run: Higgs's multi-phase fight (his phase-2 finish is a special hit the player's own move sends; no replay has it), a
real weapon's hit, and the titan's hunters and tar, which are still each game's own.

**2026-12-11, live, two copies on one PC, Cliff Boss Battle replay.** With one owner and one visitor,
the native owner applier received a 505-point hit and applied 336.667 damage with group scaling enabled.
Cliff's life fell from 14,000 to 13,663.333, matching the applier's record. Both copies passed the fault
and isolation checks, and the original save hashes matched. Higgs and a scaling-off control remain open.


<a id="debug-menu"></a>
### Debug menu (F7, config `debug_menu` or test mode; 2026-11-22)

Live once in group play: F7, the keys, the telop (uncut), rain, the UI line, catcher, MULE, ping and a refused not-yet entry worked; teleport by metres and `peer` failed and were fixed (live again 2026-11-23: both pass; [record](verification/tools.md#debug-menu)). Categories of actions on the common telop with numbers, a status line and a log ([debug-menu.md](reference/debug-menu.md), which also holds the inventory of every command file, key and config feature, and what each not-yet entry needs). Every command action goes through the one command path the command files use (`mod/commands.h`; each handler reads the menu's inbox before its file), so nothing is run twice over. Not yet, listed and refused: MULE, BT, terrorist and vehicle spawns, cargo by kind, a chosen BT or human boss, time and weather. 2026-11-23 game-free extension: one-shot porter blood/stamina/battery, a bounded blood setter, six material keys, loaded-catalogue cargo, actor-backed truck/trike requests and Boss Battle replays 31..42 in the private room's figures view share `puppet.debug` (`mod/commands.*`), gated for direct files too. Live 2026-11-23: blood, stamina, battery, the six material crates and the teleport height work; a truck or trike request makes an actor at the asked spot but no entity, so nothing is drawn (the mod says so); the replay adapter has not run live. MULE and terrorist creation and new BT areas remain refused with resource, actor or locator reasons ([record](verification/tools.md#debug-menu)). Tests: `mod/debugmenu_test.cpp` (mutants `DEBUGMENU_DEFAULT_ON`, `NOT_YET_RUNS`, `OFF_RUNS`, `EVENT_OPEN`, `COMMANDS_KEEP`), fake-world `mod/test_testmode.py` `panel`. Unknown until live: the real pad.

> **2026-11-23, live (reported check), two copies.** The debug menu, with a spawned vehicle driven. Result: passed
> ([record](verification/tools.md#debug-menu)). This replaces the earlier limit that driving was not checked.

<a id="story-bt-boss-on-demand"></a>
### Story BT boss on demand (opt-in `group_boss_replays`, with `group_bosses`; 2026-11-22)

Built and tested without a game; not run live. A private-room Boss Battle replay is shared as a story boss, so a whale or titan fight together needs no story save ([Boss Battle replays as story bosses](reference/features/story-bosses.md#boss-battle-replays-as-story-bosses); why not an open-world spawn: `mod/game_offsets.md` "A story BT boss on demand"). With `group_replays` on too, the life is left to `group_bosses`. Tests: `storyboss_test.cpp` (mutants `REPLAY_OFF`, `REPLAY_READ`), `groupreplay_test.cpp` (`LIVES_TWICE`), `unit.cpp` (`CONFIG_GROUP_BOSS_REPLAYS`). Unknown until live: whether a replay sets `BossBattle`, which menu row is the whale and which the titan, and whether presence works inside a replay arena.

<a id="jobs"></a>
### Jobs (`jobs`; server policy `jobs`, `job_actions`, `job_saves`, `job_fallback`, `job_board`; `…/coop/job*`)

Design and interfaces: [jobs.md](reference/features/jobs.md); calls: [server-api.md](reference/server-api.md#jobs-coopjob).

> **2026-11-23, game-free.** The mod: `make -C mod jobs-test` (the job document's parser, canonical form, rules digest,
> `DSJ1-` paste string and `DSR1-` import, the runner, the convoy's merge, the actions' gates; 14 mutants) and
> `mod/test_jobs_world.py` (the real mod in the fake world through the real `coop-world`: a convoy, a member leaving,
> the arena fallback, the MULE trap, the server round trip; a mutant build). The server: `world/jobs_test.cpp` (the
> store, tokens, policy, runs, clocks, relay, boards, limits, persistence; 30 mutants) and `world/test_jobs.py` (the
> real server over HTTP). Passed.

> **2026-11-23, game-free (traps in a convoy).** `make -C mod jobs-test` (`convoyTraps`: two glues through a made-up
> relay; mutants `JOB_TRAP_SELF_ONLY`, `JOB_TRAP_COPY_ANYWHERE`, `JOB_BOSS_TRAP_TWICE`, `JOB_TRAP_COPY_KEPT`) and
> `mod/test_jobs_world.py` `traps` (three convoy members through the real `coop-world` with fights: the MULE trap made
> in every game, one catcher fight joined by a visitor, each game's cleanup; mutant build `MOD_MUTANT_JOB_VISIT_UNGATED`).
> Passed. Not run in the game.

> **2026-11-23, live.** A race's run start named the digest of the job with `no_fast_travel` added, and the server
> refused it: the runner now keeps the document as given and checks it with the rules a mode adds (regression test
> with the live job, and a mutant). The job's caption was shown four times a second with no hide, and the game's telop
> queue crashed the game: the caption is now hidden before each show, shown at most once a second and only on a change
> (unit test, mutant, the fake world's count). After both fixes jobs passed live on 2026-11-23: a race, traps (catcher
> boss traps and MULE traps in the open world) and the server's side.

> **2026-11-23, live (reported check), two copies.** A race, catcher and MULE traps, the server's verdict and the
> in-game job board; a standard order ran as a story job, and a Boss Battle story entry was loaded from the board.
> Result: passed. Unknown: a Boss Battle story job run to its end.

> **2026-11-23, live (reported check), two copies.** A convoy MULE trap was copied to members within 300 m. Result:
> passed. The boss trap and visit-ending checks are recorded under [Fights with visitors](#fights-with-visitors).

> **2026-11-26/27, live, two copies on one PC, a real `coop-world`, enemies on (44a8d17, then 3437a9f).** Co-op traps
> in a convoy. `games=all`: both copies listed the trap (the second 6.3 s later); `games=trigger` and `games=player`
> passed. Shared life: the trap's life at 55 % in the first copy read 55 % in the second 0.35 s later. Cleared:
> `until.far` gave the trap back in the first copy after 1.05 s and in the second 0.34 s after (TrapGone); with
> `killgroup` the second copy had 0 alive 0.32 s after and showed "Trap cleared (by the convoy)". Position sync: the
> owner's MULE 20 m away, the follower's 0.0 m off in 0.66 s; the owner's follow MULE got there in one step (the 3 s
> fallback places it), it did not walk. With enemies off the follower never moved (9 m off). A plain despawn in one
> copy left the other copy's group alive (2 members). Result: passed, except the despawn, which does not reach the
> other copies yet. Unknown: a MULE or gazer group beaten in a real fight (the registry counts owned members, not
> their life, so such a group is never counted beaten); a second PC for the second copy.

> **2026-12-24, live, two copies on one PC (`dskit smoke jobconvoy`).** A convoy job across two areas: a catcher trap in the first, a jump to the second
> 20 s after the fight, a MULE trap there, and the job finished by both. Before the fix both games stayed in the set-up of the second area for as long as was
> waited (four minutes; the same failure as on 2026-11-29): a still picture without Sam, the keys dead, and the only thing missing the readiness of Higgs's unit, which the
> job had loaded. With `mod/higgsready.h` both were in the world again 3 to 4 s after the jump. Result: passed. Unknown: a Game Over during a job (the same
> set-up), and the Xbox app's build, whose code reads the same but was not run.

> **2026-11-27, live, two copies on one PC, a real `coop-world`.** A despawn reaches the convoy: `despawn tag K` in the
> first copy ("Trap despawned: the convoy's copies go too.") left the second copy 0 alive 0.34 s later ("Trap despawned
> (by the convoy).", its cleanup marked as the convoy's despawn, not cleared). `games=player` passed with the name now
> written quoted (`player="VisitSam"`). Position sync: the owner's follow MULE walked (steps of 0.3-0.6 m, 20 m in
> about 15 s); the follower's copy did not walk toward it and was placed by the 12 m rule (0.3 m off at 1.97 s). A
> change that steers the follower's copy to the owner's place failed live (it stood 9-10 m off) and is not in this
> build. Result: passed, except that the follower's copy is placed rather than walked.

> **2026-11-27, live, two copies on one PC, a real `coop-world`, `sync=authority`.** Each member is run by the game whose
> Sam it engages (the nearest, with a margin); every other game's copy is asleep and placed toward it every 50 ms. Three
> runs of the position-sync stage: the copies were 0.54 m, 0.22 m and 0.28 m apart within 0.33 s of the owner's member
> arriving, with no placement beyond the small steps; the two Sams ended about 66 m apart. In the first run the member
> was handed over twice, and both games agreed each time (epoch 1 to the second game: its copy woken, the first's put to
> sleep; epoch 2 back). Before it, the same stage: the second copy ran to its own Sam and was placed at 12 m. Measured
> one copy: an asleep MULE moved 10 m in 1 m and 0.5 m steps (up to 5 m/s) stayed asleep, and a woken one behaved as
> one never put to sleep. Result: passed. Unknown: how a puppet looks while moved (its pose), soldiers and Demens.

> **2026-11-27, live, two copies on one PC.** A soldier trap with `sync=authority`: the two games took the soldier from
> each other 15 times in 30 s, each counting the other's Sam, not shown to it, as infinitely far. Fixed: no claim while
> the authority still speaks and its Sam is unknown here, and every connected player counts at their last known place.
> Then: no claims, the second copy asleep as a puppet, for the soldier and the MULE (copies 0.29 m apart). The stage's
> first check (the owner's member within 8 m of its porter) fails for a soldier with or without `sync=authority`: a
> following soldier keeps about 11.5 m. Result: passed for the authority; the check is a MULE's.

> **2026-11-27, live, one copy, pictures.** An asleep MULE moved in 0.3 m steps (the puppet's way) slides in its
> standing pose: upright, no walking animation, about 3 m between two pictures. Result: position right, the look not.

> **2026-12-02, live, two copies on one PC, one server, `sync=authority`.** The final joint poses are streamed now.
> After a hand-over in a fight a MULE puppet's 54 moving joints are 3.0 degrees (mean; 2.2 median) from the authority's
> copy, against 7.7 (5.8) without the poses; a soldier's 1.8 median against 13.4. The rest is the stream's delay (about
> 125 ms). A MULE, soldier or Demens placed 8 m from one Sam with the other 40 m away is run by the near Sam's game,
> notices and fights him (the animation controls of an alert or attack; both porters had god mode, so damage taken is not
> measured here); the other game's copy is asleep and within 1.1 m, the far Sam 39 m or more away. The far Sam walks up to 6 m and the first goes 40 m away: the other game has it within 3.6 s and
> it goes on fighting. A hit by a Sam 30 m away passes it to him in 1.4 to 1.9 s; a knock-out (MULE) or a kill (soldier)
> he lands on his copy is applied in the authority's game within 2 s, both games show it down and both traps count it
> beaten; nothing vanishes. Four MULEs and two Sams 20 m apart split 3 and 1 (and 1 and 3), no more than one hand-over in
> 30 s, no member claimed by both for more than 0.4 s. The engaged Sam made unable passes his members to the other
> within 2.9 s. The game's own damage record replayed on the authority's copy: a rubber round took 400 and a fist 600 of
> 1500 conscious points through the game's code; a real push by the second player reached it. A puppet's swings beside
> the second Sam for 20 s with god mode off did not hurt him. A MULE made after a knocked-out one in the same pool slot
> stands and fights (before, it lay where the other fell and its trap counted as beaten at once). Result: passed.

> **2026-12-02, live, two copies on one PC, one server, gazers (probe, not a feature yet).** In a BT area with rain both
> games list the same 74 gazers with the same locator UUIDs and places; AI sleep, placing (0.07 m deviation) and pose
> writes (0.03 degrees) work on one. Result: passed for the probe.

> **2026-12-26, live, two copies on one PC, one server, `group_gazer_authority` and `group_bt_hunts` on.** In a BT area
> with rain both games follow the same 11 gazers, each claimed by one of them; near a porter (about 50 m) the other game's
> copy sleeps and follows (0.0 and 0.11 m apart), farther off a copy not yet asleep is 2.4 to 4.2 m away. A held breath is
> read right (on while held, off after). A whole real hunt: one Sam 5 m from a gazer of his game, the other 30 m away. He
> is found, held by the hands, pulled about 30 m through the tar to the catcher and dies in a voidout. The other game
> shows the hunt where he is: hands, then the tar (radius 3.5 m) that follows him, then its end; the catcher's copy
> comes and goes with it. No fault in either game. Result: passed for one hunted Sam; not run: the hand-over among three
> players, a hit on a puppet with the option on.

> **2026-12-26, live, the same two copies at one gazer.** Both stand still 11 m from it on two sides. It is run by the game
> of the first; he holds his breath, and it is the other's (epoch 2, awake there), who breathes. Back again it finds the
> first: hunted, dragged about 45 m, lost to the catcher. The second Sam, 10 m from the same gazer all the while, is
> neither found nor touched and has the whole hunt in his game. Result: passed.

> **2026-12-27, live, three copies on one PC at one gazer.** All three 10 m from it, all but one with the breath held, in turn the first, the
> second, the third and the first again: each time it is run by the game of the one who breathes and asleep in both others (epoch 1 to 4),
> within 8 s, at the same place to 0.2 m in three turns and 2.2 m while it moved. Then its owner goes 420 m away: after 8 s it is awake in one of the others and asleep in the last.
> In the run before, the first was caught: both others saw the hands, the tar and where he was dragged, the catcher's fight ran in all three (two visitors), and
> as he lost it, it ended in the others without a cleared place, with one crater for all. Result: passed.

> **2026-12-27, live, two copies on one PC, what was built and not seen.** A job's truck driven at 39 km/h into a portal: out of the other one
> on its wheels, its driver still at the wheel, and the other game has it there. A whale `toward` one Sam: without `mercy` he is swallowed at
> its second attack (annihilation, Game Over; no crater once his save is loaded), with it eight attacks in 130 s and he lives; the eat event
> is put back after the fight. A Boss Battle as a story job with a time limit of 40 s on top: saved, started, over at 40.06 s. A trap's
> catcher (octopus) killed for real: the game's cleared sphere is taken out, and craters, cleared places, cargo carried and the 224
> structures after saving and loading are those of the save before the job. The server's race board on the runs of an earlier live race:
> `friends` lists both track-only runs, `public` none, and one of them once it is `verified`. Result: passed.

> **2026-12-26, live, one copy, pictures: somebody else's hunt.** `huntshow` far from any BT area: hands, then tar that
> grows from 1 to 3.5 m, moves when told to and is gone when it ends, with the blackened ground of the game's own. The
> Sam of this game walks up to its edge: not held, no music, his controls his own. Result: passed. Not run: standing in
> the middle of it, a load while it is up.

<a id="launcher-jobs-tab"></a>
### Launcher Jobs tab

Live evidence: [Launcher verification](verification/launcher-proxy.md#jobs-tab). Player instructions:
[Jobs](players/jobs.md#launcher-jobs-tab).

<a id="hostile-mode"></a>
### Hostile mode (`hostile`; server policy `hostile`, `friendly_fire`)

Design: [jobs.md](reference/features/jobs.md#hostile-mode).

> **2026-11-23, game-free.** `make -C mod jobs-test` with 8 hostile mutants, `unit.cpp` with
> `CONFIG_HOSTILE_DEFAULT_ON`, `world/broadcast_test.cpp` with 6 relay mutants, `world/policy_test.cpp` with
> `POLICY_HOSTILE_DEFAULT`, `world/jobs_test.cpp` with 2 referee mutants: passed, every mutant killed.
> `mod/test_jobs_world.py hostile` (two copies of the real mod in the fake world through the real `coop-world` with
> `hostile=on`): a hostile race started together, a shove 2 m away landed once (stamina 100 to 60) and was answered, a
> second within the immunity changed nothing, a player without `hostile` could not load the race: passed. Not run in
> the game.

> **2026-11-23, game-free: the battery drain, a job's hostile rules, the result's score.** `make -C mod jobs-test`
> with 15 hostile mutants, `make -C mod hostile-world-test` (a job published with both actions: a battery drain inside
> the shove's immunity changed nothing; after it, battery 1000 to 600 with stamina unchanged; both results on the
> server's board with hits 2 landed and 2 taken, boss share unknown; the mutant that drains stamina killed),
> `make -C world hostile-test` (`JOB_SCORE_BOUNDS`, `JOB_HOSTILE_RULES`, `RELAY_HOSTILE_ACTION` and the 6 earlier
> mutants killed): passed. Not run in the game. A live run must show the battery drain on the other copy's battery
> gauge (`*(E+0x54c8)+0x4810`), `JOB hostile score` in both logs at the result and the same score on the job board.

> **2026-11-23, live (reported check), two copies.** A shove landed once and cost at least 30 % of maximum stamina,
> never leaving less than 20 %; a second shove within the cooldown was refused. Battery drain took 40 % of the
> maximum charge, kept the 20 % floor, and was refused during the 10 s immunity. A job's own `pvp` rules were
> applied. Per-run scores appeared in the result and on the job board. Result: passed.

<a id="main-server"></a>
### The main server's play: finder, matches and building from the air (`job_finder`, `overlay`, `strandbox`; rule `open_play`)

- **Live 2026-12-22, one PC, two copies of the game and a server** (`dskit smoke jobmatch`, `titleflow`; one copy: `dskit probe strandfly`). A points
  match with a capture zone: alone in it scores, a rival in it stops both, both games name the same winner. The same as a hostile match
  published on the server: a shove lands, a player who falls to their death is back at the start in seconds and scores, the server's
  ladder has the win. A convoy delivery of the job's own two crates. The finder: the key opens it, a search finds the match, the other player is asked by name,
  both are taken to its start from 300 and 500 m away, play, and one goes back. The title screen's card for host and guest.
  Building from the air: flying, placing by aim, structures, vehicles, cargo with a delivery point, enemies that come when an area is entered; four of the five whole
  jobs were played to their end.
- **Live 2026-12-23, the player build** (Setup, the launcher's **Play online**, the game through Steam, the main server; one player): the title card,
  the job finder on its real key, a team match started from it, and a delivery placed from the air with the real mouse, at 149 frames a second.
  It found that nothing was drawn outside test copies (the picture hook waited for the virtual controller); fixed before the release.
- **Live 2026-12-23, publishing from the air** (`dskit smoke jobmatch`, part `publish`, two copies; `dskit smoke mainserver`, one copy with the config the launcher writes for
  **Play online**, real key presses): built, **P**, named, published, the link on the clipboard, found by the other player; copied as text and opened again; tried as the race it was made as.
  It found that **P** also opened the server's page, and that a race opened again was a convoy; both fixed.
- **Live 2026-12-23, the v0.5.1 player build** (Setup over v0.5.0, the launcher's **Play online**, the game through Steam, the main server still on v0.5.0; one player): the title card,
  the hint for **F11** with the server's nine jobs, **F6**, a checkpoint placed with the real mouse, **P** with **Publish** ready. Nothing was published there.
- **Live 2026-12-23, building together and the songs** (`dskit smoke jobmatch`, part `together`, two copies; `dskit probe strandfly`, one copy, with a recording of the game's own sound): a
  draft opened by one player, found with **F11** by the other, both see what the other places, chooses and looks at, the same draft in both games, one player's undo leaves the other's things;
  a song heard in the catalogue, at the start of a job and silent after it; enemies, cargo and a truck standing there while the job is built; **Surprise me** placed and played three times.
- **Live 2026-12-23, racing the best run** (`dskit smoke jobmatch`, part `best`, two copies): the first run is kept, the second player hears at each checkpoint how far behind it he is, the first
  player then runs against himself; the flight along the job before its first run, the countdown and the card in both.
- **Live 2026-12-23, two players meet through F11** (`dskit smoke mainserver`, `MAINSERVER_PARTS=meet`: two copies, each started by the launcher's **Play online** with a key of its own, on a server with the main
  server's rules). One stood 900 m away on a structure. The other saw them under **Who is here** with that distance, pressed **Enter**, stood beside them on the structure with all cargo within seconds, was listed as near,
  and **Go back** returned them. The other was told. Not checked: another part of the map, somebody on a vehicle or resting, the Epic and Xbox copies.
- **Live 2026-12-23, the building view** (`dskit probe strandfly --steps clear,edits`): the game's own display goes while building and comes back with Sam, a notice appears under the job's card meanwhile, **H** shows every key, **+** makes
  the words larger; redo, a thing's own name, a point of a route moved, one MULE of an unfinished job tried alone, and nothing of the old job left after **New job**.
- **Live 2026-12-23, what a job's rules and triggers do** (`dskit probe matrix` over the [checklist](design/strandbox-dream.md)): time limit, no fast travel, minimum cases, staying alive, polygon areas, triggers after a time, at a stage,
  when caught, with several actions, an action that ends the run; a document with an unknown action refused.
- **Live 2026-12-24, a row and the first steps** (`dskit probe strandfly --steps rowto`): **Ctrl** and a click made a row of two and three checkpoints and a fence of 35 pieces to the place looked at, turned that way; the number in the
  settings, the row taken elsewhere, one step back. The list of first steps ticked itself off. Not checked: a row of enemies or cargo in a played job.
- <a id="trouble-for-the-others"></a>**Live 2026-12-24, trouble for the others** (`dskit smoke jobmatch`, part `rival`, two copies in one points match): three MULEs set to **Only the others** and brought by a zone. Who came into the
  zone first had none, the other had them within seconds and was told who sent them; when the other came into it too, the first had them, once. Not checked: a team match, a boss.
- <a id="enemies-that-find-you"></a>**Live 2026-12-24, enemies that find you** (`dskit probe strandfly`, step `ambush`, one copy): a MULE whose place in the job is 250 m behind the porter, set to come 12 s after the start and
  60 m ahead: he stood 60.0 m from the porter 12 s after the start, exactly towards the checkpoint, on ground 9 m lower. Six more set to **Around whoever it is** stood 25 m around the porter, on the ground, one of them in the picture. Not checked: another player's
  copy of them, a steep slope, a place inside a rock or a building.
- **Live 2026-12-24, when BTs catch him** (the same probe, step `caught`, in a real BT area): four soldiers set to **When BTs catch someone** and **Around whoever it is** waited while the BTs held him, 6.4 s, and were in the
  world 0.13 s after he was free (the mod's log). They are in no picture: he stood still and the game's own catcher pulled him under. Not checked: how they look around him, one who goes down, two players.
- **Live 2026-12-24, comes for you** (the same probe, step `comes`): a MULE set to **Comes for you** 100 m away set off by himself, walked to 46 m from the porter in 85 s, put nowhere by the mod, then noticed him, was on him 8 s
  later and grabbed him from behind; cargo lay on the ground. Before that day's fix he was set down 4 m beside the porter 2 s after he appeared. Alerted alone (`aware` `alert`) MULEs and Demens stood where they were for a minute.
  The same morning a Demens and a soldier, 70 m away: both on foot to 29 m in 48 s, put nowhere, then fighting on their own, 25 m and 18 m away 8 s later. A run before, the Demens had stopped at 37 m for good though the game took
  every order to walk on; one who gets no 3 m further in 8 s is now sent round (tested without the game: in the live run nobody stopped).
- <a id="strangers"></a>**Live 2026-12-24, two who do not know each other** (`dskit smoke mainserver`, `MAINSERVER_PARTS=strangers`: two copies started by the launcher's **Play online**, one named in Cyrillic and Chinese, the
  other's mod set to German, on a server with the main server's rules and no text chat). A ready line of the quick chat, said with the real **X**, came in German in the one game and in English in the other; the name stood right in
  the feed and on the name tag. One silenced the other with **Del**, heard no quick chat from them, reported what they write, and heard them again; the server's owner read the report with the last lines on the
  command line and closed it. Again the same night with the quick chat as a wheel, in English and in German, and the line in the feed that somebody has come. Not checked: pings, calls and invitations of a silenced player, the launcher's **Reports** page on a running server, a controller.
- **Live 2026-12-24, the first visit** (`dskit smoke mainserver`, one copy as the launcher's **Play online** starts it, real key presses only): the **Welcome** card came 12 s after the world was there and ticked off what was done;
  a job built, named and published from the air; **Del** on it in **F11** reported that it cannot be finished, and the server took it.
- <a id="main-server-report"></a>**Live 2026-12-26, a report reaches the server's owner** (`dskit smoke mainserver`, one copy as the launcher's **Play online** starts it, real key presses only, the final code of v0.10.0): a job built and published from the air was found with **F11** and reported with **Del** as one that cannot be finished; the server's owner
  read that with the job's name, the reason and who had sent it. Then the job was played, and its trike stood there to the end. Likes were seen the same day in the part `find` of `dskit smoke jobmatch`. There are no comments on jobs.
- **The first two strangers on the main server, 2026-12-23** (its journal): they came within 35 s of each other and stayed 17 minutes. One game signed in again after its ticket's two minutes and was refused four times until a
  new start; the first invitation came three seconds after the second player. Both changed since, not yet on the server.
- <a id="routes"></a>**Live 2026-12-26, ways that end and ways that turn back** (`dskit smoke jobmatch`, part `routes`, two copies): two MULEs, one who walks a way once and one who walks it there and back, watched for two minutes.
  The first stood at the end from the 52nd second on; the second turned at the end, came back round the same corner and set off again. Neither minded the porters, who stood farther off than the 20 m of their setting; when one came
  near, he was turned on. In both games each stood at the same place, 0.2 and 0.3 m apart. Not checked: a steep slope, a BT's way.
- **Live 2026-12-26, what a server does not allow** (the same smoke, part `limits`, two copies on a server whose jobs may bring enemies but no boss): a job with a boss was refused, to publish it and to play it from a file; so was a
  second publish within the minute. A published job was in the other player's finder, and gone from it within 90 s once its author had removed it.
- <a id="stages"></a>**Live 2026-12-26, a job with two stages** (the same smoke, part `stages`, two copies): one message for whoever came first, one for each and one once all were there, each told as often as it should be and to whom it should be; then the second stage in
  both games with a goal of its own, and with it eight of the nine MULE camps alarmed in both (one far away the game itself left calm). A trigger for lost cargo stayed quiet at the start and went off, for him alone, when a crate he had taken up was gone.
  `delivery`, the same day: two crates taken up, brought to the finish, done for both, and nothing of them left in either game.
- <a id="job-crates"></a>**Live 2026-12-26, a job's crates in everybody's world** (the same smoke, part `crates`, two copies with a player's settings and one server): the three crates of a job stood in both games from the start, before anybody came near them. Whoever took one up had it alone; for the other it was gone.
  In a race the first one home took their crate out with them, and the other played on with the rest. In a convoy whoever left with a crate laid it down where they stood, the one who stayed took it up, and it counted. Whoever had left came back in from the finder, saw the two crates still there, and nobody got a second set. With the last one out nothing was
  left, in neither game nor at the server, and nothing came back. How it works: [A job's crates](design/case-ledger.md#a-jobs-crates). Not checked: a starter who leaves and comes back, two PCs.
- <a id="job-care"></a>**Live 2026-12-27, handle with care** (the same smoke, part `care`, two copies): with 90 percent asked for, a crate went down with who carried it four times and had 84 percent left; the game told him that it counts no more, and in the finish it did not. The other crate, brought whole by the other player, finished the job in both games.
- <a id="counted-runs"></a>**Live 2026-12-26, runs in the server's books** (the same smoke): the server took what both players reported of an escort, hide and seek, a match for the other side's crate, one for what lies about (points), a round against a player who is the boss, and a job with people who walk along. All of them came as
  `track-only`, with their places. On the way there it refused two that were right, a winner's with more points than it thought possible and one with a penalty; both are mended (`mod/jobs_test.cpp` hands every run it plays to the server's referee since).
- <a id="f6-off-the-ground"></a>**Live 2026-12-26, F6 on a trike and in a match** (the same smoke, part `trikes`, two copies with a player's settings): in the middle of a race with somebody else F6 showed that race, with **Leave** on its only card, and the view stayed with him.
  Alone in it and on a trike, a line said to get off and the older menu stayed away; the game's own key took him down, and a moment later the view left him by itself, beside the trike. Unit tests: the wait and its end (`flyedit_test.cpp`, one mutant).
- **Live 2026-12-26, one copy, the end of a job at full jets:** a truck at 105 km/h with its flames out behind it, the job left in that moment and a card on the screen: no flame stood in the picture any more. Unit test with a mutant (`arena_test.cpp`).
- **Live 2026-12-26, one copy, the vehicles of a draft:** in the building view a truck and a trike stood on the flat ground and a second trike leaned with a hillside. Played from the view, the truck dropped on its wheels; after F6 the draft's own stood there again.
- **Without the game, same day:** four simulated players in a team match through the real relay; 100 simulated players in one spot used 5 % of a core,
  27 MB and 16 Mbit/s on the server, 200 spread out 3 %.
- **Not checked:** more than two real players, Epic and Xbox copies, HDR, a boss match won with a weapon.

<a id="languages"></a>
### In the player's language (`language`; `lang/`, [translating](contributing/translating.md))

- **Live 2026-12-24, one copy** (`dskit probe strandfly --steps letters`, the game's own text language set to English, German, Simplified Chinese and Russian in turn): the title, catalogue, settings, key list, **First steps** and
  hints of the building view, the key list on **F1** and a line in the message feed came in that language with the names the game itself uses. With the game in English its feed drew Russian, Chinese,
  Japanese, Korean and Polish letters, so a name in any of them can be read by everyone. It found that lines with letters outside English came out as garbage in the feed; fixed and seen again.
- **The launcher, 2026-12-24** (its own window on Windows, without the game): the first screen, settings, host, join, saves, rules and playthroughs in German, French and Chinese, and Setup's pages in French and Russian as pictures. It found
  buttons cut off, texts that ran into the next row and, in every language since v0.6.0, the missing questions before joining a server; fixed.
- **Not checked:** anybody who speaks these languages reading them; Spanish, Portuguese, Japanese and Korean in the game; other keyboards than an American one.

<a id="veteran"></a>
### I have played this before (`skip_bt_camera`, `hide_tips`, `skip_results`, `skip_loading_wait`, `skip_scenes`, `cargo_labels`)

- **Live 2026-12-23, one copy** (`dskit probe veteran`; design: [veteran.md](reference/features/veteran.md)). The camera: the same BT area walked up to in the rain four times with the
  game's own option at "every time", off, on, off, on: the scanner's scene of 12 s came both times without the setting and never with it. The delivery: order 1 of the story handed in from
  the same save twice, once pressed through as a player does and once with no key after the confirmation. Both ended with the same likes, the same next order under way and nothing
  carried; the second took a third of the time. Its pages went by in 5 s, and the scenes after them and the loading screen before the private room without a key.
- It found that a scene that goes on after a film in it was asked only once, and that one asked too early was not skipped; both are asked again now.
- **Labels on loaded cargo, live 2026-12-23, one copy** (`dskit probe labels`). A truck with 42 packages Sam had carried: with `none` all names, boxes and strands went and the marks of the vehicle and the
  goal stayed; with `few` two were left, one for each kind; with `all` they were back.
- **What the labels cost.** All and none in turn, 3 s each, 10 or 20 pairs, at 1280x720 without vertical sync so that the processor sets the rate. With the 42 packages in view 0.16, 0.18 and 0.33 (each ± 0.03) ms of
  6.5 to 7 ms a picture, 0.31 ± 0.05 ms with the view swinging, and with the truck behind him nothing (-0.03 ± 0.04 ms). So it is for less clutter; a rate that halves at a full truck, as one player reported, was not seen here.
- **Not checked:** the labels on a floating carrier and a motorbike, with several orders on one truck. A group with other players near, a facility that levels up at the hand-in, races and timed orders, the Epic and Xbox copies.

<a id="player-060"></a>

> **2026-12-27, live, two copies on one PC, no tip cards.** Both start with `hide_tips`; the second gives it back (`flow tips off`, its option as it was).
> Both are put at the same river under a timefall storm: the second shows the card "Timefall Storms" for as long as it was watched (12 s), the first none. Result: passed.

### The player's build of v0.6.0 (2026-12-23)

Installed with Setup on the Steam copy and started through the installed launcher and Steam, as a player does (no test keys, no scripted input in the game). **Play solo:** the title card names F6 and F5, Continue goes
into the world without the game's offline notices (it showed three before: the login at the start is held off while alone), F5 says no problems, F6 builds and tries a job without a server. **Play online:** the login is
on again by itself, the title card names F11, F6, F4 and F5, and F11 shows the main server's nine jobs with their maps; the server was still v0.5.1. **The normal game:** [below](#comfort). The ordinary saves were the
same files after the co-op games. This look found three faults no test copy showed (the normal game's switches did not reach the settings, a line about the last start stayed, Play solo had no Strandbox); all are fixed.

<a id="game-service"></a>
### Co-op with the game's own online service (since v0.6.1)

Design: [online-coop.md](design/online-coop.md).

- **Without the game, 2026-12-23.** Hosts, calls, both halves of the start, what the switch turns off, what is said and how it comes back, the save kept for it; on Windows the real proxy and Windows' own HTTP client against a stand-in
  on the same PC, and one request to a public example host in the service's place.
- **Two test copies, network closed, 2026-12-23** (`dskit smoke gameservice`, twice). A second `openstrand-server` played the service. A generator the host built was uploaded once, stood in the visitor's game 1.4 s after the service had it,
  under the id it got, and nothing was uploaded for the copy; taken down, it went in both and was deleted once. The group's server heard no call of a game. In the first run the games asked for the ranking season about 2,600 times in five
  minutes: our server's dates were in the wrong unit. After the fix: four times.
- **The player's build on the real service, one account, 2026-12-23** (with the go of its owner): hosted from the launcher with the switch on, a new story in the save kept for it. Signed in 1.6 s after the game began to, through the
  proxy's list. In three minutes six requests, each once and all of them only asking: the sign-in, the version, ordered missions, the ranking season, the player's ranking records, a name. The telemetry host stayed closed.
- **Not checked:** two accounts at once, structures and likes on the real service (the account had no story far enough to build), a load of a save that holds a friend's copy, the Epic and Xbox copies.

<a id="comfort"></a>
### The normal game with only the comfort switches (`comfort.dll`)

Design: [comfort-mode.md](design/comfort-mode.md).

- **Without the game, 2026-12-23.** The file takes only the comfort switches; neither kind of start ticket is taken for the other; what the library imports, exports and holds is looked at when it
  is built. On Windows, seven starts of a stand-in program through the player's proxy: with the right ticket it loads `comfort.dll` and nothing is redirected, and a foreign key, a library that could
  open a connection, a missing file and two wrong tickets each leave the program as it is.
- **Live 2026-12-23 in a test copy with the network closed** (`dskit probe comfort`: `comfort.dll` beside a mod whose own switches were all off). `handin`: order 1 of the story handed in with no key after the
  confirmation; camera option, scenes, results pages and the loading screen went by from `comfort.dll` alone. The same likes, the same next order under way and nothing carried as in the run pressed
  through by hand, in 103 s instead of 316 s. `labels`: 42 packages on a truck and no name, box or strand over them.
- **Live 2026-12-23, the player's build, one start with the game's own online service** (with the go of the account's owner; installed with Setup, started from the launcher's card). Of OpenStrand only the
  proxy and `comfort.dll` were in the game, no log of the redirect and no `mod.dll`. The title was the plain one. A new game went through its opening films without a key, Sam walked, F5, F6 and F11 did
  nothing, and the game held a connection to a server on the internet and showed none of the offline notices a co-op game shows. The start found that the switches on that page did not reach the settings; fixed before it.
- **Not checked:** likes and structures of others coming in (the opening has none), a delivery online, the Epic and Xbox copies.

<a id="scenery"></a>
### The game's own scenery in a job (`strandbox`)

How it works: [game_offsets.md](../mod/game_offsets.md), "Scenery at will"; the code is `mod/scenery.h`, the catalogue `mod/scenerykinds.h`.

- **Live 2026-12-23, one copy** (`dskit probe strandfly`). `scenery`, `pieces`: a camp tent, a bank, a tower block, wrecks and rubble loaded in 60 to 130 ms each, stood where nothing was, were gone through
  with one press each, moved, raised, tilted and taken away. `scenes`: six whole scenes, each placed and taken away in one press. `sights`: Sam on foot in four of them; he ran 16 m in the open, 10 m until
  the sandbags held him and 7 m until a container did. `town`: 129 pieces at once, about 95 pictures a second instead of 137; they stayed through a loading screen. `gallery`: every
  piece of all 69 cards, page by page; five pieces that show nothing (markers of rivers kilometres away) went out of the catalogue. `whole-ambush`, `whole-capture`: played to their end in their scenery.
- **Live 2026-12-23, two copies** (`dskit smoke jobmatch`, part `together`): a tent placed by one player and a container placed by the other stood in both games, went with its owner's undo and came back.
- **Game-free:** `make -C mod scenery-test flyedit-test jobeditor-test jobs-test finder-test tour-test`, `make -C world jobs-test job-editor-test`. Every Location in the table was checked against the game's own list of files.
- **Live 2026-12-23, enemies** (`dskit probe strandfly --steps paths`): three MULEs with a route to Sam, once over open ground and once with a wall of six containers (36 m) across it. Before the mod told the
  game to build the ground there again they walked into the wall and stood there for 60 s. Since then all three went around it: the first was with Sam after 65 s, after 46 s without the wall.
- **Live 2026-12-23** (`dskit probe strandfly --steps row,whole-waves`): 40 pieces of fence and 12 containers from one piece each, each on its own ground; the MULEs of **Last stand** walked 88 m and were at
  Sam after 63 s.
- **Not seen yet:** more than two players, the Epic version. The Xbox version has no building from the air; the scenery of a job made
  elsewhere does not stand there (the addresses are not known).

<a id="wild"></a>
### The wild things: leaps, flying vehicles, led monsters, tar and giants (`jobs`)

How it works: [wild.md](design/wild.md). Building with them: [Strandbox](players/strandbox.md#the-wild-things).

- **Live 2026-12-24, one copy** (`dskit probe wild` and by hand in a kept copy; every picture looked at): leaps of 80 m flat and steep, landing unhurt; a cannon shot of 210 m; a pad set to 120 m that threw him 127 m downhill; a well, an updraft (12 m a second), a slipstream,
  a repulsor and low gravity; a gate gone through in the air; jets to 434 km/h, wings over the hills at 220 km/h, wheels of twice and three and a half times their size, one truck through all its shapes, ten wagons
  through a bend; the titan, the whale, the lion and the octopus climbed, led with the real keys, striking, left again, and the titan as the player himself; its rock thrown where he looked; tar on all bare ground with a rock as the only dry place, and tar that caught up
  with him; a body of 0.35, 3, 5 and 6 times its size, with the view and the steps of a giant.
- **Live 2026-12-24, two copies and a server on one PC** (`dskit smoke jobmatch`, parts `wild` with the titan, the whale, the lion and the octopus, `boss`, `giant`, `tar`, `arms`, `powers`; every picture looked at): each monster stands in the same place in both games, its
  strike throws the other player, who then rides along and takes it over when the first one gets off; a truck with jets, wings and five wagons is seen as it is; one is the titan, its life is one in both games and on the job's card, and once it is brought down both are told so and who
  was it stands there unhurt; one is five times as large, seen so by both, and five good treads put the other out of the run; the tar takes one, and the other is the last one standing; four crates of grenades and a rifle lie there for each of the two, one that was taken is there again
  after its time, and none is left after the job; with `powers=on` both leap 82 m side by side without any job.
- **What the arms do:** a hematic rocket or a hematic grenade takes 2,000 of the titan's 200,000 life, asleep or not, and about 100 a second while the blood burns. A speed skeleton was worn and taken off again with the job.
- **Found and fixed that way:** a well never let him go again, not even when the job was over; who had ridden a monster with **Seated riders** off never landed again; a giant walked on after the key was let go; a job loaded every enemy there is (1.4 GB) instead of its own; the whale stayed
  under the tar after its great strike and fell into every canyon; only the edge of a giant's foot counted; the monster's life was not its own in the job; whoever rode along at speed hung metres behind it in the other games.
- **Not led:** the ghost. Its fight ends as soon as somebody is within 5 m of it.
- **Game-free:** `make -C mod leap-test machine-test truckworks-test rig-test train-test changer-test beast-test giant-test jobs-test jobeditor-test flyedit-test`, `make -C world jobs-test job-editor-test`.
- **Not seen yet:** more than two players; the Epic and Xbox versions; a controller; any of it on two PCs.

<a id="night"></a>
### The light of a job, and lamps that shine (`jobs`)

How it works: [world-light.md](design/world-light.md). Using it: [Strandbox](players/strandbox.md#the-light).

- **Live 2026-12-25, one copy** (a kept copy and the flying camera; every picture looked at): night, evening, alarm, frost and gloom over the same place, each unmistakable; a sun at 6 degrees with long shadows and a golden sky, at 5 from the other side as a dawn, at 4 below the horizon as a night in which only lamps, signs
  and strands are seen; a job that turns to night as it begins and is the game's own again when it is over; **Night delivery** taken from the catalogue with the pad, placed and begun, its lamps, its crate and the rain of its BTs in the dark (not played to its end); seven lamps of six kinds in one job, each lighting from where its head is, a ruin red from within, a container with violet light on the ground around it; 80 to 90 pictures a second with them and without, on a PC that had other work as well.
- **Found and fixed that way:** a lamp ended the game in the next frame (it had nothing to draw it with); the ground turned black under a bright sky (its light was taken twice).
- **Broken in v0.9.0, found 2026-12-26:** a change of the same day, after these runs, left every lamp that stands in a job dark (a piece had become a copy of its line in the table, for a size of its own, and was no longer taken for a lamp), and one with a colour shone from the middle of its post. `lamps-test` now asks this of every piece, copy and line. Mended the same day, two games at once: all five lamps of the job of this section shine in both, and go out when it is over.
- **Game-free:** `make -C mod worldlight-test ambience-test lamps-test jobs-test jobeditor-test flyedit-test`, `make -C world job-editor-test`.
- **Live 2026-12-25, two copies and a server on one PC** (`dskit smoke jobmatch`, part `night`): it is night for both, five lights shine in both games, one of them red on the other player's body; dawn comes for the one who walks into its area and not for the other; the game's own day is back for both once the job is over.
- **Not seen yet:** more than two players; the Epic and Xbox versions; HDR.

<a id="shootout"></a>
### Shoot-outs: players shoot each other in a match (`jobs`, `hostile`)

How it works: [shootout.md](design/shootout.md). Building one: [Strandbox](players/strandbox.md#shoot-outs).

- **Live 2026-12-25, two copies and a server on one PC** (`dskit smoke jobmatch`, part `shoot`; every picture looked at): each begins in the base of their own side; rounds into a base and rounds 1.5 m beside somebody do nothing; rounds that hit cost blood; the one who has none left is knocked out, comes back in the base after
  the job's six seconds and plays on, unhurt; the other has 20 points for it, in both games, and both are told. The rounds were sent by the kit as a rifle's, not fired from one.
- **Found and fixed that way:** a round whose attack the hit player's game has no data for ended that game; the first hits cost nothing.
- **Game-free:** `make -C mod shothit-test shotsync-test shotrules-test jobs-test`, `make -C world jobs-test policy-test`.
- **Not seen yet:** a round fired by hand at a player who moves; more than two players; two PCs; a controller.

<a id="moving"></a>
### Scenery that moves, and back at the last checkpoint (`jobs`)

How it works: [moving.md](design/moving.md). Building with it: [Strandbox](players/strandbox.md#scenery-that-moves).

- **Live 2026-12-25, two copies and a server on one PC** (`dskit smoke jobmatch`, part `moves`; every picture looked at): a platform is at the same place in both games within 0.3 m, who stands on it goes with it and is seen on it by the other, and so is a truck; a gate that a trigger opens is up in both; a sweeping beam throws who
  is in its way.
- **Live 2026-12-25, one copy** (`dskit probe strandfly`, step `course`): **Obstacle course** from the catalogue run along its lift and its platforms; off its edge he stands at the last checkpoint again, unhurt.
- **Found and fixed that way:** the game's walker is neither carried nor pushed by a body that is put elsewhere, so the mod does both; a piece that moved while the game was still making it was asked for again and again and never drawn.
- **Game-free:** `make -C mod motion-test returns-test jobs-test jobeditor-test flyedit-test`, `make -C world job-editor-test`.
- **Not seen yet:** two PCs; more than two players; an area that sends people back; the Epic and Xbox versions.

- **Live 2026-12-26, two copies** (the same part): he jumps while the platform goes and comes down on it again, 0.6 m high; the ferry, the truck on it and the lift are at the same place in both games within 0.3 m. **One copy:** on a slab at 3 and at 10 m/s he stands still, walks and jumps as on the ground.
- **Found and fixed that way:** whoever stands on a piece was taken along with the game's teleport, which takes the speed out of its walker in every frame. So nobody could jump from a platform that moved (v0.9.0 has this), and whoever came down on one hung up to 0.6 m over it. Now his place and his capsule's are set, and his own motion goes on.
- **Live 2026-12-26, one copy:** a job closed while he stood on a ship 57 m over the land: he comes down unhurt. Before, he fell, died, and the game set him up there again. Back from trying a job with **F6** he is where he was before it.

<a id="routes"></a>
### Scenery along a route, and only with somebody near (`jobs`)

How it works: [moving.md](design/moving.md), [party.md](design/party.md).

- **Live 2026-12-26, two copies and a server on one PC** (`dskit smoke jobmatch`, part `escort`): a truck stands while nobody is near, goes with one player beside it and quicker with both, stands again when both have left, and the job is done for both at the end of its way. How far it is on its way differs by 0.4 m at most.
- **Live 2026-12-26, one copy:** the ferry and the train of **Moving** go their ways over uneven land. **The sky freighter** played to its end: shot up from the cannon onto its deck, walked and jumped there while it flew at 7 m/s, and through its three gates with it (2:34). A strand from the ground holds on to it, and takes him along.
- **Found and fixed that way:** the freighter is a model that the game only shows from far away and has nothing solid, so hidden floors go with it; a wagon that ran into a slope left him in it to the hips; what goes along a route went through the rises between its points.
- **Game-free:** `make -C mod track-test motion-test escort-test jobs-test`.
- **Not seen yet:** two PCs; Big Blue past its three camps with two players; more than two players on one ship; the Epic and Xbox versions.

<a id="portals"></a>
### Portals, strands and shoving (`jobs`)

How it works: [party.md](design/party.md).

- **Live 2026-12-25 and 26, one copy:** **The short way** played to its end, through every pair of its portals on foot and in the air; a fall into the one on the ground was a shot out of the other at 148 km/h. **On a strand** played to its end by a bot that uses the same keys: through all four gates, 43 s.
- **Live 2026-12-26, two copies** (`dskit smoke jobmatch`, part `party`): one shoves the other, and both games say so; one goes through a portal and stands before the other one 50 m away, in both games; one hangs on a strand, and the other game knows of it until he lets go.
- **Live 2026-12-27, two copies, shared pain:** one lost 299 of 1000 blood in a job where half of it is shared; the other lost 149.
- **Live 2026-12-27, two copies, tied together** (part `rope`): on a road 24 m up, one walked off the edge: the rope held him 10 m from the other, he hung there, climbed back up with **W** held and stood on the road again. Walking away on the road, he was pulled back at 10 m.
- **Live 2026-12-27, a second time, and what it found:** he went over the edge with the rope almost all out. The rope then ran straight through the road instead of over its edge, so that the way up led into its underside. The edge is now looked for as long as he hangs, not only in the first moment, and whoever hangs right under it goes up when **W** is held and not by himself (`make -C mod tether-test`, mutant LEAP_ROPE_SLACK). Not seen again since.
- **Live 2026-12-27, a third time, up from the rope:** whoever held **W** with his face to the open was carried off again by the hop that should put him on the road, ten times in nine seconds. That hop now goes straight up and then on to the edge, whichever way he looks and whatever he holds; he stood on the road after the first (`make -C mod tether-test`, mutant LEAP_EDGE_LOST).
- **Live 2026-12-27, two copies, the world that is ready** (`dskit smoke jobmatch`, part `ready`: PASS): twelve jobs on the shelves, each side's own locked for the others; an event announced by itself, open to everybody; the meeting place in both games with its six people, its boards, two rows of containers and the portal. The porter who greets there said what comes next and when (*The titan's guard, in 0:12*) and opened the list. That list no longer offers the way to the meeting place to whoever stands in it.
- **2026-12-27, More to play, by the launcher with its own server, no game started:** off, on and off again. On: the server's rule `open_play` was on, its quests and events were there, and the host's own game was set up with jobs, the job finder on **F11** and the Strandbox. Off: all of it was gone again. This found that the host's game had been left out: his launcher asked for his jobs before it turned the rule on (`make -C launcher jobs-test`, mutant JOB_TOKEN_OPEN_HOST).
- **Live 2026-12-27, the Steam and the Xbox version together** (`dskit smoke jobmatch`, parts `homes`, `rope`, `editor`): a home put up by one stood in the other's game, its owner was talked to there, it was changed and taken down again; both on one rope, over the edge of a road and back on to it; what one lost in blood cost the other half as much; a patrol recorded by walking it and kept in the draft. The parts passed; only the check that the pages make way for the chat was not possible in that setup (it passed between two Steam copies).
- **Found and fixed that way:** whoever was set down somewhere by the game counted as having gone through every portal on the way; a landing upset the BB for forty seconds, which is all of its nerves; whoever looked where he was going found nothing to hold on to.
- **Game-free:** `make -C mod portals-test leap-test jobs-test`.
- **Not seen yet:** a truck through a portal in a job of one's own; **Off the island** with players; two PCs; the Epic and Xbox versions.

<a id="online-save"></a>
### The save for Play online, and what you came for (`play_as`)

How it works: [launcher.md](reference/launcher.md#the-save-for-play-online), [job-finder.md](reference/features/job-finder.md#what-you-came-for).

- **Game-free:** `make -C launcher onlinesave-test`; `make -C mod finder-test welcome-test`.
- **Seen live 2026-12-26, one copy, players' build** (`MAINSERVER_PARTS=ready`): the launcher made the ready-made playthrough and started it; Sam stood in Lake Knot City with all the gear, the first line named
  F11 for who is here, F11 opened there, and after the game the player's own story was active again, unchanged.
- **Not seen yet:** the download of the save from a release, by a launcher that does not have it.

<a id="world-events"></a>
### World events

How it works: [world-events.md](reference/features/world-events.md).

- **Game-free:** `make -C world jobs-test` (mutants JOB_EVENT_ANYTIME, JOB_EVENT_ASKS_TOO); `make -C mod finder-test jobs-test`.
- **Live 2026-12-26, two copies:** one signed up at its card, the other with the play key once it was near; both were taken there, it began by itself, the same four enemies stood in both games (two for one player), and both had the points of an event. The three beginnings were made and played by two: **MULE storm** with thirteen MULEs in both games, **Night of the whale** with a tougher boss, **The titan's guard** with the titan and two groups of five.
- **Live 2026-12-27, two copies, side against side as an event** (`dskit smoke jobmatch`, part `battle`): two of different sides signed up, were taken there and each began in the base of their own side; the zone counted for the side of whoever stood in it, that side won 20 to 0, and both had the points of the event and twice those of the match for their side.
- **Live 2026-12-27, three copies** (`dskit smoke jobmatch`, part `three`): all three signed up at the card, were taken to the start and began together; the camp was as large as three make it (six MULEs instead of two) in each game, and all three had the points. Then a titan in a job for a group: it stood in all three games, a wound given in one was there in the others, and beaten in one it was beaten for all. The first try left somebody behind who stood 41 m from the start: whoever is that near was told to walk. Now everybody is taken there.
- **Not seen yet:** more than three players; players on different PCs; a whale of an event in both games (that of a quest was, 2026-12-27: before, a boss without the setting stood in one game only, and nobody could finish when that player died).

<a id="the-world-that-is-ready"></a>
### The world that is ready

How it works: [ready-world.md](hosting/ready-world.md).

- **Game-free:** `make -C world jobs-test places-test` (mutant READY_COMES_BACK): every job is accepted and listed, a changed one becomes the next version, one the owner took away stays away, the rule takes all of them out and back in, the hub makes room for the owner's own.
- **Played live:** see [quest lines](#sides), [world events](#world-events) and the hub under [homes](#homes): the documents are the same.
- **Live 2026-12-27, two copies, a fresh server** (`dskit smoke jobmatch`, part `ready`): all eleven jobs were on the shelves by themselves, the quest lines each said whose they are, an event came on its timetable, and the hub stood in both games with six people in it. The last quest of the Drowned was played to its end by two, 1:14. **The titan's guard**, the third event, came after that.
- **Not seen yet:** the same on a server hosted from the launcher with **More to play**.

<a id="homes"></a>
### Homes and other places

How it works: [places.md](reference/features/places.md).

- **Game-free:** `make -C world places-test` (mutants PLACE_ANYONES, PLACE_MANY, PLACE_ON_ANOTHER); `make -C mod finder-test`.
- **Live 2026-12-26, two copies:** one built a home with a tent, a container, a sign and somebody who lives there and let it stay; the enemies in the draft were left out. The other found it under **Homes**, went there and talked to that person; hid it and showed it again. Its maker opened it, put a second tent there and sent it again: the other had the new one. Taken down it was gone in both games.
- **Live 2026-12-27, two copies, the hub:** **A place to meet** stood in both games with its people, tents, boards and lamps; the porter there was spoken to, and the answer **What can I play?** opened the list.
- **Live 2026-12-27, two copies, a crew's home:** opened to the crew on its card, the other one of the crew changed it and sent it; the card said who did last, and one press brought back what its owner had left.
- **Live 2026-12-27, two copies, portals in places** (`dskit smoke jobmatch`, part `doors`): a pair led through the home; the one that stands alone in it led to the hub, and the one in the hub to somebody's home. Taken down, all of it was gone in both games.
- **Not seen yet:** a home after days, many homes near each other, players on different PCs.

<a id="passers"></a>
### People on the way

How it works: [passers.md](reference/features/passers.md).

- **Game-free:** `make -C world places-test`; `make -C mod build/unit && mod/build/unit`.
- **Live 2026-12-27, two copies:** on a path both games had from the server, the same person walked at the same place in both. Spoken to, they stood still, and the answer about what goes on opened the list. Asked whether something can be taken along, they handed over a crate; brought to the one who waited for it, the job was done and the server counted the delivery.
- **Not seen yet:** a path that came from a player's own walk being walked by somebody else hours later, several people near each other, players on different PCs.

<a id="sides"></a>
### Sides and quest lines

How it works: [factions.md](reference/features/factions.md).

- **Game-free:** `make -C world jobs-test`; `make -C mod finder-test`.
- **Live 2026-12-27, two copies:** the shelf has a card for each side; one joined, and the server kept it. A job that comes after another was closed until its first part was finished, then it was offered under the result and could be played. The points counted for the side.
- **Live 2026-12-27, two copies, what everyone does together:** the card **Everyone together** among the **Porters** said how far this week's goal is (43 %) after a few jobs and a match.
- **Live 2026-12-27, two copies, quest lines:** **Medicine**, **Stay in the light**, **What they won't miss** and three more of the nine were played from their beginning to their end: talked to, fetched, walked along with, brought. **This camp is ours** counted every group for both players and brought the next one; it was not played to its hundred points.
- **Not seen yet:** the ranks over days, a job only for one side with players of two sides, more than two players.

<a id="crews"></a>
### Crews

How it works: [crews.md](reference/features/crews.md).

- **Game-free:** `make -C world jobs-test`; `make -C mod finder-test`.
- **Live 2026-12-27, two copies:** one began a crew with a name; the other was told of the invitation, found it first under **Right now** and joined. The mark stood before the name on the name tag, and a finished job gave the crew its ten points.
- **Not seen yet:** asking somebody along from **Who is here** (the test's server knows no accounts), a crew over days, more than two players.

<a id="porter-level"></a>
### Porter level

How it works: [porter-level.md](reference/features/porter-level.md).

- **Game-free:** `make -C world jobs-test` (mutants CAREER_FALLS, CAREER_FORGETS, CAREER_TELLS_ALL); `make -C mod finder-test`.
- **Live 2026-12-26, two copies:** the first card of **Porters** says level 1, Newcomer; six deliveries told to the server make it level 2, which is said once, and stands on the card and on the name tag the other player sees.
- **Not seen yet:** the lists of others in a game (the test server knows no player keys).

<a id="undisturbed"></a>
### Undisturbed: a camp that leaves whoever plays alone (`jobs`)

How it works: [jobs.md](reference/features/jobs.md), "Enemies of the world".

- **Live 2026-12-26, two copies in one camp** (four awake MULEs, twelve looks over a minute, the player set down 2 to 8 m before the nearest again and again): with the rule every MULE stays calm and goes on with his round, in both games. The same race without it: all of them fight at the first look, and ten of them are after the player in the end.
- **Live the same day, a camp that is after the player when the job begins:** within two minutes seven of its nine MULEs are calm in both games and nobody is attacked; two keep their weapon up, one of them walking about, the other on one spot.
- **Found and fixed that way:** with their eyes covered the MULEs still came, since the game tells them of the porter in other ways too ([enemy-perception.md](../research/enemy-perception.md)).
- **Game-free:** `make -C mod muletold-test poles-test perceive-test muleengage-test`.
- **Not seen yet:** a scan pole that finds the player; two PCs; the Epic version. The Xbox app's version has only part of it.

<a id="catching"></a>
### Catching each other, and hide and seek (`jobs`)

How it works: [party.md](design/party.md).

- **Live 2026-12-26, two copies and a server on one PC** (`dskit smoke jobmatch`, part `party`; every picture looked at): who catches first waits out the head start, in hide and seek in the dark with a countdown; a touch is one in both games, and the other way round afterwards; both see the seconds of both; hide and seek is over in both when the last one is found, with the same result.
- **Found and fixed that way:** nobody was told of the last catch, with which it is over.
- **Game-free:** `make -C mod jobs-test`.
- **Not seen yet:** three players or more, for whom it is meant; two PCs; the Epic and Xbox versions.

<a id="crates"></a>
### Crates to steal (`jobs`)

How it works: [raid.md](design/raid.md). Playing it: [Strandbox](players/strandbox.md#crates-to-steal).

- **Live 2026-12-25, two copies and a server on one PC** (`dskit smoke jobmatch`, part `raid`; every picture looked at): both crates stand in their bases in both games; who takes the other side's has it over the head in both, brings it home for the points, and both are told; one that lies outside is sent home by its own side; whoever is
  knocked out drops it; the match ends for both.
- **Game-free:** `make -C mod raid-test jobs-test`, `make -C world jobs-test job-editor-test`.
- **Not seen yet:** sides of more than one; two PCs; the smaller crate over the head since then.

<a id="people"></a>
### People in a job (`jobs`)

How it works: [people.md](design/people.md). Using them: [Strandbox](players/strandbox.md#people).

- **Live 2026-12-25, one copy** (`dskit probe strandfly`, step `talk`; every picture looked at): they stand and sit in their poses, turn to whoever comes, call out, and speak in a picture of their own with the words written as they are said and the answers under them.
- **Live 2026-12-25, two copies and a server on one PC** (`dskit smoke jobmatch`, part `people`): somebody stands in both games; one player asks, takes the second answer and only a message comes; asked again, the first answer brings its enemies in both games; the other player hears the rest without being asked again; they are gone with
  the job.
- **Found and fixed that way:** the key that ends a talk also opened the pause menu; an answer that brings enemies could be given twice.
- **Game-free:** `make -C mod acting-test talkview-test jobs-test jobeditor-test flyedit-test`, `make -C world job-editor-test`.
- **Not seen yet:** two PCs; a controller; the Epic and Xbox versions.

<a id="people-who-walk"></a>
### People who walk (`jobs`)

How it works: [people.md](design/people.md#walking). Using them: [Strandbox](players/strandbox.md#people-who-walk).

- **Live 2026-12-25, one copy** (`dskit probe strandfly`, step `walks`, and by hand; every picture looked at): a guard walks his route while he is chosen, over uneven ground with his feet on it; somebody who sits on the ground gets up once told to come along, follows the player round, waits and comes on when told so,
  comes after him from a jump of 170 m, and the job is done with his message when both are at the delivery point. A route through two containers goes round both; somebody with their back to him turns round when he talks to them, and steps aside when he walks into them. A guide goes ahead in the dark with a light that falls on the ground and on him.
  With a truck two of them ride along, in the cab and on its back, also at speed, and get out with him; on a trike one sits behind him. On a lift both somebody who stands there and somebody who walks about go up and down with it.
  Near MULEs who are up they duck with their hands on their head; near a BT they crouch with a hand over their mouth, and Cliff does not.
- **Live 2026-12-25, two copies and a server on one PC** (`dskit smoke jobmatch`, part `walkers`): one player takes somebody along, the other one takes them over and brings them to the delivery point, and the job is done for both. In both games they were at the same place, to a centimetre; somebody who walks about by themselves to half a metre.
- **Found and fixed that way:** alone, without a server, whoever came along counted as left behind; somebody placed with their back to you talked over their shoulder; whoever sat turned like a figure on a plate; the way back past them was walked to its end first; a guide waited for somebody who had overtaken him; with the end of the job one of two players missed the message; nobody was afraid while a job was tried out, nor of the BTs a job brings itself; the light somebody carried burnt them out.
- **Game-free:** `make -C mod walking-test strolls-test acting-test jobs-test jobeditor-test flyedit-test`, `make -C world jobs-test job-editor-test`.
- **Not seen yet:** two PCs; riding along with another player; a controller; the Epic and Xbox versions.

<a id="signs-in-a-job"></a>
### Signs in a job (`jobs`)

How it works: [signs.md](design/signs.md). Using them: [Strandbox](players/strandbox.md#signs).

- **Live 2026-12-25, one copy** (`dskit probe strandfly`, step `signs`; every picture looked at): letters of light, a board and an arrow from before, from the side and from behind, one of 6 m letters read from 95 m away, one chosen with its rows, and as whoever plays sees them, with Sam before them.
- **Found and fixed that way:** letters of light were hardly read before a bright sky, and have a dark edge now.
- **Game-free:** `make -C mod jobs-test jobeditor-test flyedit-test sight-test`, `make -C world job-editor-test`.
- **Not seen yet:** two copies; the Epic and Xbox versions.

<a id="statues"></a>
### Statues (`jobs`)

How it works: [the size of a piece](../mod/game_offsets.md). Using them: [Strandbox](players/strandbox.md#what-there-is-to-place).

- **Live 2026-12-25, one copy** (`dskit probe strandfly`, step `gallery`; every picture looked at): all 17 people and 12 BT figures, the boots, helmets, bombs, bullets, the helicopter, crystals, miniatures, the animals and the house of blue light, each at its size; a Higgs of 75 m seen over the valley; a new size takes the place of the old one.
- **Found and fixed that way:** figures were 4 cm high and gone from 12 m on, for a piece has no size of its own in the game: its parts are told how large they are and seen from as many times as far. Seven pieces that show nothing are gone.
- **Game-free:** `make -C mod scenery-test scene-test jobs-test`.
- **Not seen yet:** two copies; many large ones at once; the Epic and Xbox versions.

<a id="cameras"></a>
### Cameras in a job, and how it ends (`jobs`)

How it works: [film.md](design/film.md). Using them: [Strandbox](players/strandbox.md#cameras).

- **Live 2026-12-25, one copy** (`dskit probe strandfly`, step `film`; every picture looked at): a camera shown from the building screen, and one that an answer brings, with black bars, words and a slow move along; the end of a job with him in the picture from before him.
- **Live 2026-12-25, two copies and a server on one PC** (`dskit smoke jobmatch`, part `opening`): a published job with an opening is seen by both when they come to its start, ends by itself, and is shown once.
- **Game-free:** `make -C mod film-test talkview-test jobs-test jobeditor-test flyedit-test`, `make -C world job-editor-test`.
- **Not seen yet:** two PCs; a controller; the Epic and Xbox versions.

<a id="pick-ups"></a>
### Things to pick up (`jobs`)

How it works: [picks.md](design/picks.md). Using them: [Strandbox](players/strandbox.md#things-to-pick-up).

- **Live 2026-12-25, one copy** (`dskit probe strandfly`, step `picks`; every picture looked at): crystals of six colours and all six others placed, their settings and rules; each taken in a run by going through it: the leaps, the speed, the shield, the blood, the size of a giant and a surprise; eight of eight crystals counted, and the
  job was done.
- **Found and fixed that way:** only the first of several sounds in one file was heard; the colour of a crystal could hardly be told in play.
- **Game-free:** `make -C mod picks-test cues-test scenery-test jobs-test jobeditor-test flyedit-test`, `make -C world jobs-test job-editor-test`.
- **Not seen yet:** two copies; the two ready jobs played; up on a tower; a controller; the Epic and Xbox versions.

<a id="strandbox"></a>
### Strandbox, the job editor (`strandbox`)

How it works: [strandbox.md](reference/features/strandbox.md).

> **2026-11-23, game-free.** `make -C mod jobeditor-test` (four mutants) and `mod/test_strandbox_world.py` (the real mod
> in the fake world through the real `coop-world`: opened from the debug menu, a line walked, checkpoints, an area with
> a message, a MULE trap, save, copy, the dry run to the finish, publish; off without `strandbox`, a mutant build);
> the config's default in `mod/unit.cpp` (`CONFIG_STRANDBOX_DEFAULT_ON`). Passed.

> **2026-11-23, game-free (F6).** `mod/test_strandbox_world.py` `key` (Strandbox opened, hidden and shown again with
> F6 alone, without test mode or the debug menu; mutant build `MOD_MUTANT_STRANDBOX_KEY_MENU`) and `gate` (F6 does
> nothing without `strandbox`); `mod/unit.cpp` (`CONFIG_STRANDBOX_KEY_DEFAULT`); `make -C launcher jobs-test` (the
> publishing setting writes `strandbox_key`; `JOB_STRANDBOX_KEY_UNWRITTEN`). Passed. Not run in the game.

> **2026-11-23, live.** The first live check found two faults, fixed the same day: the dry run waited for a go (it now
> starts itself with the countdown at the start), and publishing was refused while the dry run ran (the draft can now
> be saved, copied and published meanwhile); the editor's telop is paced as the job's caption. Strandbox then passed
> live on 2026-11-23.

> **2026-11-23, live (reported check), two copies.** The Strandbox editor loop. Result: passed. Unknown: Strandbox's
> own key (**F6**) without the debug menu.

<a id="open-world-spawners"></a>
### Open-world spawners and traps (`puppet.cargo` `catcherat`, `catcherfar`, `mulereinforce`; job traps)

Commands: [debug-menu.md](reference/debug-menu.md#open-world-spawners); offsets: `mod/game_offsets.md`, "Open-world
spawners".

> **2026-11-23, game-free.** `make -C mod spawners-test`: the guards, the request order, the territory check, the
> cleared spheres, the kept territories, the stand-in scene record, the arena references, the mission checks, MULE
> reinforcement and release; 38 mutants. Passed.

> **2026-12-07, game-free.** `mod/spawners.cpp` is in parts (`spawners_internal.h`): the player part (`spawners.cpp`,
> `spawners_mule.cpp`, `spawners_human.cpp`, `spawners_higgs.cpp`, `spawners_native.cpp`) and the lab verbs
> (`spawners_lab.cpp`, lab builds only; `labOnly` lists them and a release build refuses them). `make -C mod
> spawners-test higgs-test humanload-test muleat-test bossapi-test` pass; a release `mod.dll` links without the lab
> part. Not run live since.

> **2026-11-23, live.** A catcher fight at a BT area by `catcherat`, its end with `catcherat_end`, MULE reinforcements
> and their release. The cleared sphere a trap fight leaves was found ({x, y, radius, seconds left}, a 300 s countdown)
> and is now taken out (`catcherat_end 101`). A MULE let expire by the game was held while the porter lay knocked out
> beside it. 350 m outside a BT area the game picked no territory (its own territory check wants catcher spawn points
> in range): `catcherat_move` now asks that check first and refuses with the reason.

> **2026-11-23, live.** `catcherfar`: a kept quad territory listed again with no scene record crashed the game's pick
> (`0x29fb885`); with the mod's stand-in record a quad fight ran 1 km from its BT area and was put back cleanly. A titan
> or whale kept in its arena and fought far away crashed the game after the fight began (in the titan's damage
> component and the whale's strand-object controller); they are refused away from their arena. In the private room,
> after the titan's replay, the held arena scene, collection and body object outlived the replay but the body link did
> not; `arenarestore` re-streamed the titan's body data in the room. Holding the titan's arena (`arenakeep`) crashed the
> game at the Game Over and load transition (the titan actor's update sent a null parameter resource to its damage
> component): a whale or titan arena is now refused unless `arenakeep 1` (39 mutants). Result: a far catcher fight anywhere passed; the
> titan's arena restore in the room passed. The open-world catcher traps of jobs passed live the same day.

> **2026-11-23, live.** Missions: started from the world, the Boss Battle replay missions stayed queued; the game's start
> check says yes in the open world for 16 replay ids; a replay mission started from open ground is taken off the queue,
> begun, then ended by its own graph at once. The private room's direct exit (`privateroom 0`) was followed twice by a
> fault and a hung main thread, also from a settled room: it is refused.

> **2026-11-23, live (reported check), two copies.** Far catcher fights, run again as a regression. Result: passed.
> The one-copy titan research and the whale, not verified, are
> [research records](verification/offsets.md#boss-and-room-research), not player features.

<a id="bt-struggle-assistance"></a>
### BT struggle assistance (`group_pull_free`, opt-in; 2026-11-21)

Implemented bounded native progress assistance on N before optional blood fallback. The drag-state chain was corrected after a read-only live probe (2026-11-22: through the controller, not `porter+0x54c8`); no assist has run live yet. Static native increment/release signatures match the pinned executable. Fake-memory guard and exact-write tests pass; live phase availability, release and catcher cleanup remain unverified. See [Helping a caught player struggle free](reference/features/rescue.md#helping-a-caught-player-struggle-free).

<a id="watching-another-player"></a>
### Watching another player (`spectate`, opt-in; 2026-11-21, camera stack 2026-11-22)

Live: the stack route shows the other player (the pushed FlyoverCameraEntity on top, 4.5 m behind them, no override; popped once on stop, porter camera and input restored). Fixed after it: the pad script's input is held back from the game during a watch (its Esc had opened the pause menu, which hid the bodies and refused the next watch), and a remade body is followed (`retargets`). Live once (first version): the free-follow write on the porter's `CameraEntity` does not hold (its third-person component writes it every frame); the override detection stopped it cleanly and Esc restored everything. Now the camera-stack route (static pass on `ds.exe`, `game_offsets.md` "Pushing a camera for the watched player"): the mod copies the resource of a plain `CameraEntity` on the local player's camera stack (no third-person component), creates one camera through the bodies' creator, pushes it with the game's ActivateCamera (`0x23c3070`), writes it behind the watched body every tick and frame, and pops exactly that camera with DeactivateCamera (`0x23c4b30`) on every stop path after re-reading the stack (never a camera of the game). Live: the stack held only the porter's camera; copying its resource crashed the game (its components need the porter as parent), so a template must now be below the top and unparented, else the route refuses before any game call and the free write runs as fallback (`push_refusal`). Probe: only the porter's camera on the stack (its third-person component is the DS subclass, run-time id 6445; the check now covers both type records) and no player game camera; a camera without a resource cannot pass the game's post-create step (it reads the resource unchecked). Probe: the porter camera's resource carries the DS third-person component resource and the DS porter parameter block is empty: no safe camera source in play, so a watch now refuses before any game call ("no plain camera to copy"), gives input back and the roster shows the map marker. New source (not run live): the camera resource the game keeps in `GameLibSystemAssets` (+0xc8); probe: a `FlyoverCameraEntityResource` with no components, resident across Photo Mode; it makes a `FlyoverCameraEntity` that moves only its view offset by itself and that the game pushes unparented for its flyovers. The mod pushes its own copy and writes it behind the watched body; anything else refuses as above (`game_offsets.md`, "A camera resource the game keeps loaded"). Status adds `stack_ready`, `route`, `pushed`, `camera`, `stack_depth`, `stack_top`, `pushes`, `pops`, `pop_skipped`, `push_refusal`. Tests: `mod/spectate_test.cpp` (35 mutants), `CONFIG_SPECTATE`, `mod/test_spectate_group.py` (free route in the fake world, two mutant builds). Unknown until a live run of the stack route: a plain camera to copy on the stack, nothing else moving the copy, streaming/audio, gamepad hold-back; see [Watching another player](reference/features/spectate.md).

<a id="group-play-polish-other-players-death-animation"></a>
### Group-play polish: other players' death animation (`others_death_pose`) & Photo Mode guard (2026-11-21)

Built and tested without a game. Live with two real copies (2026-11-22): the Photo Mode part passed; a real death showed nothing on the watcher, because the dying game's death camera marks its presence `ds::PrivateRoom` before its `ds::Down` arrives. Fixed game-free since (a hidden but connected player whose presence says Down is dying in their own event: they collapse and lies where they were last seen, `mod/README.md`); the death part is not run live again. Opt-in `others_death_pose` (`mod/death_pose.h`, group play only, no new wire kinds, off by default) drives a downed player's body through collapse (`Is_Dead=1, Temporary_Bool0=0` + single `Action_Rewind` + smooth `laidProgress` pitch at a locked anchor), flat lying (`Temporary_Bool0=1` without a second rewind), and a brief hide before respawning upright when `ds::Down` clears (`DEATH` log lines, `death_pose` status). Photo Mode guard (`mod/photo_mode.h`, `EDSUIMenuPageId::PhotoModeMenu` slot 16) freezes shown bodies, gear, cases, vehicles and carts while Photo Mode pauses gameplay, keeps relay `HELLO` position from dropping if `PoseReader` flickers, avoids marking `ds::PrivateRoom` from `inEvent`, and grants 3 s resume grace (`Double::resumeGrace`, `PHOTO` log lines, `photo_mode` status). Tested with `death_pose_test.cpp` (10 mutants), `photo_mode_test.cpp` (9 mutants), `double_test.cpp` (`GRACE` mutant), `others_test.cpp`, config mutant `CONFIG_OTHERS_DEATH_POSE`, and `test_death_photo_group.py` through the real `coop-world` with two mutant `.so` builds. Unknown until live: `DSPlayerAKukanEntity` collapse clip appearance under `Temporary_Bool0=0`, `laidProgress` alignment on slopes, exact Photo Mode `EDSGameState` bit(s), and whether `hook_PeekMessageA` / `FixedPositionMover` pause as inferred (`mod/game_offsets.md`, "Other players' death animation and Photo Mode").

<a id="live-web-map-and-dashboard"></a>
### Live web map and dashboard

Built and tested without a game; not run live. [Live web dashboard](hosting/administration.md#live-web-dashboard): bundled page, token/signed owner access, opt-in player access (`dashboard=players`), area coordinate map, structures and reported levels/likes, bounded recent events/chat, relay health; access/privacy mutants and socket checks. Named region mapping and live/browser rendering remain unknown.

<a id="proximity-voice-chat"></a>
### Proximity voice chat (group play, opt-in; 2026-11-21)

Built and tested without a game; not run live. Opt-in server policy (`voice=on|off`, off in all presets, shown before joining), launcher `DSV1` voice relay attached to authenticated local broadcast players, 30 m linear distance gain, original MIT G.711 codec, anti-aliased capture/render resamplers, clock sync, PTT/activity gate, bounded jitter/mixing, launcher Settings UI (mode, PTT key, volume, mic/output devices), Play tab mute/deafen/stop controls, and thin Windows shared-mode WASAPI + UDP worker (`voice_wasapi_win.*`). Pure tests, real UDP loopback tests against `coop-world` (0 m / 15 m / 31 m RMS attenuation), and protection mutants pass on Linux; `deathstranding-coop.exe` cross-compiles with MinGW. Not run on Windows or with a game: WASAPI device compatibility, UI layout on screen, and audio quality under load are unknown; [design](reference/voice.md) and [live checks](verification/launcher-proxy.md#proximity-voice-chat).

<a id="go-to-another-player-in-group-play"></a>
### Go to another player in group play

Built and tested without a game; not run live. The launcher's group config turns it on with a notice token; the server's rule decides. P picker, keys-server travel rule (off by default), mutual friends, fresh state/position, cargo limit, cooldown, target notice and native player teleport with known-structure clearance and arrival/fall checks. Positive ground-hit/streaming and arbitrary terrain clearance remain unverified; see [Go to another player](reference/features/travel.md).

<a id="launcher-opt-in-for-new-group-play-features"></a>
### Launcher opt-in for new group-play features

Built and tested without a game (2026-11-21). Settings > Co-op rules: "New group-play features (not yet tested in a real game)", off by default, saved per player. Group hosts and joiners enable signals, shouts and rescue; with a notice token also handover (H), lost-cargo notices, materials and signs. Shared lockers need no mod key. Actual configs checked with the mod parser; one omission mutant per key and a setting-bypass mutant. The Windows control and feature behavior still need live checks ([launcher.md](reference/launcher.md)).

<a id="finding-the-group-play-features"></a>
### Finding the group-play features (hold F1; README "Playing together on a server")

Built and tested without a game; not run live. H explains handing held cargo to the player next to you, using the configured key only when enabled and available; N explains giving blood to a nearby downed or caught player. Help tests cover B, L, H and N independently, together and disabled, with mutants for missing H/N lines and showing them when disabled. The player guide explains signals, signs, lost cargo, lockers and materials through their usual game controls, and the launcher's "New group-play features" setting.

<a id="alpha-for-outside-testers"></a>
### Alpha for outside testers (v0.1.0-alpha.1, published 2026-11-18 as a GitHub pre-release)

Live on two PCs with separate Steam accounts and real Steam installs (2026-11-17/18; `docs/RELEASE-NOTES-v0.1.0-alpha.1.md` has the details): Setup (single file; finds the game, checks the build, installs `avrt.dll` with receipts, the launcher into the co-op data folder, shortcut; Uninstall leaves the game folder as it was), the launcher's Steam path (ticket taken by the proxy, the mod started; two fixes found that way: the ticket now turns on the game-thread observer, and Play is refused while any copy of the game runs), a two-player lobby across the PCs over Tailscale (invite, Ready, the host's save sent and re-signed, both games started; bodies, gear, cases and names both ways), group play through `coop-world` with the public rules and player keys on a Linux machine (both launchers joined by the group invite and both games met through the relay), test saves (a separate download, signed for each player), F2 bug marks with their flight file, and the diagnostics zip (its exporter fixture passes on Windows). Players are named on a keys server by their launcher, never by their Steam name. A rented server on a public address ran on 2026-11-18: two PCs in one home met through its relay over the internet. Found by playing this release, fixed for the next one (2026-11-18, live with two real games in broadcast mode): its group play config left `others_gear` and `others_carry` off, so players in a group did not see each other's gear or carried cases (now on, cases for the nearest 4); and a made body's own Odradek arm and harmonica stayed visible in the air while the body was parked or hidden (now hidden with it, read from the game's entity flags). Not run: players in different homes behind other routers, Setup's administrator prompt for a user who is not elevated, a real game crash.

<a id="private-strand-server"></a>
### Private strand server

`world/` exists; two copies sign in and exchange built objects (see the `online_server` rows below). Not everything is drawn or kept yet. Why (static, 2026-11-17, `mod/game_offsets.md`, "Why a served rain shelter is taken down and a served bridge is not drawn"): the receiving game builds another player's bridge only when its porter is at least 1 km away from it or during a load, and probably holds another player's structure to a stricter spacing than the builder's own; both are the game's rules, not fields the server sends. Live later: bridges built with `build_received`; rain shelters taken down after a floor recheck, most likely by the area check that follows it (static, row "Other players' structures built when received"). Since then (2026-11-17): with `build_received`, served bridges and rain shelters are built and kept (row below).

<a id="the-players-own-strand-from-the-game"></a>
### The player's own strand from the game

A reader built without a game (2026-11-17, `mod/own_strand.h`; only its structure reader is used, by `build_received`): the porter's structures are the construction records of a Player variant, their online objects those whose creator is the signed-in player (the game's user 1, an area's second list); joined by online id with letter, area, position and level. Likes are not read from the game; where it keeps them is unknown. Which string the game takes as its own creator id, and so whether it would take back objects a server hands it as its own, is unknown. Static research only (`mod/game_offsets.md`, "The player's own strand").

<a id="other-players-structures-built-when-received"></a>
### Other players' structures built when received (opt-in `build_received`, on in the launcher's group play)

Built and tested without a game (2026-11-17, `mod/received.h`). Live the same day (`mod/game_offsets.md`, "Received structures built"): a served bridge stayed unbuilt near the porter and at 1378 m, served rain shelters were taken down within 1 to 3 s, and one byte of a fresh record (`+0xaa`: 0x10 set, 0x20 cleared) made the bridge stand at once. Live with the mod's scan (the same byte, written on the game thread at each tick): a served 30 m bridge built at once, unloaded at 1.3 km and built again on return; a served rain shelter was never seen, because the game makes, walks and refuses it inside one frame (static, "Received structures kept from their first frame"). So the option now also changes two bytes of the game's request builder for a server's answer, once, before the game signs in: the records are made with those flags and built in the frame they are made, like the save's received structures; only requests built from an answer are affected. Live with that change (2026-11-17): the change was made ("RECEIVED answer requests changed") and a served 30 m bridge was built straight from the answer (no scan write needed), unloaded at 1.3 km and built again on return; a served rain shelter was still removed with no record left, so the range and placement checks are not what takes shelters down. Why (static, 2026-11-17, `mod/game_offsets.md`, "Why received rain shelters are removed"; durability, the per-kind counts and the flag byte 0x39 ruled out): about a second after it is made a received shelter is told to recheck its floor (bridges never are), and the game then runs its floor check and, for another player's structure, an area check (not inside an unconstructable or a construction-offline area), either of which marks it for removal; the area check is the likely one (medium). So the first byte of the request change now sends the builder's store of 1 to request `+0x63e` instead of `+0x62d`: the records are also made with the area check done (object `+0xaf` 0x20), as the save's received structures are; no field of the server's answer can set it. Not run in a game yet. The game's placement and area checks are skipped for received structures, so one may overlap a structure of the player's world (the server keeps one answer's objects of a kind 20 m apart, nothing more) or stand where the game keeps other players' structures out; the floor check stays. Fake-memory tests, eighteen mutants and a config mutant. Unknown: whether a structure built this way stays after a load, and the scan's cost per tick in a game. Rain shelters live (2026-11-17): with the request change that also marks the area check done, a served rain shelter placed on the ground was built and still standing minutes later; the shelters served earlier had been placed about 40 m under the ground, which the game's floor check removes. The launcher writes it into every group config (2026-11-17, [launcher.md](reference/launcher.md)): on unless the player turns off the Settings box "Build other players' structures when they arrive", whose text says what is skipped; game-free tests and two launcher mutants, not yet started from the launcher in a game.

<a id="offering-the-existing-strand-to-our-server"></a>
### Offering the existing strand to our server (opt-in `offer_strand`, on in the launcher's group play)

The game's own retry is live (2026-11-17, one real game, Episode 3 save, signed in to `coop-world`; `mod/game_offsets.md`, "Offering the player's existing strand"): with the porter within 15 m of one of the save's own 30 m bridges with no online id, the game sent `createObject` by itself within 40 s, the server stored it and the record took the server's id. The mod's option is live too (2026-11-17, the same save and server, the player's `offer_old` set to yes): it found 13 own structures with no online id and 13 with an id of the original service and left 4 out; it had the game re-send the 13 (ladders, posts, climbing ropes, a charger; areas 102 to 205), which the server kept under their own ids, then upload the 13 others (ladders, a climbing rope, two chargers, a 30 m bridge, a safe house), each record taking the server's id; 26 objects under the player, none refused, none deleted by the game, about 3 minutes in all, no fault, saves unchanged. Not yet seen: another player's game receiving them. How it works ([Offering your existing strand](reference/features/strand-server-client.md#offering-your-existing-strand)): while signed in to the server its config names and that server says the player's older strand may be offered (their `offer_old`, now in the server's notices answer read with the notice token), it asks the game for the save's own structures one at a time, through the game's own calls on the game thread (`0x2c9ed40` for a record with no online id, the uploader's re-create for one with an id of the original service), each code and the uploader checked before the call, and waits for each one's id, its leaving the game's queue, or a minute. The server keeps an id of the game's shape that a re-create brings, answers the same object for the same player again, refuses another's, and takes the original service's accounts out of the materials it stores and hands on ([An object's own id](reference/server-api.md#an-objects-own-id)). Fake-memory and scripted tests, thirteen new mod mutants, a config mutant, a fake-world check (with a mutant build) that the server's word is read and nothing told, seven new server mutants. The game uploads a record far from the porter when asked (live: records hundreds of metres away and in other regions). The launcher writes it into every group config that has a notice token (2026-11-17, [launcher.md](reference/launcher.md)): the player's choice on the join screen (`offer_old`, kept by the server, default no, the choice now saying that yes uploads their save's structures one by one) decides whether anything is offered; game-free tests and a launcher mutant, not yet started from the launcher in a game.

<a id="collections-structures-shared-as-a-text-string"></a>
### Collections: structures shared as a text string (`DSK1-...`)

Built and tested without a game (2026-11-18, [collections.md](reference/features/collections.md)): the launcher's "My strand on this server" makes a collection of the selected rows, or of everything the player built on the server within a radius of where their game is (the server's relay reports each player's place, and a broadcast player's facing while another is near), copies it to the clipboard and writes a `.dsk` file; "Import a collection" pastes or loads one and has the server make its structures as the player's uploads, at the original place or here (moved to their place, turned by their heading, in the area of the nearest object the server knows), under the policy (new settings `import`: everyone, members, owner, nobody, public preset members; `import_cost`: free, materials recorded only), the per-player limit, the hard cap and the `spread`. Live (2026-11-18, `collection_smoke`): imported at the original place on a second server, the importer's own game, handed them as its own player's, set them to Fail and did not build them; so the server now keeps the importer as their owner (limit, withdrawal, likes, review) and tells every game, their own too, another builder, their "collection builder" (`lookup`: "Name · collection"), and every game is handed them as another player's (not yet run with a game). The format: a versioned compact binary with a CRC-32 in Crockford base32, at most 200 structures and 16384 characters, refused whole when cut, changed or not in its canonical form; fuzzed under the sanitizers. Tests: four C++ suites, two socket tests (the built server with stand-in games; the launcher's side), twenty-three mutants. Not built: solo (no server), anything in the game's own menus. Unknown until a live run (`collection_smoke` again): whether the importer's game builds them told as the collection builder's, whether it places one with a neighbour's area and cell, and whether a turned rope or bridge points the right way. Not seen on a screen.

<a id="roads-signs-and-lost-cargo-through-the-server"></a>
### Roads, signs and lost cargo through the server

Static research (2026-11-17, `mod/game_offsets.md`, "Roads, signs and lost cargo through the server"): the game's highway ledger asks `getHighwayResources` for up to ten of its auto-pavers every 300 s after sign-in (and for an area's pavers at once when the area connects) with the resources roads take, and sends a player's paver deliveries as `devoteHighwayResources` deltas; per paver and resource it takes what grew in a running total `n` of the others' contributions, at most a share of each requirement (a factor from game data, not read), and shows the contributors and their likes (high for the shapes and the arithmetic). Built without a game (2026-11-17, [Roads paved together](reference/server-api.md#roads-paved-together)): `coop-world` adds up what each player puts into each paver and answers each player with the others' total and their own apart (never their own in `n`, their game has it), the contributors most first with their likes, and highway likes; contributions count for the others exactly while an upload of that player would be shared at once (offer_builds yes, accept_offers auto, build allows them), a withdrawal of everything and remove-player take them back, the world file keeps them; twelve mutants. Not run with a game: the ask and answer as read, the share the game takes, whether a restarted game takes the whole `n` again, and whether `share_roads` on as well counts a partner's materials twice. Signs (`t`) are ordinary `createObject` uploads with the sign's kind in `st` (an `EDSSignboardType` name) and a comment object in `c`, which the server already stores and serves (as `cm`) through the same curation; no game has been handed one. Lost cargo goes through the mission calls (`addMissions` with `mt` and `omt` as `EDSMissionType` and `EDSOnlineMissionType` names, `findMissions`, `setMissionProgress` with an `EDSMissionState` name, `getOrderedMissions`, `deleteMissions`) and road paths through `findQpidObjects` `ro`, `getRoadData` and a reserve-upload address: shapes read, meaning medium to low, not built (plans in the research section). Live checks to run first: the same section, last list. Live (2026-11-17, one real game, Episode 3 save, signed in to `coop-world`): the game asked `getHighwayResources` for 8 of its pavers about 5 s after sign-in and the server answered with another player's contributions, but the game took none of them (paver 2042 and 252 unchanged, also in the materials it holds but has not counted); the pavers the original service had filled stand at a fixed share of each requirement (paver 2501 at 40 %), and the game's own conditions per paver (a ledger entry, the paver before it built, a share drawn per paver) decide; a reading of those per paver is built and not yet run. The mod's paver test command does not send `devoteHighwayResources` (only a delivery at the paver's terminal does).

<a id="lost-cargo-through-the-server"></a>
### Lost cargo through the server (the game's mission calls; mod option `lost_cargo_notices`)

Built and tested without a game (2026-11-20; [Lost cargo](reference/server-api.md#lost-cargo), [Lost cargo through the server](reference/features/lost-cargo.md)); this replaces the lost cargo part of the row above. Static research (2026-11-20, `mod/game_offsets.md` "Lost cargo (missions)"): the answer class of each mission call (`addMissions` `{"ms":[...]}` in the order sent, `findMissions` and `getOrderedMissions` `{"missions":[...]}`, `setMissionProgress` one mission), the enum values, which cargo the game sends as lost and how (`mt` LostObject, `omt` Private for ordinary cargo and Dynamic or Static for an order's, cases with the item hash and the place in centimetres), its caps per kind, and the reader of each answer (high for the code read, medium for when the game sends it). `coop-world` keeps each player's missions with an id of its own, hands the others' lost cargo in the pots a game asks for (newest first, the game's caps per pot and its preferred players), one porter at a time (409 for the second), gives the owner 10 likes once when another player delivers it (like history, their `getOrderedMissions`, the mod's read `/coop/lost`), lets only the owner delete, shares a player's lost cargo while the rule `cargo` is on, they have not said no and they may build, never hands as lost cargo a crate already shared as cargo set down (same owner, item and place: no crate twice), prunes after 14 days, keeps them in the world file; 28 mutants. The mod's `lost_cargo_notices` tells the owner in the info log ("Sam delivered your lost cargo: 2 cases, 10 likes."), once each, nothing from before the game; three mutants of its own, a mutant build for the fake-world test through `coop-world`, a config mutant. Not in the launcher yet. Run with a game: the seeded smoke `lostcargo` (a seeded lost mission reached the other game, was delivered there, and its owner got one notice). Not run with a game otherwise: whether the game sends `addMissions` for lost cargo (and when: the uploader is reached from the porter's state routine), takes the server's ids, makes another player's lost cargo from `findMissions`, sends `setMissionProgress` when it is taken and delivered, and shows the delivery or the like to the owner.

<a id="wasted-cargo-through-the-server"></a>
### Wasted cargo through the server (the game's `putWastedBaggages`, `getWastedBaggages`, `deleteWastedBaggages`)

Built and tested without a game (2026-11-21; [Wasted cargo](reference/server-api.md#wasted-cargo)). Static research (2026-11-21, `mod/game_offsets.md` "Wasted cargo (static)"): the upload side exists; the three calls' shapes are the game's reflected classes (a put names a place `qid` and its cases: item hash, broken flag, position; a get asks per place with a date `lgd`; the answer carries each case's owner and id; a delete names owner and id). `coop-world` keeps each player's cases per place with an id of its own, hands a game the other players' cases at the places it asks for (never their own, only those put at or after the date it sends, newest first, at most 200), removes a case for everyone when a game deletes it (the owner named must be its owner, and it must be shared with the asker), shares under the rule `cargo` and the owner's standing as lost cargo, caps 50 per player and place, 500 per player, 200 per place, 20000 in all (oldest out), 7 days, kept in the world file, taken back by a withdrawal and remove-player; 12 mutants. Not run with a game: which actions make the game send a put and at which places, whether it makes the others' cases from the answer, the unit of the position, what `lgd` it sends after the first answer, whether it deletes a case when its porter picks one up.

<a id="real-time-layer"></a>
### Real-time layer

Works for exactly two players over one direct link, with one partner body.

<a id="many-players"></a>
### Many players

Live (2026-11-16): two real games with no partner link found each other through the relay (a body and a name label each), and one of them showed 16 others at once: the other game and 15 stand-ins replaying a recorded walk; earlier the same day 30 stand-ins at once (rows "Many Sams in one game", "Other players through the relay" and "A group on one server" below). Not done: more than two real games, two PCs, the launcher's group flow on a screen, uneven ground, the cost of many sessions. Live once (2026-11-16): the relay's broadcast mode (`relay_mode` "broadcast"; mod/README "The broadcast mode"), where a game publishes once a tick and the server copies each update to everybody near, keeping what each player only shows (name, gear, cases), instead of a core session per pair; tested in memory against the server's code ([Broadcast envelope](reference/wire-protocol.md#broadcast-envelope), [Broadcast mode](reference/server-api.md#broadcast-mode)) and in the fake world through the real `coop-world` with `coop-swarm --mode broadcast` stand-ins. With 8 stand-ins near each other on loopback, each received about 25 datagrams (12 kB) a second and sent 22 (2 kB) in broadcast, and 160 (23 kB) each way in pairs (`coop-swarm` prints both). In the live run two real games and 12 stand-ins replaying a recorded walk were all near each other: each game showed the other 13 with names, nothing malformed or refused, no fault, saves unchanged; over the same scenario one game sent 1,092 datagrams and received 3,080 in broadcast against 10,761 sent and 12,416 received in pairs. Players of a linked server arrive as ordinary broadcast players, with their server's name after theirs (built without a game, row "Linked servers"). How many one player sees (built without a game, 2026-11-17, [How many players one player sees](reference/server-api.md#near-cap-selection-and-viewer-choice)): the relay shows each broadcast player at most a cap of the players near them (the policy's `near_cap`, 32 on friends servers and 16 on public ones, or `--broadcast-near`), their friends first, then the nearest, one shown kept until another is 10 m nearer (no flapping), and sends them nothing of the others near; linked servers' players count like any other. Each player chooses whom they see: everyone, their friends or nobody, by the launcher (`/coop/friends`, with their friend list, signed under player keys; a Who I see window, not seen on a screen) or by their game's `show_others` (HELLO byte 65); friends are recognised under player keys only. Measured over loopback with 100 `coop-swarm` stand-ins in one place: 40 datagrams and 25 kB a second to each shown 16, 140 and 157 kB shown all 99. Not run with a game.

<a id="many-players-using-the-group-features-at-once"></a>
### Many players using the group features at once (`make -C world swarm-test`)

Built and tested without a game (2026-11-21, [Many players at once](contributing/testing.md#server-world)): 30 stand-in players on one server in memory (its HTTP front and broadcast relay), three simulated minutes, each cycle racing hand-overs, lost cargo and locker missions between two players, with signs and likes, supply events, pings and likes on the relay, 20 Hz presence and every read the game and mod make. Asserted from the server's state: every handed-over item has one owner, every lost-cargo mission delivered and rewarded once, locker takes first-wins, every per-player cap holds at its edge, the world file round trip equal; CPU per HTTP call (budget 125 us), per relay datagram (19 us), per tick (15 us) and peak memory (186,000 KiB), each three times the worst measured under shared load. A 10-player short run is in `make test`; two mutants (second locker take, second hand-over accept) fail it. Not run live; no sockets, no linked servers.

<a id="several-visitors-and-linked-fight-hand-off"></a>
### Several visitors and linked fight hand-off

Built without game clients (2026-11-21): independent cumulative reports, hits captured before owner updates, cached state for late joins, opt-in `fight_handoff` with a committed damage ledger, nearest eligible successor, retries and old-owner fencing. Direct linked-server fights require `--link-fights yes` on both ends; one coordinating relay persists through remote ownership and a partition revokes proxy ownership. Game-free simulation covers 2..8 visitors; the in-memory fight and linked-relay checks pass with 23 protection mutants killed. The real-server fake-world checks (`mod/test_fights_group.py`: one owner, four visitors and a late join, on one `coop-world` and across two linked ones) pass, and their three mutant builds (double damage, lost hand-off, two owners) fail them. No live validation of these additions; the two-copy smoke and multi-visitor extension are specified in `mod/README.md`.

<a id="fights-with-visitors"></a>
### Fights with visitors

Live once (2026-11-17): two real games in group play over the broadcast relay at a BT area on the Episode 3 save, each with rain of its own; the owner summoned the catcher, the other game was offered it, joined and started a copy to show it, the owner's hit (25 %) and the visitor's (40 %) reached both games (both at 35 %), and the owner's cleared fight ended the visitor's copy the same way; no fault, saves unchanged. Again the same day with rain at the owner's game only: the visitor, with no active area of their own, was offered the fight, joined, started their copy, and hits both ways and the cleared end reached both games the same way (their cleared spheres stayed 0, the owner's went to 1); no fault, saves unchanged. Not run live yet: more than one visitor, story bosses, what a visit leaves in the visitor's save. Built (2026-11-17; [Fights with visitors](reference/features/fights.md#fights-with-visitors), [The fight channel](reference/server-api.md#fight-channel), [Fight channel](reference/wire-protocol.md#fight-channel)). One game owns a fight and others join it as visitors over the relay's broadcast mode, for the catcher fight of a BT area (config `host_fights`, `join_fights`, off by default). The server offers an owner's fight to the players of its build within 300 m, takes joins up to a cap (`--fight-visitors`, 9 by default: ten Sams), sends the owner's state to its joined visitors only and a joined visitor's reports to the owner only, and releases the visitors when the owner closes, leaves, restarts or goes silent and a visitor who goes out of reach. A visitor's game shows the fight with a catcher fight of its own (the game's catcher command), its catchers' life taken down to the owner's; their hits, gazers destroyed in their world and their kill go to the owner, who takes them on its own terms (never below the floor; a kill only when its catcher is at the floor too). A visitor never announces a fight, never destroys a gazer, and when the owner goes nothing more is written in their world. A game with a fight of its own joins none (what a visitor's own story does with the same boss is undecided; both choices stay open). Tested in memory (server, client, `mod/fights_test.cpp` with ten Sams) and in the fake world through the real `coop-world` (`mod/test_fights.py`), 25 mutants. Two-player sharing unchanged. A live run must check: whether the catcher command starts a fight in a visitor's world without their own active BT area (rain, cleared spheres, another episode), which catcher type it brings, whether the tar area stays near the place offered, whether a cleared sphere or a copy left running is saved and matters to their story, a visitor's own fight starting with the copy, story bosses (not recognised), hits on different difficulties, the delay with ten players, being caught during a visit, and the cost of five looks a second ([What a live run must check](reference/features/fights.md#what-a-live-run-must-check)).

> **2026-11-23, live (reported check), two copies.** A convoy boss trap was fought by its owner and joined by the
> other member as a visitor. When the visit ended without a clear, the mod sent the shown fight back and took out
> the new cleared area (this replaces "when the owner goes nothing more is written in their world" above); three runs
> passed after a crash fix. Result: passed. Unknown: more than one visitor, what a visit leaves in a saved game.

<a id="group-play-config-and-launcher-for-many-players"></a>
### Group play: config and launcher for many players on one server

Live on 2026-11-16 (row "A group on one server" below). The launcher's group configuration ran too: two copies started from exactly what the launcher wrote for a group host and a joiner (`--group-host`, `--group-join`) met through the relay, each showed and named the other, and both signed in to the shared world as two players; the server ran with the launcher's command line but bound to loopback. The launcher's window (the Group server setting and its rules for a new world, the invite, Join group, the server's rules shown before joining, My strand on this server) has not been seen on a screen, and no other PC has joined. Since 2026-11-17 the group configs also carry `build_received` (a setting, on by default) and, with the notice token, `offer_strand` (game-free only).

<a id="route-challenges"></a>
### Route challenges (`route`, key K)

Built and tested without a game (2026-11-18, [route-challenges.md](reference/features/route-challenges.md)): K records the porter's path (a `DSR1-` string in the log and `routes\recorded-*.txt`); the launcher's Challenges tab (between Saves and Settings) sets a name, a corridor 2 to 100 m wide, zones, grace, a time limit, no vehicles and at least N cases, copies the string, publishes it on the group server and chooses one for the next game (`route` in the config); the mod checks the run every tick (flat corridor, progress along the route, teleports and speed, vehicles, cases, time) and tells it in the info log and the log, then writes a result with a coarse track; `coop-world` replays each sent track through the same checker before it counts on the challenge's board (policy setting `challenges`). Tests: the core with a fuzzed parser and 29 mutants, the real mod in the fake world (record, finish, leave, teleport; an axes mutant), the server through its Front (6 mutants) and over HTTP with the formats encoded in Python, the launcher's core (3 mutants). Not done: a run in a real game, the tab on a screen, map pins, damage and weight rules, native game orders. The mod config may now be 8192 bytes (the proxy reads up to that). Live once (2026-11-18, one game): recorded with K, a run finished, a run that left the corridor failed with the side right; two bugs found and fixed (docs/ROUTES.md, "Live").

<a id="racing-together-the-games-leaderboards-and"></a>
### Racing together: the game's leaderboards and route challenges started together (2026-11-21)

Built and tested without a game; **not run live**. **Leaderboards:** the Director's Cut ranking calls read statically (`mod/game_offsets.md`, "Rankings": six calls, their shapes, which answer each reads, the second schedule is the current season, `getLatestRank` carries only the rank) and answered by `coop-world` ([Rankings](hosting/administration.md#rankings)): one season always open, each player's best score per order and difficulty, their rank among this server's players as a reward tier (`r`) and a percentage (`dr`), the boards with names at `…/coop/rankings` (names only under `stats=everyone`), saved in the world file, policy `rankings` on/off; 7 mutants and a socket test. Unknown until a live run: what the game shows for `r`/`dr`, the unit of the season dates, a race's category and score form, when `updateRankingRecords`/`deletePlayerRankingRecords` are sent (the README lists the probe for each). **Route challenges started together** (`route_together`, on in the launcher's group play): K at a challenge's start asks the relay (SIGNAL kind 111), its answer (kind 112) reaches the near players at once, each game counts down 5 s in the info log and starts its clock at the moment ([Starting together](reference/features/route-challenges.md#starting-together)); the server's replay accepts the longer time of a run that started at the moment. Tests: the checker (2 mutants), the relay (3 mutants), the config (1 mutant), four fake-world games through the real server with a mutant build.

<a id="linked-servers"></a>
### Linked servers

Built without a game (2026-11-16, [Linked servers](hosting/openstrand-link.md)): `coop-world` exports the built objects of a world file and imports them into another (`export`, `import`, `origins`, `forget`), and two running servers with a shared key hand each other objects continuously, each direction with a filter by kind, builder, area and age; imported objects keep the server and id they were first built with, get an id of their own, and never travel back. Builder names (2026-11-17, [Builder names](hosting/openstrand-link.md#builder-names-across-linked-servers)): a world may have a display name (`--name`, at most 12 characters); the game's `lookup` names this server's players by name only and a builder from a linked server "Name · Home" (that server's own name, else the link's name, else its id's first characters), cut to 24 characters and 32 bytes by cutting the name, never the home; exports carry the name, documents from before still import. No game has been handed an imported object yet, so no game has shown such a name. Presence across linked servers built without a game (2026-11-17, "Presence across linked servers" there): two servers with `--link-presence yes` show each other's broadcast players near their own, over UDP between the relays (every datagram tagged with a key from the link key, a session and a replay window; 8 m cells of where each side's players stand for interest; a byte budget per link, nearest players first; ids of the receiving server, a local player taking their id back; builds kept apart; names shown as `Bea · north`, the suffix added by the receiving server; only a server's own players sent, so no loops; a link silent for 3 s loses its players). Tested in memory with real broadcast clients on two and three servers (13 mutants) and on loopback with two `coop-world` processes, players written byte by byte and `coop-swarm` stand-ins with the same ids on both. Live once (2026-11-17): two real games, each signed on to its own server's relay in broadcast mode, the two servers linked with presence on loopback: each game showed the other with a name label carrying the other's server ("Host Sam · north" in the south's game), the link carried about 1.1 kB a second each way, and stopping one server took its player out of the other game within 9 s; no fault, saves unchanged. No other PC, and no game has been handed an imported object. Co-op across linked servers (2026-11-21; built and tested without a game, not run live): the world events group play shares (MULEs and camps down, gazers, rain, boss replays and life, structure levels, orders taken together and their units) cross a link when the giving side's `--link-events-export` and the taking side's `--link-events-import` name the kind, each side's own rules (`enemies`, `cargo`) apply on both ends, a level only travels with a structure the object filters pass (under the remapped ids), a record said here wins over a linked one and an order's party stays its leader's server's ([World events across a link](hosting/openstrand-link.md#world-events-across-linked-servers)); pings and likes cross a presence link when both sides say `--link-signals yes`, the sender's server checking its player and the receiver checking delivery to its own by its own places, rate and choices ("Pings and likes across a link"). The mod needs no new setting. Tested in memory with forged link datagrams (18 mutants) and with two `coop-world` processes and `coop-swarm --pings` stand-ins of the same id on each. Fights across a direct link are opt-in (row above). Not across a link: bug marks, text chat, the map, crates set down.

<a id="server-policy"></a>
### Server policy

Built without a game (2026-11-16, [Server policy](hosting/server-rules.md)): a world has a policy, a preset (`friends`, `solo`, `public`) and single settings, saved with it: whose uploads are shared, whether a shared upload waits for the owner's review, a limit per player, how many players, and whether a withdrawn object stays as a remnant under its builder's name or goes. An upload the policy does not let be shared is answered as any other and held for its builder (a player's save is their own; live, a real game answered 403 for an upload under `build=nobody` did not ask again and stayed up, but whether it took the structure out of its world is unknown); only the hard cap of 4000 refuses. Each player's choices (share what they build, ask them first, or keep it for themselves; take over their old strand or not) are kept per server. What is kept, held or waits is handed to its builder only and never to a linked server. Commands on the world file: `policy`, `players`, `player-set`, `offer`, `withdraw`, `remove-player`, `review`. The launcher's API on the running server ([The launcher's API](reference/server-api.md#launcher-api); game-free, 2026-11-16): the policy with a line in words per setting, a player's choices, counts and objects with their state and likes, their offer and withdrawal; the launcher shows the rules and asks the player's choices before their game connects, keeps them per server, and has a "My strand on this server" view ([launcher.md](reference/launcher.md); not seen on a screen). The owner's actions on the running server have a launcher window, Server owner (2026-11-17, [launcher.md](reference/launcher.md); game-free, not seen on a screen): the players with key short, counts and likes, members, accepting or rejecting all of a player, removing all of a player's objects after a question that says what withdrawal does here and that removal is no ban, the review queue, and the rules against the preset, changed live; the same calls headless (`--dev-direct --owner-...`, a JSON report). Not built: `join` does nothing yet (`offer_old` is acted on by the player's mod with `offer_strand`, row above); a kick and ban exist as owner calls (row "A server for outside testers"), not in the launcher's window. Under `identity none` (friends, solo) anyone with the prefix can sign in as any player and act for them through the API; `identity keys` (public) is the next row. No game has played under a policy other than friends. Which objects a game is handed (built without a game, 2026-11-16, [Which objects a game is handed](hosting/server-rules.md#which-objects-a-game-receives)): a game asks a number per kind for an area (live: area 226 asked for seven kinds and no ladders; of 40 cairns on a 4 m grid the server handed 5 and the game placed 1), so the server chooses: newest first (`order=liked` on public servers: a friend's first, from the player's friend list on the server, then likes, then newest), at most `per_builder` of one builder per kind, nothing closer than `spread` metres to one already chosen of its kind (20 m in every preset: measured live on 2026-11-17, the game placed 1 of 5 cairns 4 m apart and 4 of 5 at 20 m and at 40 m, so it fails cairns closer than somewhere between 8 and 20 m), and what a player's game was handed in an area comes back first while it is there, remembered per player and area and saved with the world. Not run with a game yet.

<a id="player-identity"></a>
### Player identity (keys)

Built without a game (2026-11-17, [Identity](reference/server-api.md#identity-keys-and-request-signing); [Player keys](reference/launcher.md#group-invite-dsg--player-id-and-player-keys)): a policy setting `identity`, `none` (friends, solo: as before) or `keys` (public). Every launcher makes an Ed25519 key pair once (vendored Monocypher, RFC 8032 vectors in the tests); its public key is the player there, its secret half never leaves the PC, and the Steam id is not used. Under keys the launcher's API calls are signed (method, address, server id, time, nonce, body hash; 300 s window, each nonce once, bounded) and act for the signer only; the game signs in only with a short-lived ticket the launcher took for it (`online_server` `.../t/TICKET/auth/ds`), never by `/k/NAME` or a Steam ticket; the relay takes a HELLO only with the player's relay token (in the old key field, the envelope unchanged) for the relay id made from their key. The host's key is the owner's (`--owner`): review, members, removing a player and the rules work on the running server through their signed calls. Not protected: plain HTTP and UDP, so a ticket, session or relay token seen on the path can be used within its lifetime (use a LAN or VPN; encryption is a later step). Not done: no game has signed in with a ticket (whether the game signs in again later in a session is unknown; after the ticket's two minutes it would be refused). The owner's calls have a window (Server owner, row above), not seen on a screen.

<a id="steam-account"></a>
### What a server gets of a player's Steam account

**2026-12-25, game-free, Windows.** The real proxy and Windows' own HTTP client against a stand-in that read the bytes from the wire ([proxy](reference/proxy.md#build-and-game-free-tests), `steam-proxy-test`): no Steam ticket by
either kind of address, the friends' ids blanked where the address names the player, every other request as it was written, and the whole ticket left alone on a request to the game's own service (a handle only, nothing sent). Two proxies
without the protection failed it. The server read the same player from what is left on a server without player keys (`world`: `front-test`).

**2026-12-25, live, one copy on one PC, Episode 3 save.** The game as the launcher starts it for **Play online**, on a main server of the lab that wrote down the lengths of what came in: the sign-in's `code` was `00` and was accepted, the
friends' list held 91 ids and none of them was a real one, and building, publishing and finding a job went on as before (`dskit smoke mainserver`). Passed.

**2026-12-25, live, the installed release, a real Steam copy, one player.** Started with the launcher's own buttons. **Host a game**: the proxy wrote that the Steam id alone is sent, the game signed in, the server knew the player by the same Steam account as before, and the save loaded into the world. **Play online**, on the public main server: the proxy wrote that the server knows the player by name, the game signed in and the save loaded. Passed. Not seen live: two players on a friend's server that knows them by Steam id.

<a id="a-server-for-outside-testers"></a>
### A server for outside testers (rented Linux machine)

Built and checked without a server or a game (2026-11-17, [rented-server.md](hosting/rented-server.md)): `make -C world linux` builds a static x86_64 `coop-world`; `deploy/vps/deploy.sh HOST` copies it with `install.sh` (a system user, a hardened systemd unit, ufw with SSH and the server's port only, unattended upgrades, journald limits, optional fail2ban) and prints a `DSG-` group invite with the server's address (an internet route of the launcher's invite code); Public rules with identity keys enforced at every start; `admin.sh` (status, logs, players, kick, ban, review, rules, key rotation, address blocks, backup) through signed owner calls on the server's loopback (`coop-world keygen`, `call`). New in the server: limits per address (connections, request rate with 429, a block after unknown paths, a request deadline; [Limits per address](hosting/rented-server.md#limits-per-address)) and the owner's kick and ban (sessions, tickets and tokens end at once, the relay takes the player off at its next tick; "Kick and ban"), with tests and 14 mutants. `make -C deploy/vps check` runs the Linux binary on loopback with the unit's exact command line: two stand-ins with their own keys see each other through the relay, the group key alone is refused, a ban takes a player off the relay and refuses their launcher. Safety review and the gaps (no TLS: the game's Steam session ticket travels in the clear; accounts can fill the world's 16 places) in the README; tester text `docs/players/testers.md`. Not run on a rented server, not joined by a launcher on Windows. Built and tested without a game (2026-12-07): when every `--max-connections` place is taken, the connection idle longest gives its place, and `--idle-seconds` (60 by default) sets how long a kept-alive connection waits; both servers share one strict request parser (a second `Content-Length`, a length not in digits or a header line without a colon end the connection); HELLOs from addresses that are not players are bounded before their token is checked; signature nonces of keys the server does not know are kept apart with a share per address (`world/test_limits.py` with 3 server mutant builds, `relay_test.cpp`, `identity_test.cpp`, `limits_test.cpp`). Built and tested without a game (2026-12-08): the per-address gate is checked before the cap in all (six places held idle by three addresses: a third connection of one is refused and sends no other address's connection away, a new address is served; `MUTANT_GATE_ORDER`), `--idle-seconds` ends a silent connection, and the rented-server unit passes `--idle-seconds 10`. Not run live: how many connections a player's game and launcher hold at once, whether 64 places are enough for a full group, and whether `--idle-seconds 10` shows errors in the game.

<a id="what-the-game-is-told-about-a-players-builds"></a>
### What the game is told about a player's builds (strand notices)

Live once (2026-11-17): one real game signed in to a server named "North" whose rules share nobody's builds built a ladder; the server held it, the mod read that within its 5 s poll and the game's info log showed "Your ladder is not shared on North: no builds are shared here." once; no fault, saves unchanged. The game's own hologram over the ladder showed the builder's name from the server's `lookup` and its likes. Built (2026-11-17; [Strand notices](reference/features/strand-notices.md), [What the game is told](reference/server-api.md#notice-token-and-mod-endpoints), [launcher.md](reference/launcher.md)): the game is answered as always whatever the server does with an upload, so with `strand_notices` the mod reads its player's own objects' states from the server every 5 s (`GET …/coop/notices?since=VERSION`, a notice token in a header: the launcher takes one for the game at every join, under every identity, and writes it into the group config; it reads that player's objects built there and nothing else) and the game's info log says once per object, naming the server, when something they built is held, kept or waits, and why ("Your ladder is not shared on North: only members' builds are shared here."), and later "Your ladder is now shared on North."; nothing for what was there before the game started, for what is shared at once or for their own no. Group play no longer says "No partner yet". Tested with unit tests and mutants on each side, the server on loopback, and the real mod in the fake world against the built `coop-world` (a held ladder and cairn told once each in those words, "now shared" after the owner accepted the ladder and the server started again, nothing for another player or a shared upload, nothing and no read without the setting; three mutant builds fail it). Not run with a game: the lines use the info log the partner notices use live.

<a id="story-order-and-reward-sharing"></a>
### Story, order and reward sharing

Built as opt-in settings (rows below); no longer developed.

<a id="test-mode-for-alpha-testers"></a>
### Test mode for alpha testers (`test_mode`; server policy `test_mode`; launcher "Test mode (alpha)")

Built and tested without a game (2026-11-18, [Test mode](reference/features/test-mode.md)): U drops a set of material crates behind the porter with the game's `CreateBaggage` (one set every 5 s, at most 20 of their on the ground, nothing removed), blood and stamina kept at their maximum on the game thread (not in a game event, not while down or caught); a server whose rules say `test_mode` on puts every game there in test mode, shown in the rules before joining. The six material crates' hashes come from a live item list (`testmode.cpp`); the vehicle battery is not kept full (its charge field is not known); cargo damage, equipment wear and timefall are not touched. Live once (2026-11-18, one game, Episode 1 save): U dropped all six crates, read back from the game's cargo records, and stamina and blood read full during a 25 s sprint ([Test mode](reference/features/test-mode.md)).

<a id="free-build"></a>
### Free build (`free_build`, policy `free_build`, 2026-11-19)

Built and tested without a game: the rule reaches the launcher's config, and thirteen one-byte changes are all-or-none. **Live once (2026-11-20, one game in group play, rule on):** `FREEBUILD on` before the save loaded, a generator built there stood a minute later, the game stayed up. Not run: building where the game's rules would refuse it (that needs the game's build menu)

<a id="graphics-settings-kept"></a>
### Graphics settings kept (2026-11-19)

The game writes them to `settings.cfg` beside `ds.exe`; the proxy refused that write, so every launch began at the defaults (the refusal is in a tester's logs of each session). The file now lives in the copy's `redirect-data`. A second cause: the game writes `"nvidia_dlss_quality" "-1"` on a PC that never set DLSS, then refuses that whole file at the next start and goes back to its defaults; the proxy turns such an upscaler value into `0` before the game reads it. Live once: the game's own save landed in `redirect-data`, and settings changed in that file were still in force after a restart. Anti-aliasing read back as off after that save once; not explained yet

<a id="discords-overlay-and-clips"></a>
### Discord's overlay and clips (2026-11-19)

A tester's game closed at start with them on: the proxy ended it for a module injected from outside. Live: `DiscordHook64.dll` loaded into a starting copy the way an injector does ended the old build before the world and not the new one, which admits only Discord's own 64-bit hook files in its own folders. Discord's real overlay drawing in the game has not been seen. Since then any module injected from outside is recorded (`MODULE_FOREIGN`), held to the proxy's rules and tolerated; test copies can use `allowlist-closed` to stop on one. Live once: Discord's `ffmpeg.dll` (not a hook file) loaded into a starting copy from outside was recorded as `MODULE_FOREIGN`, and the game reached the world and stayed up

<a id="text-chat"></a>
### Text chat (`chat`; policy `chat`; `…/coop/chat`)

Live, two games on the real server (2026-11-19): the line typed stays on the game's caption as it changes, real keys go into it and do not move the porter (W walks again after), Enter reaches the server and both info logs, Esc sends nothing. Limits and chat off are tested without a game. Off under the public preset, so on the VPS until its owner turns it on

<a id="quick-chat-in-group-play"></a>
### Quick chat in group play (`quick_chat`, needs `chat`; hold X)

Built and tested without a game (2026-11-21, `mod/quickchat.h`, [Quick chat in group play](reference/features/chat.md#quick-chat-in-group-play)); not run live. Holding X (Y is taken by text chat; X is free in the game's default bindings and in the mod) opens an 8-line wheel/list on the game's common telop; mouse motion, right stick or 1–8 picks a line; release sends it through the existing chat path and as a broadcast relay signal (`SignalKind::QuickChat`) so nearby players also see it over the sender's head on their name tag for 5 s. Unit tests with 12 mutants, config mutant, wire/relay tests, and fake-world test (`mod/test_quickchat.py`) with mutant `fake-quickchat.so`. The launcher writes it beside `chat` only when the player sets `quick_chat=1` in `launcher.ini` (no Settings box yet); not run in a game

<a id="a-world-that-is-the-servers"></a>
### A world that is the server's (`server_world`; policy `world`; `…/coop/world-ids`)

Built and tested without a game (2026-11-19): only this server's structures stand, a player's own builds come back from the server, the save keeps the rest, and what the server handed is left out of the save. Live once (2026-11-19, two real games, Episode 3 save, public rules): none of the save's 76 structures stood and all 144 of the game's own places did; a bridge and a rain shelter on the server stood in both games, the shelter (the host's own, not in their save) handed back to them; each game's save left exactly those two out, and the visitor's game opened later with the server out of reach held no copy; a generator built there got this server's id, went into the builder's save and stood once after a restart; the save played without the setting had everything. Limit: a game asks the server for other players' structures only when an area loads, and only for some kinds (not generators), so what another player builds appears at your next load of that area or not at all. Roads, signs, cairns, shared vehicles and cargo are not covered. On by default under the public preset

<a id="what-others-build-at-once"></a>
### What others build, at once (`build_received`; `…/coop/built`)

**Live once (2026-11-19, two games on one server, public rules):** a rain shelter a stand-in built on the server while both played stood in both games 5 s later (no area load); a generator the host built (a kind the game never asks the server for) stood in the visitor's game; the shelter taken down on the server was gone from both; the visitor's save left the server's copy out. The reads need only the notice token, so they go on when the game's own sign-in drops. Not covered: upgrades and materials put into another player's structure (the builder's name and likes: next row)

<a id="builder-names-and-likes-on-what-others-build-at"></a>
### Builder names and likes on what others build, at once (`build_social`, with `build_received`; the launcher writes both)

Built and tested without a game (2026-11-21). The copies the mod builds at once get the server's builder (`c`, through the game's own user lookup), the name the server's `lookup` gives (`builder_name` in `…/coop/built`: the player's name, "Name · Home", "Name · collection") and the game's like record with the server's like count, on the game thread, only for a Net copy whose record id and online id are read again first, and again only when the name or count changes or the game rebuilt the record. A like now changes the object's version, so every game's next read (3 s) brings the new count. Likes given to a player's structures reach them through the game's own like history (award with the counter popup and the named info-log line, statically `mod/game_offsets.md`, "Builder names and likes on live-built copies"); the mod changes the one instruction that sets its pace to every 3 s. The server now keeps a builder's history times strictly increasing, so a second like in the same second is not lost behind the game's cursor (also after a restart), and refuses a negative part of a like. Tests: `mod/structure_social_test.cpp` (fake memory: identity checks, the memo, the changed instruction interpreted), `mod/livebuild_test.cpp`, `world/structure_social_test.cpp` (server on its API), launcher config test; mutants `SOCIAL_CODE`, `PACE`, `HALF`, `OWN`, `ID`, `BIND`, `LIKES`, `STALE`, `REPEAT`, `PARSE`, `NAME`, `STAMP`, `CURSOR`, `CONFIG_BUILD_SOCIAL`, `GROUP_NO_BUILD_SOCIAL`. Unknown until a live run: that the hologram shows the name and count (medium: that the label reads the creator at `+0xb4`), that a like given to a copy is sent with its online id, and that likes arrive while the builder's own sign-in is down (the history is the game's online code; probably not).

<a id="signs-at-once"></a>
### Signs at once (`group_signs`; `…/coop/signs`)

Built and tested without a game; not run live (2026-11-20). Static (`mod/game_offsets.md`, "Signs at once"): a served sign is made by the game's own consumer (`0x3468f00`) through the sign manager (`[0x7c12f10]`, create `0x34651e0`, comments `0x3468c50`, removal `0x34675b0`); signs did not come through "What others build, at once" (`/coop/built` and its plan leave kind `t` out). Server: `GET …/coop/signs` with the notice token lists other players' signs that the rules share, with kind and comment, removals by id, a sign's likes on its comment's `lp`, and a like lists the sign again; likes reach the builder's like history as before (seven mutants). Mod: reads it every 3 s and puts each sign up near the porter through those routines (each checked by its bytes), takes removed ones down (Net only), shows new likes (game-free plan, reader of the game's sign list, nine mutants; fake-world test through the real server with a token mutant; config mutant). Unknown: whether such a sign is drawn with its comment and likes, saved, likeable in the game; whether the player's own signs from the menu are uploaded. Not in the launcher's group config.

<a id="cargo-set-down-for-the-others"></a>
### Cargo set down for the others (`case_ledger`, earlier `group_cargo`; policy `cargo`; `…/coop/cases`, earlier `…/coop/cargo`)

**2026-12-05, game-free, map-placed world cargo.** The mod core and server ledger store passed the two-fake-game
flow: untouched items stay local, the first take removes the other copy, a creation veto and restored cache suppress
stream-in, a put-down copy receives its GUID, another porter takes it, and delivery remains retired after a server
save and load. Unit checks cover GUID parsing, generator-job identity, claims, reconciliation, retirement, bounded
world-set pages, cache scope and server rules. The DLL/HTTP fake-world test could not start because the environment
denied socket creation; its result is unknown. No game was launched. Map GUID equality across copies, native tag
suppression, native hook behavior and shutdown, and generator bookkeeping after a veto remain live checks.

The case ledger replaced the `group_cargo` crate sharing in v0.3.5 (2026-12-04). The live run below used the earlier `…/coop/cargo` path; the ledger's own live run (shared cases and story units across two games, 2026-12-02) is in [the case ledger design](design/case-ledger.md). The ledger is on by default in group play from v0.3.5.

**2026-12-03, live, two PCs over Tailscale, one server, the default ledger.** Two porters went for the same crate: one
got it, the other's copy was removed with a notice. A porter standing beside a crate reserved nothing. The take is the
claim, and the relay's poke (signal kind 80) made the other game read the feed at once. Result: passed. Not run live:
story cargo and the early finish through the ledger, three or more players, a porter who leaves with cases in their hands
(`case_absent_seconds`).

**Live once (2026-11-20, two games on one server, friends rules):** resins the host set down reached the server and stood in the visitor's game 4 s later; a stand-in player took the crate through the server and both games removed theirs. Not covered: two players taking one crate within the same 3 s (each keeps one), a crate's heading, and on a world that is the server's the cargo goes into the save

### Cargo menu private-locker veto

**2026-12-11, live, two copies on one PC, Episode 3 save.** Both porters saw the new cargo case
converge to one server ledger entry held by the sender. The native shelf hook matched all three
binary pins. With the private-locker veto enabled, the game's menu called the hook and recorded
373 vetoes. The tracked crate remained on the porter, the ledger still named the same holder,
and the sender returned to gameplay. The follow-up run with the hook off left the crate on the
porter after the scripted menu selected a different action. Both copies passed fault and
isolation checks and the original saves matched. The allowed store and MULE-post move remain open.

**2026-12-20, live, cargo set down in the cargo menu, two copies on one PC, Episode 3 save.** The visitor chose Offload for a
ledger crate in Manage Cargo and left the menu open: their log said `CASES put c1 said from the open cargo menu`, and the host's
game made its copy while the visitor's UI still read `menu=Baggage`. Undone (ESC, OK), the case was the visitor's again and the host's
copy was deleted. Confirmed, the server held one ground case and each game one record, the two 0.79 m apart (a copy follows the
server's place beyond 1 m). The menu opened beside that crate and closed again sent nothing. Result: passed. Unknown: a vehicle's or a
terminal's cargo menu, an item that is not a case yet, two PCs, the Xbox app's copy.

### MULE cargo (`share_world_cargo`, `case_ledger`)

**2026-12-22, live, two copies on one PC (`dskit smoke mulesteal`, fast timers).** With a lost-cargo case as bait
(`MULESTEAL_ITEM=0x3d58915b`, `MULESTEAL_RECIPES=natural`) a camp MULE took it by its own AI in 3 of 3 runs: after 33 s and 161 s
with no porter near, and after 442 s with one near. Each run then passed every stage: the server's `mule`, the post in both games, the
other player's take from the post, one record at the end. The mod took the case home in these three (`delivered_by` `home`). In two runs
with the theft forced by the game's take call the MULE put the case in the post itself, 21 s and 35 s after the start.
The camp's baggage radar (`0x2ca8850`) counts Locked items (order and lost cargo) and decoy cargo only. The smoke's
default case, Resins, is neither, so earlier runs in which no MULE took it do not show a fault in the mod.

**2026-12-17, game-free: stolen cases home to the MULE post.** Before this change, live runs of `dskit smoke mulesteal`
saw the thief's own delivery to its post once in three thefts: one thief kept fighting a porter in sight for 13 minutes,
one loaded the case onto the camp's truck (the ledger then said `vehicle`), and by the code a camp hand-over left the case
`mule` for good. The server's new `post` place passed `cases-test` (bad carriers, the home rule from around the camp, a
take by anyone within 30 m that clears the custodian, save and load) and killed 60 mutants, 4 of them new. The ledger
passed `caseledger-test` with 72 mutants killed, 13 of them new: the post copy shown and put in the post in each game,
the take, the hello, the home after 4 minutes with no porter near, the truck and the take-back off the MULE.
`worldpost-test` killed 8 mutants (the post list and the remove-and-add into a post, restored on failure), `worldlab-test`
13 and `casecourier-test` 4. The Windows build passed.

**2026-12-17, live once, two copies on one PC (`dskit smoke mulesteal`, Lake Knot camp, porter withdrawn 250 m).** A MULE
stole the crate in 50 s and loaded it onto the camp's truck. The MULE ran in both games (nobody had claimed it). After
240 s both games tried to take it home: the server refused the farther game (`403 far`) and took the other's
(`post-562-19`, 116 m from the MULE, no holder). That game made its copy at the post and put it in the post's private
slot with the game's own calls (`CASES into post …: in the post`; the census read it on carrier 9, slot 19). The other
player then took it from the post (`wcargo take`): the server said `porter` held by that player, the first game's record
went, and one record remained across both games. Two faults were found and fixed: the first game kept its record on the
truck after the case reached the post, so it showed nothing there (a record on a MULE or its truck that was never in the
post now goes), and both runners of an unclaimed MULE took it home (now only the game whose porter is nearest, and a
refused home waits a minute). The fixes passed their targeted tests and mutants; they have not been run live. The MULE's
own delivery and the hand-over case were not seen in this run.

**2026-12-05, game-free.** The MULE census, identity reader and ledger core passed. The two-game fake-world scenario
uses the real server store: A takes a MULE's loot, B deletes its different local roll, re-init before restock stays
empty, and a fresh roll after restock claims the next id. A stolen case moves to `mule`, stays hidden in B, and lands
as one ground case in each game; a carrier 9 landing reports `shelf`. A late game with only round metadata keeps the
MULE empty. The mod checks killed 33 ledger mutants, 7 census mutants, 4 MULE identity mutants and 20 cargo-reader
mutants. Server case tests passed and killed 24 mutants, including round advancement, restock validation and
distant shelf delivery. The Windows mod DLL and Windows and native Linux server builds passed. No game clients ran. Live MULE
identity, category 16 association, streaming, native theft and authority handoff remain unverified. The exact
[procedure](design/world-cargo.md#mule-round-live-procedure) uses two copies at an Episode 3 camp.

<a id="cargo-handed-to-another-player"></a>
### Cargo handed to another player (`group_handover`; policy `cargo`; `…/coop/handover`)

**Live once (2026-11-21, two games on one server):** offered, shown, accepted, out of the host's load, handed, received, server done; the receiver's case is now set down at their feet (the game's give had made it off their porter). Built and tested without a game (2026-11-20; [Handing cargo over in group play](reference/features/cargo-handover.md#handing-cargo-over-in-group-play), [Cargo handed over](reference/server-api.md#cargo-vehicles-hand-overs-and-deliveries)): H offers the case a porter holds to the nearest other player within 4 m, their H takes it; the server decides each step (first accept wins, timeouts, every step idempotent, kept in the world file), the item leaves the giver's load (DeleteBaggage) before it is made in the taker's (CreateAndAddBaggageToPlayer, else CreateBaggage at their feet), so a drop-out never leaves two. An order's case stays with its porter. Tested: two-to-three stand-in games against the server's own decisions (both keys at once, either game gone, a late release, a restart), four fake-world games through the real `coop-world`, 18 mutants. Unknown until a live run: where CreateAndAddBaggageToPlayer puts the case and what it does with a full load, DeleteBaggage on a carried record. **Gear** (2026-11-21, built and tested without a game, not run live): a weapon, a PCC, a ladder or a climbing anchor of the porter's own (record category Private, the item's case type; `mod/game_offsets.md`, "Handing equipment over") goes the same way from the back, an arm, the waist or a carrier, only the record offered; other gear, gear in a hand and gear after a giver's restart are refused or kept; the taker gets a new one with the game's initial wear and ammunition (fake world through `coop-world`, 4 mutants). Not in the launcher yet

### Hand-over action HUD

**2026-12-03, game-free.** The production decision and native-row lifecycle pass `make -C mod handprompt-test`
with 16 mutants; the shared row implementation passes `promptlab-test` with 71 mutants. `handover-test` passes
with its 10 mutants after factoring `Desk::selection` out of `press`. Selection covers eligible cargo, reach,
directed/newest offer priority, withdrawal, an offer still being sent, keyboard/controller input and another owner
of H. Fake memory checks the H/two-row request, glyph mask, complete-pair refusal and token-preserving cleanup;
injected hooks check off, world change, shutdown and a cleanup refusal; failed patch writes restore both hook sites
and the stub. No game clients ran. Integrated screenshots, live timing and
cargo movement remain unknown; [two-copy plan](../research/interaction-prompt-re.md#product-hand-over-prompt-live-plan).

<a id="cargo-loaded-onto-another-players-vehicle"></a>
### Cargo loaded onto another player's vehicle (`group_load`; with `group_handover`; `…/coop/handover` with `dest`)

Built and tested without a game; not run live (2026-11-21; [Loading cargo onto another player's vehicle](reference/features/cargo-handover.md#loading-cargo-onto-another-players-vehicle), [Cargo handed over](reference/server-api.md#cargo-vehicles-hand-overs-and-deliveries), `game_offsets.md` "Loading another player's vehicle"): H within 1.5 m of another player's truck, bike or floating carrier as shown here offers a case to be loaded onto it; their game takes it without a key, the case leaves the giver's load (DeleteBaggage) and is made beside the vehicle in the owner's game (CreateBaggage), then loaded with the game's own fit test and a kind-1 request on the cargo queue (record index, carrier id, slot type), counted loaded only when the record reads back on that carrier, else left beside it. The server's hand-over decides each step (owner named, their vehicle within 15 m, one carrier). Tested: stand-in games against the server's own decisions, four fake-world games through the real `coop-world` (a truck; the cart only without a game), 5 mod and 4 server mutants, the config mutant, the fake-world mutant. Live 2026-11-22: offered, removed, released and made beside the truck once, but the owner's game found no carrier of their for the truck they sat in (left beside it); the owner's game now reads the carrier of the vehicle they ride (or last rode, near the offer) from its own carrier component first; live that found the truck's listed carrier with slots 0 (the bed, `Default`) and 69 (passenger seat), and slot type 0 had been taken for none: now used. The load onto the bed not yet run live. Unknown until a live run: the kind-1 request in the game (never called), a truck's and bike's slot types, whether the case's entity follows the vehicle once its record is held. Not in the launcher

<a id="vehicles-in-group-play"></a>
### Vehicles in group play (`others_vehicles`)

Built and tested without a game (2026-11-20). **Live once:** the host's truck shown in the visitor's game, following the real one within 0.1 m while they drove. **Riding along live (2026-11-20):** the visitor pressed J next to the host's truck, was held on it and carried 24 m while the host drove, and let go when the truck went. Open: a rider held from above (set there by a lab teleport) keeps that height, so when let go they can fall (built 2026-11-21, not run live: kept at the seat's height and set down with a ground check, the next row)

**2026-12-11, live, two copies on one PC, native truck boarding.** The passenger camera used truck
parameter 43 on the exact boarded actor, with 460 feeds and zero write failures at the seated readback.
Its binding cleared after release. When the disposable passenger's game received a native checkpoint
request, the mod recorded `PASSENGER off: the game is saving` before the save watcher recorded the new
autosave with the request and pending type clear. Both copies passed isolation and fault checks, and the
original saves matched.

**2026-12-12, live, two copies on one PC.** With native truck boarding, the camera used parameter 43
on the exact boarded actor and recorded 474 seated feeds with zero write failures. A lab-requested
native checkpoint reached pending type 4. The save guard released the rider once before the new
autosave appeared. After release, the feed count held at 530 and the camera binding cleared. Both
copies passed isolation and fault checks, and the original saves matched. Pause-menu saves,
unprompted autosaves and the rider's position after reloading remain open.

**2026-12-13, live, two copies on one PC, bike.** The guest boarded the host's bike through the game's own Use Vehicle
prompt, sat on the bike's seat while it moved, and got off onto the ground with their capsule and mover back.

**2026-12-13, live, two copies on one PC, saves.** After a ride the guest saved from the map menu on foot and loaded that
save: they stood 0.5 m from the saved place, not in a vehicle. Opening the pause menu kept them seated. The game did not
open the map while they were seated. An unprompted autosave during a ride stays unverified.

### Other players' sound and voice

**2026-12-11, live, two copies on one PC.** The stationary listener positioned and played 160 events
that matched the walking porter's sent events. The corrected decoder reported zero malformed payloads.
The listener played nothing during the out-of-range walk at 149.63 m. The voice census was read-only.
The footstep echo check passed. Matching foley event IDs from both porters left the general echo check
inconclusive. Windows returned an allocation error during cleanup verification. A separate comparison
found zero changes to the original saves.

**2026-12-11, live, two copies on one PC, Episode 3 save.** The stationary listener played 160 events
from the walking porter, and the walker played two foley events from the listener. The per-source event
counts accounted for every play. Both copies recorded zero self receives, zero replay calls at the capture
detour and zero malformed sound payloads. The far listener stopped its earlier events and played zero
from a new walk at 148.98 m. Voice playback was off and both sentence censuses were readable.
Both copies passed isolation and fault checks, and the original saves matched.

**2026-12-13, live, two copies on one PC, voice on.** The walking porter's shout was captured once, sent, and played from
their body in the other game, with no echo back and no refusal. Steps and foley passed again, and the far listener played
nothing. Both copies passed isolation and fault checks, and the original saves matched.

### Collision with other players

**2026-12-11, live, two copies on one PC.** Both shown bodies had active physics capsules. The keeper
read 4 m high with a 0.4 m radius. The guest aimed toward the host within 2.9 degrees, reached within
0.84 m of the capsule during a walk-and-climb attempt, and rose less than 0.05 m. After the host moved
out of range, the guest's copy logged the capsule leaving the physics world. The guest then passed
within 0.51 m of the former capsule position. Both isolation checks passed, no fault records appeared,
and the original save hashes matched.

**2026-12-11, live, two copies on one PC, guest disconnect.** The host's native capsule disable counter
rose while the guest's body became hidden. The collision readback showed zero capsules in the world,
then the body count reached zero. The host walked within 0.34 m of the old body position. Both copies
passed isolation checks and the original save hashes matched. Vehicle entry and ladder use remain
unverified.

**2026-12-13, live, two copies on one PC, vehicle entry.** With a shown body and its capsule beside a vehicle, the porter
got in and the vehicle was driven and returned. The later walk past the body's old place did not cross it in that run, so the run as
a whole is not a pass. Ladder use stays unverified.

### Driven vehicles of other players

**2026-12-22, live, truck, two copies on one PC (`dskit smoke vehicles2`, `VEHICLES2_NATIVE_PROMPT=1`), two runs.** The visitor boarded the
host's driven truck with Use Vehicle and rode about 30 m, then about 55 s of driving. No teleport while riding. Before boarding the follower
teleported 7 and 6 times (0.5 to 7.6 m, rules `stopped`, `stuck`, `angle` and `far`) as the driver set off. The teleports of 8 to 14 m seen on
2026-12-21 did not come back and were not reproduced without a game, so their cause is not established. Both runs failed later stages of
the smoke: a script error, and terrain that stopped the truck before 150 m.

**2026-12-10, live, truck.** Two copies on one PC with `vehicle_drive_apply`, `others_vehicles` and `parked_vehicles`
enabled. The host drove the garage truck. The guest received 321 drive frames, attached one controller to a native
copy, and reported 273 successful velocity writes and five teleport requests. Both copies passed the isolation checks
and stopped without fault records. Position error, steering and yaw-rate signs, the bike and parked handover remain
unverified.

**2026-12-10, live, debug-menu truck, two copies on one PC.** The host mounted the spawned truck. The visitor's mod log
showed incoming drive frames and one selected follower, with zero controller attaches and velocity writes. Both copies
passed isolation checks, stopped without fault records, and the original saves matched.

**2026-12-11, live, debug-menu truck, two copies on one PC.** The guest attached one native
follower using a valid local GameActor ID and applied 267 velocity writes. The host truck moved
132.06 m and the follower moved 127.53 m. Mean error was 5.02 m, with a maximum of 17.73 m and
an end error of 0.10 m. Neither truck moved during the measured three-second window after braking.
Both copies passed isolation checks and left the original saves unchanged. Steering over turns and
parked handover remain unverified.

**2026-12-11, live, debug-menu bike, two copies on one PC.** The guest attached one native
follower and applied 365 velocity writes. The host bike moved 44.44 m and the follower moved
46.75 m. Mean error was 0.84 m, with a maximum of 4.14 m and an end error of 0.02 m. The follower
moved 0.01 m during the measured three-second stop. The actor and vehicle class read back as
a bike. Both copies passed isolation checks and left the original saves unchanged.

**2026-12-11, built without a game.** The Use Vehicle prompt target may be the promoted local follower
(`ydrive-<player>`) when `vehicle_drive_apply` is on and the exact current DriveSlot belongs to the same player and is
attaching/following: the follower's kind, the porter's reach and height, the entity's actor backreference and local
21-bit id, the prompt's eligibility, the save state and the copy's used/ownership bit are all checked before anything
is published, and the first failure is named in the bounded `RIDEPROMPT` line. The display's own actor path and the
passenger key are unchanged; a published id only lets the already-intercepted native start match, so no driver is
registered and no remote or synthetic id can be a target. Tests: `rideprompt_test.cpp` (mixed owner, idle slot, stale
entity/class, actor weak-pointer, sentinel and above-21-bit ids, actor/entity mismatch, missing backreference, used
copy, save busy, reach and height; mutants `RIDEPROMPT_FOLLOWER`, `RIDEPROMPT_FOLLOWER_KIND`,
`RIDEPROMPT_FOLLOWER_ACTOR`, `RIDEPROMPT_FOLLOWER_REACH`).

**2026-12-13, live, two copies on one PC, every new co-op feature on.** The host drove a truck 98 m through a left turn of 150
degrees and got out. The guest's copy of the truck drove 97 m on its own physics and turned the same way. It was 4.6 m behind on
average while the truck moved at 6 m/s, 11.6 m at most, and 0.25 m off once both stood. When the host got out, one parked vehicle stood at the same place in the guest's game, with no second copy in either. A build before this failed
the hand-over: a driver whose state was late for a moment was taken for one who had got out.

<a id="vehicles-left-for-the-others"></a>
### Vehicles left for the others (`parked_vehicles`; the server's rule `cargo`; `…/coop/vehicles`)

Built and tested without a game (2026-11-20); not run live. A truck or bike a player gets out of and leaves for 3 s is told to the server; the others' games make it near their porters with the game's own request for an online vehicle (static research, `game_offsets.md` "Vehicles left by other players": a whole vehicle of the game, empty, marked as online so the game keeps it out of the save unless the player drives it or stands near it at a save, as for its own online vehicles); whoever gets in first takes it (the server keeps who, the others' copies go); the owner getting in again takes it back from the others' worlds; the owner's display vehicle is hidden while the copy stands. Tests: server `vehicles_test.cpp` (8 mutants), mod `parked_test.cpp` (11 mutants), config mutant, fake world `test_parked_group.py` with the real server. The launcher does not turn it on yet. Unknown until live: that the request makes a drivable vehicle at the place asked, the "Use" prompt, its battery, whether a load keeps the copy's id

<a id="a-seated-rider-safe-set-down-and-solid-vehicles"></a>
### A seated rider, safe set-down and solid vehicles in group play (`rider_pose`, `vehicle_push`, both off by default; with `others_vehicles`)

Built and tested without a game (2026-11-21); not run live, not in the launcher. **Seated:** a rider (J) gets the game's own riding pose, the mount's own setter calls on their animation records (`Is_Vehicle`, `Vehicle_Type` 1 truck, 0 bike, 10 floating carrier, the entry pulses; cleared when they get off), and a truck's rider sits in the cab's other seat where the driver's game shows them. **Seat height:** a rider held off their seat's height (live: 9.5 m above it under a roof) is moved onto it and held again. **Set down:** beside the vehicle with a ground check (the game's placement read back; the other side, behind, in front; else at the vehicle's own height), in two-player play too. **Solid:** a porter on foot is kept out of every other player's vehicle, parked ones too; driving their own (`vehicle_push`), their vehicle is moved out of the one it runs into with the game's entity placement. Static research: game_offsets.md, "A seated rider and solid vehicles". Tests: unit oracles with 12 mutants, 2 config mutants, `test_vehicles_group.py` (fake world through the real server) with 2 mutant builds. Unknown until live: whether the network shows the seated pose while the player state is on foot, what the placement does to a driven vehicle's speed

**2026-12-10, live, truck, two copies on one PC.** The visitor boarded with J. Process reads confirmed the held mover at the
cab seat and the vehicle state bit. The log recorded capsule disable while seated and release on dismount. The mover
returned to free on the ground. A second run using F reached the displayed truck, whose actor ID was the game's
`0x1fffff` sentinel. The game's Use Vehicle action produced no board. Both runs stopped without fault records and the
original saves matched.

**2026-12-20, live, no pack in the cab, two copies on one PC, Episode 3 save, `others_gear` on.** While the visitor sat in the host's
truck, bits 0 and 1 of their inventory's `+0x4c7c` read 1 and their own screen showed no pack; the host's game removed the pack
and the spare shoes from the visitor's body (`5 pieces kept, 2 removed: HLP_Boot HLP_Backpack`). After getting off the bits read 0 and the
host's game made both again. Result: passed. Seen in the same pictures, and in one of 2026-12-13: the seated passenger's upper body
stood out through the truck's roof on both screens. Fixed, next record.

**2026-12-20, live, a passenger who really sits, two copies on one PC, Episode 3 save.** Truck: the seated passenger's hips read
0.18 m over their place and their knees ahead of them, level with the driver's (2.12 m and 2.13 m in the truck's frame), also after
the drive; on both screens nobody came through the roof. The driver's truck did not sink (0.0 m) and drove 58 to 77 m with two
presses of W in all fifteen runs with the final change; with only the body made not solid it drove 2 to 6 m a press in three of four.
After getting off the passenger stood again, or crouched again when they had been crouching before they boarded (left idle for about a
minute, Sam sits down by himself). Bike: four runs, 54 to 60 m with two presses, the passenger's hips at 1.18 m behind the driver's at 1.04 m. Result: passed. Not seen then: the Xbox app's build, a
real second PC, and more than one passenger (next record).

**2026-12-20, live, the rest of riding along, Episode 3 save.** *Garage:* two runs got off inside a garage; the game lifted the passenger
19.2 m onto its roof and the mod put them back beside the truck both times. *Two passengers, three copies on one PC:* on the
truck one sat in the cab and one stood on the roof, on the bike one sat behind the other; no gap to their places over drives of 66 m
and 46 m, both set down on the ground. Passengers who sat resting when the key was pressed got up first and then boarded. A bike that went
off a 15 m drop threw its driver off and both passengers were set down beside it. *Xbox app's build as the passenger:* sits in the cab,
pack hidden, held on the seat over 78 m, hips level with the driver's. *Two real PCs:* the second PC's passenger sat in the cab over 64 m, stayed
on the seat and stood beside the truck after. Result: passed. More than two passengers, and a sleeping passenger, were only tested without a game.
**Seen and not fixed:** while the vehicle moves, the driver's game draws a passenger behind their seat by the network's delay (about the
truck's rear at speed; right again when it stops); and on steep ground a passenger's game can draw the driver above the cab, because the truck
shown there stands lower on its springs than the real one.

**2026-12-11, live, native Use Vehicle, two copies on one PC.** A garage truck's actor-backed
follower was attached in the guest's game. The initial position at 2.88 m produced no native offer.
At the left door, the game offered the follower's own local actor at 2.51 m. F triggered native
boarding. Process reads put the held mover on the cab seat with the vehicle bit set. The rider stayed
on the seat while the host drove. Dismount restored the capsule, cleared the mover and vehicle bit,
and set the rider down without a drop in the measured three-second window. Both copies passed
isolation checks, produced no fault records and left the original save hashes unchanged. The
optional vehicle-push step was skipped.

<a id="floating-carriers-in-group-play"></a>
### Floating carriers in group play (`others_carts`; riding on one with J)

Built and tested without a game (2026-11-20). **Live:** a cart the host towed (linked with the game's own routine, lab `cartlink 1`) was shown in the visitor's game; the visitor got on it with J (held on it: "PASSENGER on player 201's floating carrier"). Carried while the host walks: live (2026-11-20), the visitor rode the host's cart 13 m (the rider follows where the mod last put its copy of the cart; the entity's own pose lags). Towing a cart behind a vehicle: "Towing a floating carrier" below

<a id="the-worlds-enemies-in-group-play"></a>
### The world's enemies in group play (`group_enemies`; policy `enemies`; `…/coop/events`)

**2026-11-20, live, two games on one server.** The host alarmed the camps and eight camps in the visitor's game went to caution. The host made a MULE faint and the same MULE, identified by locator UUID, was down in the visitor's game.

**2026-12-10, live, two copies on one PC with an Episode 3 save.** The gazer watcher installed on the host, recorded a death
edge and restored its hook. The visitor's log recorded the same gazer disappearing after the host sent the event. Both
copies stopped without fault records, and the original saves matched.

**2026-12-11, live, one disposable copy.** The hunter snapshot reported the hunter and gazer managers with zero tar and
crowd entries. The probe recorded zero faults, and the original saves matched.

**2026-12-11, live, one disposable copy, natural BT catch.** The baseline tar and crowd lists were empty.
During the catch, the hunter census read one tar row and one local crowd row with eight members.
The active area matched the entity observed by the hands watcher. The probe observed the subsequent
release. The crowd class and target identity remain unverified, and one tar row remained after release.
The original saves matched, both isolation checks passed and no fault records appeared.

### MULE camp authority and copies

**2026-12-10, live, one camp in two copies on one PC.** With group enemy authority, puppets and the camp gate enabled,
the porters stood 30 m apart. Both games agreed on the holders of shared MULEs within 0.11 s of listing them in both
games. Corresponding copies stayed within 1.61 m over 41 samples in a 15 s window. Both games had members nearer their
own porter, and no member slept in both copies. After one porter moved about 400 m from the camp, the remaining game held the members
or ran them natively within 0.78 s. This run covered placement, ownership and departure. The alert hold, direct targeting
and restrain gauge remain unverified by this check.

<a id="mules-in-the-same-place-in-group-play"></a>

**2026-12-13, live, two copies on one PC, hits and tie-ups relayed.** The guest hit and tied a MULE the host's game runs. The
host's MULE lost life and its tie gauge filled. With `group_enemy_restrain` off the gauge stayed empty. Both copies passed isolation and fault checks, and the original saves matched.

**2026-12-16, live, two copies on one PC, the native `DamageInfo` path (`group_enemy_native_damage`).** `dskit smoke mulesam` stage
`relay` with the record queue refused in the host (`mulehit replay off`, lab): the guest's relayed hit on a MULE the host runs, 150 m
apart, went through the game's own `DamageInfo` -> `OnHit` once (`ENEMYHIT damageapply ... attacker 0x1fffff ... owner body`, then
`settled ... stamina 1500.0 -> 1300.0`), the MULE turned suspicious, the echo of the injected hit was recognized (counted once) and the
tie gauge filled. Before the fix the same path skipped every relayed hit ("the client's body has no actor id in the host's game"); the
credit is now the game's own none id. No fault record, the saves matched.

### MULEs in the same place in group play (`group_enemy_positions`, opt-in, with `group_enemies`; the relay's STEER, types 106 and 107)

Retired after v0.3.7 (superseded by `group_enemy_authority`); this record is kept as history. Its tests
(`groupmules_test.cpp`, `test_mules_group.py`, `fake-groupmules-keep.so`) and its mutants were removed with it.

Built and tested without a game (2026-11-21); run live 2026-11-22 (two copies at one camp: holds and follows, the walks taken, the two games' MULEs a median 5 m apart); then a MULE on both sides of a cell's edge got one voice and the teleports came nearer (4 m for one that does not walk, 10 m while it walks): live median 4.65 m apart (was 5 to 9.65); then the walk aimed 2 s ahead of the holder's MULE with fewer new destinations, a run asked through the game's move speed request (never kept: the walk task writes its own gait), and a 1.5 m teleport out of the porter's view: live follower median 1.5 to 2.6 m, max 5.6 m; then a 6 m walking teleport (was 10) and a new destination every 1 m or 1 s (was 2 m, 2 s), not yet run live. For each enemy group (the MULEs of one cell of a 128 m grid) the game whose porter is nearest the cell's centre holds it (a 15 m hand-off; two holders settle on the nearer, the lower id on a tie; silent 1.5 s holds nothing) and sends its MULEs' places by locator UUID twice a second through the relay to the players near who are shown it; the other games walk their own copies there with the forced destination of `enemy_position_goal` and teleport from 10 m (4 m for a copy that does not take the walk); a MULE on the two sides of a cell's edge in two games is said by the better holder. About 600 bytes a second for a camp of 12 MULEs from its one holder to each player near. Tested in memory (holders, hand-off, ties, silence, the edge through a camp, standing and trailing copies, aiming ahead, running, out of view, the budget with ten players, 15 mutants; the wire and the relay with 7 more) and with three copies of the real mod in the fake world through the real `coop-world` (mutant build: a holder never gives a group up). Unknown: the live numbers after the edge and snap changes, the walk's speed for an alarmed MULE, riders (left to each game). Not in the launcher's group config.

<a id="mules-that-react-to-every-sam-group_enemy_authority"></a>
### The same MULE health on every screen (`group_enemy_vitals`)

Design: [enemies.md](reference/features/enemies.md#the-same-mule-health-on-every-screen-group_enemy_vitals). No run in the game yet: the checks below are what the key waits for.

| Check | Setup | Expect |
|---|---|---|
| Same health in a fight | two games at one MULE with the authority in one; `mulesam_smoke.py` stage `vitals` | the `AUTHORITY` rows' `life` and `stamina` of the member agree in both games within 2 % of full while the MULE is fought, and fell below full |
| A hand-over keeps the damage | the same, then `authority mute 14` in the authority's game; stage `vitalslost` | the other game takes the member and its `life` is within 2 % of the value read before, not full; `ENEMYHIT carried ... (the old authority's word at a hand-over)` |
| A soldier is not written | a WW1 soldier near a followed copy | no `ENEMYHIT followed` for its key |

### A dead MULE's corpse shared (`group_corpses`, `group_corpse_apply`)

Design: [enemies.md](reference/features/enemies.md#corpses-group_corpses-group_corpse_apply).

**2026-12-16, live, two copies on one PC (`dskit smoke muleapply`, stage `corpse`).** s0 ran the Lake Knot camp, s1 followed its MULEs
as puppets 12 m from the corpse. s0 killed a MULE; both games listed it dead within 40 s. The pad pick-up of the corpse missed on every
side (the game's first-kill radio call plays meanwhile), so the carried news was said through the server with s0's token: s1 logged
`CORPSE carried elsewhere: hide key ...` and the actor's hidden bit read back set; the lying news showed it again (bit clear); the gone
news hid it for good (bit set). No fault record, the saves matched. The mutant run (`MULEAPPLY_CORPSE=off`) logged
`(not done: group_corpse_apply is off)` and the copy stayed shown. The pictures for the record (`corpse-*-s1`) frame s1's porter
from behind and do not show the corpse clearly.

| Check | Setup | Expect |
|---|---|---|
| Hidden while carried elsewhere | `muleapply` stage `corpse` | `s1_hides_it`, `s1_hidden_bit_set` |
| Shown again when it lies | the same | `s1_shows_it_again` |
| Hidden for good when gone | the same | `s1_hides_it_when_gone` |
| Not yet run | a real carry to an incinerator, a second PC | the other game's copy follows each step |

### The baggage gate (`group_baggage_gate`, `group_baggage_gate_apply`)

Design: [enemies.md](reference/features/enemies.md#the-baggage-gate-group_baggage_gate-group_baggage_gate_apply).

**2026-12-16, live, two copies on one PC (`dskit smoke muleapply`, stage `gate`).** The detour went in in both games
(`BAGGAGE the can-move check is gated`). The first rule ("refuse while this game follows any MULE") refused the take of a MULE s0 ran
itself once the camp split between the two games (run ae8ma: about 2,000 refused moves in s1, most of them into MULEs s1 ran), so the
gate is now per MULE: a move into a MULE is refused only when that MULE is a puppet here (the destination's carrier component, `+0x28`,
equals the puppet's `actor+0xe58`), a move into a post only where this game runs no MULE. Run ae9ma, the camp split (s0 followed 4
MULEs, s1 5): s1 made a crate and asked the game's own MULE take (`wcargo gather`) for the MULE s0 runs: `result=not taken`, the crate
stayed on the ground, s1's refused counter grew (9 refused in the run). s0 made the same take: the crate went onto the MULE (location
2, carrier 8), s0 refused nothing. s1's porter picked its crate up (location 2, carrier 1). s1 let 2,855 moves into the MULEs it runs
itself through. No fault record, the saves matched. The mutant run (`MULEAPPLY_GATE=off`) let s1's take put the crate on the puppet
MULE (the loss the gate prevents).

| Check | Setup | Expect |
|---|---|---|
| Refused where the MULE is followed | `muleapply` stage `gate` | `gate_refused_take_s1`, `gate_refused_counter_grew_s1` |
| Done where the MULE is run | the same | `authority_take_permitted_s0` (`authority_not_refused_s0` when s0 follows no MULE) |
| A porter's own pick-up | the same | `porter_move_permitted_s1` |
| Not yet run | the cargo menu's move into a MULE post, a second PC | the game's own refusal message |

**2026-12-16, live, the post rule (`muleapply` stage `post`, runs eg2post and eg3post, both failed at `s1_posts_held`).** The new lab verb
`wcargo postcheck I` asked the game's can-move check, through the gate's detour, for an empty list into the slot of a record on a MULE post
(`slot_carrier=9`): the game's own answer came back (`answer=1 reason=0`), nothing moved, no fault record. The refusal itself was not seen:
the rule applies only where a game follows MULEs and runs none, and s1's game always ran at least one MULE of the Lake Knot camp
(`BAGGAGE ... puppets yes (carriers 6, runs yes ...)`) at 50 m and 150 m west of the anchor MULE and 2 m behind s0 after leaving the camp
for 30 s. So the post rule is still game-free only, and in a camp with two players near it rarely applies.

| Check | Setup | Expect |
|---|---|---|
| Not yet seen | a game that follows MULEs and runs none (`posts_held=yes`), `wcargo postcheck I` | `answer=0 reason=3`, the gate's refused counter grew |


### War shells observed and sent (`war_shells`), and the launcher freeze (`war_shells_freeze`)

Design: [enemies.md](reference/features/enemies.md#thrown-items-and-war-shells).

**2026-12-16, live, two copies on one PC (`dskit smoke bosses`, Cliff's first war replay, area 500).** With `war_shells` on in both
games the detour went in (`WARSHELLS on`). In the war each game observed about 30 launcher fires, sent the shells of the launchers it
is the authority for (5 and 9 shells, 135 and 288 flight samples, 4 and 7 ended) and left the rest (`not ours` 16 and 8); each game heard
the other's samples (`THROWS ... heard 304` and `144`, no bad payloads). The game's own launchers kept firing in both. No fault record,
the saves matched. The smoke itself stopped at its own boss-hit check (`hit_converged_s1`), which fails the same way in earlier runs of
this replay without `war_shells`. Not shown in that run: the receiver did not draw a war shell yet, so each screen showed its own
launchers' shells only.

**2026-12-16, live, two copies on one PC (`dskit smoke bosses` with `BOSSES_REPLAY=292 BOSSES_WARSHELLS=1`, stage `warshells`; runs eg4ws
and eg5ws, both passed).** With `war_shells_draw` on (its default) each game drew the other's shells. Run eg5ws: s0 sent 25 shells (24 ended
with the burst flag), s1 sent 11 (11 with the burst flag); s1 drew 23 of s0's shells (`THROWPROPS ... | war drawn 23 flights 23 bursts 23`, 46
effects put through the game's effect call, 44 of 46 looks from the launcher with the same tag), s0 drew 11 of s1's (21 effects, 19 exact).
The look lines read `WARSHELLS draw: tag ... (its launcher's) flight effects 1 impact effects 1 hold 3000 ms`. The lab's test shell
(`warshelltest 25`, received as another player's) fell 25 m beside s1's porter and burst: the picture at its burst time shows the shell's
explosion beside the porter in both runs, the one after it smoke and embers; the porter's health stayed 1000 of 1000. The other
pictures (both screens every 5 s for 90 s) face the trench and frame none of the real shells. Both games alive, no fault record, the saves
matched. Run eg4ws (s1 the sender): s0 drew 11, 20 effects, 19 exact; the first shell before any own launcher fired was drawn bare
(`no shell resource learned`).

**2026-12-17, live, two copies on one PC (`dskit smoke bosses` with `BOSSES_REPLAY=292 BOSSES_WARSHELLS=1`, stage `warshells`; the launcher freeze,
`war_shells_freeze`; runs 9bowsf2a with `BOSSES_WARSHELLS_FREEZE=0` and 9bowsf3a with the freeze on, both passed, the same build).** In this replay s0 ran
every launcher near the porters (it sent 17 shells in both runs, 15 ended with their burst) and s1 drew them (17 drawn, 32 effects, 30 from the launcher
with the same tag). Control, freeze off: s1's own launchers fired 94 shells, 46 of them while s0 was sending that launcher's shells (`doubled 46`):
each of those showed twice on s1's screen. Freeze on: s1 held its launchers of the 7 tags it heard from s0 (`WARSHELLS hold: ... 7 launcher(s)`), held
27 fires, fired 34 of its own (`doubled 0`), and still drew s0's 17. s0, the authority, heard none of s1's shells, held nothing and fired and sent as in
the control (58 and 61 fires). Both games alive, no fault record, the saves matched.

| Check | Setup | Expect |
|---|---|---|
| The freeze holds the receiver's launchers | `bosses` stage `warshells`, `BOSSES_WARSHELLS_FREEZE=1` (default) | `held_some`, `doubled_under_held` (doubled 0) |
| The control shows the double | the same with `BOSSES_WARSHELLS_FREEZE=0` | `doubled_seen` |
| Not yet run | a game alone in a war (game-free only: nothing heard, nothing held), a second PC, WW2 and Vietnam, a hand-over of a launcher between two moving porters | |

| Check | Setup | Expect |
|---|---|---|
| Launchers fire in both | `bosses` stage `warshells` | `launchers_fire_both` |
| The test shell drawn and burst | the same, `warshelltest 25` in s1 | `test_shell_burst_s1`; the burst picture shows the explosion |
| The other game's shells drawn | the same | `war_drawn_s1`, `war_flights_s1`, `war_look_line_s1` |
| Sent shells end with their burst | the same | `sent_shells_burst` |
| Not yet run | a picture of a real drawn shell in flight, a second PC, WW2 and Vietnam | the carrier and its trail follow the sent arc |

### A catcher's cleared area for every player (`group_cleared`)

Design: [enemies.md](reference/features/enemies.md#cleared-areas-group_cleared). Built and tested without a game; not run live. Checked: the event
round trip, said once per sphere, a sphere in a save is not news, the server rule and payload (`clearedareas_test`, 2 mutants), the write on a fake manager memory
with and without room, and 15 mutants (`groupcleared-test`). Both `fake.so` and the MinGW `mod.dll` build.

| Check | Setup | Expect |
|---|---|---|
| Far player gets the area | two games in one shared story; one beats a catcher, the other stands 300 m away with no catcher copy | `CLEARED applied` in the other log; `BringCatcher` command 0 refuses there |
| Late joiner | a third game joins 2 minutes later | it gets the area with about 180 s left |
| Fight player unchanged | the player who fought | no second sphere within 3 m (list count +1) |

### The porter's own worn gear (`OWNWEAR` log lines)

A diagnostic only, no key and nothing written to the game: the log gets an `OWNWEAR` line at the first look in a world, a new world, a game event or a load beginning and ending,
5 s and 30 s after those, when the body variant or the worn pieces/backpack change, and a warning (at most 5 per world) while the porter wears no suit or no gear. At most 24
lines per 10 minutes. It is there for the open case of a Sam found without suit, boots and backpack: the next occurrence names the transition. Tested without a game
(`ownwear-test`, 5 mutants); not run live.

### A gazer another player hurt (`group_gazer_health`)

Design: [enemies.md](reference/features/enemies.md#a-gazer-another-player-hurt-group_gazer_health). **Live 2026-12-23, two copies:** a blow of 30 % in one game took 30 % in both and nothing more in the 18 s after; with the key off in the second game that one kept its full life; with
`group_gazer_authority` the same, counted once; and two blows in the same moment, 14 % each, were both gone in both games (700 to 420 permille). The first run of the day found that a life written for the others was
said back as a blow of one's own, so that a single hit ran the BT down to almost nothing; that is fixed and has a mutant. Again on 2026-12-27 with `group_gazer_authority` on, now that BTs hunt every player: 30 % taken in one game was gone in both, once, and stayed so. `dskit smoke gazerhp TAG` (its `worldbts` line ends `seen N seen_gazer N`: the `bosslife` events read from the server, and those with the gazer bit) runs the first, a control with the key off in the second game, and the repeat with `group_gazer_authority` (a cold run; `GAZERHP_STAGES=share`, `control` or `authority` runs one variant on its own; the hurt there is a poke on s0, whether s0 runs the gazer or follows it; the authority stage judges that s1 follows, not counted twice and never raised).

| Check | Setup | Expect |
|---|---|---|
| Same share in both games | two games near one gazer, no `group_gazer_authority`; `gazerhp hurt 40` in one, `gazerhp read` in both | the other game's `permille` within 2 of the first's within 3 s; `BTHP another player hurt a gazer` in the other log; the first game logs no `BTHP another player` for it |
| Not raised, not to 0 | `gazerhp hurt 90` in one game, then `gazerhp hurt 50` in the other | what each took is gone in both, at least 0.1 % is left; no `gazer` destroy event from this |
| With the authority | the same with `group_gazer_authority` | no gazer written twice: the life lost matches one blow in both games |
| Far games | a third game far from the gazer | no write there; it logs nothing of the gazer until it is near |

### Enemies that perceive every Sam (`group_enemy_perceive`)

Design: [enemies.md](reference/features/enemies.md#enemies-that-perceive-every-sam-group_enemy_perceive). No run in the game yet: the
checks below are what the keys wait for. Every targeting check keeps the two Sams far apart (the one under test at least 150 m from the
other, outside every weapon and area radius) and asserts the distance from the processes; a host-only area mutant must fail.

| Check | Setup | Expect |
|---|---|---|
| Resource | one game, `group_enemy_perceive_apply`, a lab read of this game's porter | `Sam+0x58 -> +0x3b0` is an `AIVisualStimulusResource` with life -1; the agent of a body's entity (`+0x170`) answers `vt+0x10` with the body |
| Make and remove | two games; Sam A 40 m from an awake MULE, Sam B 150 m or more from A and from every other enemy's weapon and area radius, with that MULE within 300 m of B's body in A's game | a node for B's body in A's pool (live list), the local id, the body's place; removed after B goes down, enters a cutscene or leaves; the pool count returns to its start; no node when the key is off |
| Classifier | the same, with a MULE and a soldier | the visual sensor's player channel in A's game holds a second record whose stimulus is the node |
| Pick | `group_enemy_perceive_pick_apply` | the notice store of a MULE that sees both holds the picked player's record first; it follows the nearer Sam with 8 m hysteresis; a Sam in a cutscene or safe zone is never first |
| Guard | remove B's body (a world change) with a node live | no crash; the node invisible before the free; nothing left in the pool |
| Cost | ten minutes at a camp, both keys on | the two detours' call counters and the tick time |

> **2026-12-10, live, two copies on one PC, `tools/dskit/kit/perceive_live.py` (a trap MULE, `authority give` pinning it to the host's
> game, the 10 s `PERCEIVE` lines of the mod log).** First run found a bug: the pins of the perception calls were checked again every
> tick, saw our own detour at the start of `World::RemoveEntityNow` and stopped the feature after one tick (fixed: checked once, before
> the detours). After that: **Resource** passed: `Sam+0x58 -> +0x3b0` is a resource with life -1. **Make and remove** passed: a node
> for the other Sam's body, held and moved 320-400 times in 40 s, released and removed (counters made 1, removed 1; the visual pool's
> node count 55 with it, 53-54 without, other nodes of the game come and go), no faults, none lost; with the key off no node, no
> `PERCEIVE` line, no reaction (the host-only mutant). **Guard** passed once by a body freed under a live node (guarded 1, no crash).
> **Classifier** passed only close up: with the second Sam 8 m from the MULE (diagnostic, both Sams near: not a targeting test) the
> sensor swapped their record to the front 55 times and emptied the bucket 28 times (`picks` 804, `changes` 6); with them 25 m (host
> Sam 130 m away, separation 155 m asserted from process state) and 8 m (host 145 m away) from the MULE the player channel stayed empty
> (`picks` 0 in 3,000 calls): no record for their stimulus and none for the far host, so the MULE's sensor gives no record at that
> range or with the host so far (not known which). **Pick**: `picks` and `swapped` are counted; whether the notice then names the
> other body is not read (unknown), and the MULE was never seen reacting to them. **Cost**: the sensor detour's own part averages
> 140 to 240 microseconds per call (maximum 2.5 ms; about 150 calls a second on the AI threads, while a stimulus is held), the guard
> about 50 ns per call; read from `PERCEIVE stimuli ... sensor detour calls N ns N max ns N`.

**2026-12-13, live, two copies on one PC, stimulus and pick on.** The host stood 160 m from a MULE and the guest 8 m from it.
The host's game made one stimulus for the guest's body, and the MULE's player channel held a record of it under the
guest's player id. Both copies passed isolation and fault checks, and the original saves matched. Aim, turn and walk toward that body
are not built.

**2026-12-13, static and game-free.** The resource's height offset is one float (`0x242f340`). The mod had read three, and in
some runs the two after it were not zero and moved the stimulus out of the world. Fixed with a mutant test.

### MULEs that react to every Sam (`group_enemy_authority`, on by default in the launcher, with `group_enemies`)

Design: [enemies.md](reference/features/enemies.md#mules-that-react-to-every-sam-group_enemy_authority).

> **2026-12-02, live, two copies on one PC, one server, `group_enemy_authority`.** At a MULE camp with two Sams 30 m
> apart: every MULE listed in both games has the same player in both; those nearer a Sam are his; the copies are within
> 1.0 m over 15 s (24 pairs); none is asleep in both; a MULE changed sides in a fight as the other Sam became nearer.
> With the second Sam 400 m away, 1.1 s later nothing is asleep in either game. Result: passed.
>
> **2026-12-02, later, the same camp, five runs** (two with only `group_enemy_authority`, three with `group_enemy_positions` too, the
> recommended play style; a sixth, before the shared STEER below, is the fault it fixes). Copies' distance over 15 s: median 0.2 to 0.3 m,
> 95th percentile 0.9 to 1.1 m, largest of a followed copy 2.25 m (a running MULE, 0.45 s old word; the stage's limit is 2 m, so one
> run misses it). A MULE that just came into reach of the second game, about 100 m off, shows its own place there for a read before it
> is followed. With both options the two senders took each other's STEER turns (no word for 2.4 s, copies 6 m apart): one STEER now
> carries both, and the oldest word is 0.5 s.

<a id="story-bosses-together"></a>
### Story bosses together

A boss fight is no longer offered as an ordinary catcher fight (2026-11-20, test and mutant). Boss Battle replays together (opt-in `group_replays`, mod/README "Boss Battle replays together"): built without a game (2026-11-20): a replay one player starts is said through the server and started from the private room of the others who opted in, by the code the room's own logic writes; one boss life for BT bosses (lowest of the players, never up, never zero); tests with three players and a server, 9 mutants, a server test. The path was read statically (`game_offsets.md` "Boss replays"); lab hooks and commands to check it live (`replaylog`, `privateroom`, `replaycode`, `bosslife`). Not run with a game; human health (Higgs, Cliff) now has experimental readers, off by default pending live verification (see the story-boss row above)

<a id="footpaths-walked-together"></a>
### Footpaths walked together (`group_footpaths`; server rules `footpaths`, `footpath_days`)

Static research (2026-11-20, `mod/game_offsets.md`, "Footpaths: the roads porters walk"): the game's road manager uploads the path its porter walked between two of the game's own locations as `createRoad` (two location ids, areas, length, height difference, the path in base64 with a digest under a game key), asks for other porters' roads with `ro` in `findQpidObjects` once after a load and then as the porter moves between places (at most every 300 s), checks each (both ends must be the game's own locations) and fetches it with `getRoadData` into the road system's table (high for shapes and branches, medium for meaning). Whether a received walk is drawn (worn path, map) is **unknown**. Built and tested without a game; not run live (2026-11-20): `coop-world` stores walks, hands each player the others' walks touching the asked location or areas, the most walked routes first, two per route, fading after `footpath_days`, three walks per route and 500 per player kept, under the rule `footpaths` (fourteen mutants, `test_server.py` over sockets); the mod's `group_footpaths` reads `…/coop/footpaths` and sets the road manager's own ask-again byte while it is idle so the game asks at once (five mutants, config mutant, `test_footpaths.py` in the fake world against `coop-world`). Not run live; not in the launcher.

<a id="roads-paved-together-in-group-play"></a>
### Roads paved together in group play (`group_roads`)

Built and tested without a game (2026-11-20): the game takes only a share of the others' paver materials by its own rules; the mod gives the rest (what the server told the game, less what the game took and what the mod gave before, a ledger per server) with the game's own routine. **Live once (2026-11-20, one game):** a stand-in's materials on the server before the game loaded; the game asked once at load and took its share; the mod gave the rest to pavers 252, 2042, 2043, 2501 and 2503, and 2501 reached its road (level 2)

<a id="structure-levels-in-group-play"></a>
### Structure levels in group play (world events kind `level`)

The game tells its server nothing when its porter upgrades another player's structure (probe, 2026-11-20). The mod says a rise under the structure's online id; the others' games raise theirs with the game's own routine. **Live once:** the host's generator (a stand-in's, built in both games) rose to level 2; the visitor's game gave it the missing 400 metal and queued its level-up. Materials short of a level are not shared

<a id="materials-and-repairs-on-shared-structures"></a>
### Materials and repairs on shared structures (`group_materials`; world events kind `supply`, per structure and player)

Built and tested without a game (2026-11-20; [Materials and repairs on shared structures](reference/features/structure-upkeep.md#materials-and-repairs-on-shared-structures)): what a porter puts into a structure short of a level, and their repairs, reach the same structure (by online id) in the others' games: materials topped up to the others' totals with the game's routine for other players' materials (a rule on the game's state, so neither a `level` raise nor a reload nor an answer read again counts twice), a supplied next level queued once; repairs turned into durability once (a ledger per server). The builder's info log is told. The server keeps one entry per structure and player, in the world file, under the paver rule. Tests: two games through a server without a game, two copies of the real mod in the fake world through the real `coop-world`, mutants. Not run live; not in the launcher. Wear is kept in step by `group_wear` (next row). Static research: the structure's menu does send `setConstructionMaterials` (the 2026-11-20 probe used the lab's delivery, which skips it)

<a id="timefall-wear-kept-in-step-on-shared-structures"></a>
### Timefall wear kept in step on shared structures (`group_wear`; world events kind `wear`, per structure and player)

Built and tested without a game (2026-11-21; [Timefall wear kept in step](reference/features/structure-upkeep.md#timefall-wear-kept-in-step), [Timefall wear kept in step](reference/server-api.md#world-events)): each game says the durability of the structures within 300 m of its porter (when it changed by 2% of the full durability, else every 20 s); the server hands every game only the one to follow per structure: the builder's while their game says it, else the lowest player number among the games that said it in the last minute, never to the game it came from. A copy that differs by more than 2% (at least 1) is set to it with one write of the durability (`+0xd8`) on the game thread, checked as a construction object; never the builder's own copy, never past the full durability or below 1, no lower value for 60 s after a repair here. Opt-in key `group_wear` (config mutant). Tests: the server's choice (6 mutants), the mod's rules (6 mutants), two copies of the real mod in the fake world through the real `coop-world` (mutant build). Not run live; not in the launcher. Unknown: whether the game reacts to a durability written from outside beyond reading it, and whether 2% fits how fast timefall wears.

<a id="zipline-networks-across-players"></a>
### Zipline networks across players (`group_ziplines`; world events `level`)

Static (2026-11-20, `mod/game_offsets.md`, "Ziplines: how the game links them"): a link is not data. No server message carries one; each game links a zipline when it is made to every zipline of the same world within its reach, whoever built either and in any state, both ways, and a zipline taken down leaves every list. So others' ziplines that livebuild builds here join this player's network, a link between two players' ziplines exists in every game that holds both, and a removal on the server breaks it everywhere; what must travel is the ziplines and their levels (the reach follows the level). Built and tested without a game; not run live (`mod/ziplines.h`, `mod/zipline_levels.h`): every 5 s the links are read and checked against the game's rule; a pair in reach that is not linked, or a link to a zipline that does not stand (a save's zipline kept out under the server's world is still linked by the game), found at two checks running, is repaired with the game's own link pieces (checked by bytes and by their call sites in the zipline's code), eight a step; this player's own zipline levels are said as `level` events. Received levels raise standing Net ziplines independently of `group_enemies` and wait for a late construction or load; only levels 2 and 3, with bounded native retries, no echo and no change to a save's own zipline. Fake construction table, late-arrival level tests, three fake construction worlds through the real strand API in process, nineteen feature mutants and a config mutant. **Not run in a game**: a livebuilt Net zipline linked and ridden, the repair calls, riding across. Not in the launcher's group config yet

<a id="orders-taken-together-in-group-play"></a>
### Orders taken together in group play (`group_orders`; policy `cargo`; `…/coop/events` kinds `order`, `unit`)

Built and tested without a game (2026-11-20; [Orders taken together in group play](reference/features/group-orders.md), [Orders taken together](reference/server-api.md#world-events)): a standard order one player takes at a terminal starts a party; the games of the players standing within 30 m of them within two minutes take it on too with the game's own start request; a unit any of them hands in is marked delivered in the others' games, a success completes it there, the leader's give-up gives it up there, a member's give-up leaves alone. The server keeps one entry per order and party for a day and lets only the leader start or give up their party. Game-free tests, 9 decision mutants, 3 server mutants, a config mutant. The launcher writes it with the notice token (`launcher/core.cpp`); not run in a game

<a id="cutscenes-together"></a>
### Cutscenes together, with a vote to skip (`cutscene_skip`)

**2026-12-01, live, order 1's hand-in through the private room.** One game: the mod's skip ended every scene of the chain, two
movies included, with no key pressed. Two games on one PC, server rule `cutscene_skip=all`: every scene had the same id in both
games (movies their resource id, real-time scenes the fallback of the last changed order and the scene's place in the chain).
A skip press was counted as a vote and the scene played on for 18 s while the other game was not affected; when the other
player pressed skip, both left within 14 s of that press (the mod's line: `skipped by vote: 2 of 2`), later scenes and a movie
the same; hold to skip (F10, 3.5 s) let one player leave alone and the other stayed. Both then finished the order and started
order 2. No crash. Two faults found on the way are fixed: the terminal's menus were taken for scenes, and a menu being rebuilt
switched the vote off for that scene. The mod's work in the pause menu ran in scripted runs of one order. The same run with `majority` first
found that the player whose vote decides did not leave when the mod closed their pause page first; since then the deciding press
skips by itself, and the rerun passed (both left within 14 s). Unknown: more than two players, `host` and `each` in a real game, a controller, a real network, a late joiner, other orders, credits and episode ends.

### Cuff order visibility

**2026-12-11, live, two copies on one PC, Episode 3 save.** Both games started standard order 445 (native key
226007). The leader used the lab toggle that calls the native setter. Both games' hidden bit changed to 1
and back to 0 after the leader showed the order. The authenticated server response delivered the event to
the visitor and omitted it for the sender. Invalid key and value each returned 400. A burst of 29 requests
in 0.391 s ended with the expected 429 response. Both copies passed isolation and fault checks, and the
original saves matched. The cuff menu binding and map marker refresh remain open.

### Shared story order claim gate

**2026-12-11, live, two copies on one PC, Port Knot Order 14 checkpoint.** Both copies installed the
native gate. The guest's Continue was refused while the host held the gate and reached the world after
release. Both games read Order 14 (native key 120) under way. One copy claimed it, the other reported
following the named holder, and the server returned that holder's claim. After the holder stopped and
its lease expired, the follower claimed Order 14. Both copies passed fault and isolation checks, and the
original saves matched.

**2026-12-12, live, Order 16.** The host reached the arrival cutscene trigger after the area streamed.
The follower started the same scene through its play fact and restored the fact. Both games recorded
completion and catcher spawn. The follower's own trigger stayed unset. Its UI still showed the
cutscene and boss-battle flags after completion, and the wide lock never opened.

**2026-12-12, live, two copies on one PC, Order 16 again.** After the completion was tied to the story's own fact, the followed
cutscene ended in both games, the wide window opened and closed, and the followed order itself was allowed during it.
With `order_gate_apply` off the same run logged no refusal. Both copies passed isolation and fault checks, and the original
saves matched.

### Shared order timers

**2026-12-11, live, two copies on one PC.** Both games started Order 38 (native record 270) through the
lab order command on the Episode 3 checkpoint. Each created a readable 1,200-second timer in StandBy,
at zero elapsed. The server returned no timer event to either game, and the native setter was never
called. Both copies passed isolation checks with matching original save hashes. The normal countdown
trigger and shared-order admission remain unverified.

**2026-12-13, live, two copies on one PC, no cargo carried.** Both games had Order 38 in progress. The lab started the game's own
timer in each. The server took both, the guest's game set its timer once to the host's (0.37 s to 3.93 s), and the two stayed
within 1 s. The order stayed in progress in both. The game's own start of this countdown (a story scene) is still unverified.

### Difficulty relay and subtitle observation

**2026-12-11, live, two copies on one PC, Episode 3 save.** Both native profiles read Normal (2)
before and after the check. Each game received the other player's authenticated difficulty event;
the two event ages were 0 and 1 s. Neither game issued a difference warning. One native subtitle
was relayed to the visitor, whose log recorded the line while subtitle apply was off. Both copies
passed fault and isolation checks, and the original saves matched. A different-difficulty pair
and native subtitle playback remain open.

**2026-12-16, live, two copies on one PC, subtitle showing on in both, two runs.** In each run the host's Sam sat down
to rest and said a line only the host's game played. The server admitted the host's subtitle event, and the guest's game
showed the line once in its own subtitle bar under the host's name; a picture of the guest's screen showed it. When the
host's game removed the line, the guest's game removed its copy, and a second picture showed the bar empty. Neither game
left a fault record, both copies passed isolation checks and the original saves matched. Showing the group's subtitles
is on by default since this run. A followed cutscene, a talk with many lines and a different-difficulty pair remain
open.

### Other players' Sams: the baby in the pod

**2026-12-16, live, two copies on one PC, Episode 3 save, indoors at a distribution centre, gear on (`others_gear`,
`others_carry`).** Until this fix each game's copy of the other player gave the baby the porter's offset with its sign
turned (`gameLocal`); the owner had seen the BB floating outside the pod on
other players' Sams since 2026-11-30. Static reading of the plain helper mover's update shows a piece stands at its local
matrix times the helper's world, with no sign turned, so the old copy stood about 32 cm from its place (not measured
before the fix in this run). After the fix (the offset as it is, `samLocal`), the kit's pose reader
(`looks_read.py PID pose`) read, in both games, the copy's baby within 1 mm of where the porter's own baby stands in its pod (the
porter's: 0, -19, -160 mm in the pod's frame), with the same rotation, while the two players stood 3 m apart facing each
other. Pictures from each game show the other player's BB inside the pod on the chest. The same run logged, in each game,
which of the porter's body variants the other players' Sams were dressed from ("suit", no switch under way). A body variant
switch while others are drawn (the private room's clothes, a naked or skeleton-only variant) was not run live: the log line
that warns about it is tested without a game only.

### Gear looks and BB pod lighting

**2026-12-12, live, two copies on one PC.** With gear-look apply off, both games twice read stable
appearance snapshots from the matched partner bodies. Both received fresh would-apply receipts and
recorded zero native writes. Isolation and fault checks passed, and the original saves matched.
Native appearance changes and BB lighting under stress remain open.

**2026-12-13, live, two copies on one PC, apply on in the guest.** The guest's copy of the host took the sender's
variations and shader variables on its worn pieces and held them. The pod's inside light matched the sender's BB in two
runs, lit for a calm BB and dark for a blacked-out one, and its bottom light was left to the game. The host, with apply
off, recorded zero native writes. Both copies passed isolation and fault checks, and the original saves matched. A light changing while a BB gets upset was not
seen.

### Gear on character bodies (`character_gear`, character choice stage 7)

**2026-12-16, live, two copies on one PC, gear on (`others_gear`, `others_carry`).** One game drew the other player, who
carried a loaded backpack, as Die-Hardman and then as Fragile (`puppet.character`). Both bodies wore the player's backpack
with its ten cases, the hip racks, the pod and the ammo pouch, and these moved with the body while it walked. The mod hung
every piece on the joint that Sam's helper uses, because neither body has Sam's gear helpers. Each copy stood where the same
piece stands on that joint of the watching game's own porter, to the millimetre while standing (`GEARFIT` 0 mm; the backpack
within 12 mm, as the porter's own backpack sways) and within about 25 mm while walking. Switching Die-Hardman to Fragile and
then back to Sam took the copies off each body before it went and put them on the next one. The cuff, whose helper the
porter's model lists on a joint past its skeleton, was measured from the watching porter's own cuff onto the right hand
joint and stood there (0 mm); the baby in the pod stood where it stands in the porter's own pod (0 mm). With Die-Hardman
shown, the watching game opened the terminal beside it (a game event, `TerminalOperation+Cutscene`): the seven copies came
off the body before the body went, and after the terminal and the pause menu were closed the body came back with all seven,
each 0 mm from its place. Neither game faulted. Not run live: the child's fit (0.75, from the table), a body with helpers of
its own, and a story cutscene or a load with a character body shown (the terminal's event takes the same path).

**2026-12-16 (later), live, two copies on one PC, Episode 3 save, the other player as Sam in casual clothes, Sam (child) and Fragile (porter suit).**
A body with helpers of its own (Sam in casual or private room clothes, 22 helpers): five pieces hang on its own helpers (`its own helper`), the cuff
on the right hand joint (0 mm). The backpack and pod are within 12 mm and 0 mm of the porter's, the ammo pouch 37 mm (the body's own helper sits
elsewhere). The baby in the pod stood 322 mm from the porter's (the game-local negation applied to its own offset, `GEARFIT` off 322 mm) and the
picture shows it floating outside the pod beside the body. Fixed: a piece on a body's own helper takes its offset as it is (`GEAR ... placed on the
body's own helper`); live with the fix the baby reads 0 mm. The child (0.75): backpack 9 mm, pouches, boot, head and cuff 0 mm; the baby was 40 mm
off (its own offset was not scaled by the fit), 0 mm after the fix; pictures show the boy with the backpack, pod frame and skeleton in place.
With Fragile shown and a raised hood, the watching game opened the terminal, the elevator cutscene and the private room's load ran (pause menu, Skip):
the seven copies, the body and the carrier went before the event (`removed 7 pieces`, `a cutscene or other event is on`); after the room the body and
carrier came back (`parts: 41 of 41 set (speed, hood part 54)`, shown 758 ms after live) and the gear again. Not clean: in that state (the watching game
back from the room through the lab's exit) the plan had six pieces (no cuff) and the baby copy stood at the pod's place (161 mm off): its own offset
was not read; not reproduced before the room, not understood. Open: the Sam double's baby (the same negation, other agent's work).

### Character looks

**2026-12-16, live, two copies on one PC, Episode 3 save, indoors at a distribution centre, `character_looks` on.** The
first game wore a speed skeleton; its log read the type ("skeleton speed, hood down") and sent it with its looks. It then
took Fragile, Die-Hardman and Deadman in turn, and the second game drew each. Each body passed validation (77 joints, Sam's
names). For Fragile the second game made the hidden carrier (live in 65 ms), checked its part tree, set 37 of 37 parts for
the speed skeleton and showed it 750 ms after it was live. Lab changes of the type then set the pieces of power (7),
all-terrain (6), support (6) and speed (6). The second game's pictures show Fragile with the raised sea otter hood (raised
by a lab stand-in: real rain did not reach an indoor spot) and the skeleton's lamps at her waist and knees. Die-Hardman and
Deadman got no hood. On Die-Hardman, whose own head covers Sam's cap and glasses, the copy hanging on Sam's head helper was
hidden (log line); his head is hidden by cargo in the pictures, so this was not seen. Tags stood 0.4 m over the head joint:
Fragile 1.94 m, Die-Hardman 2.06 m, Deadman 1.97 m. A save request raised an event: the body and the carrier went and came
back after it. Turning back into Sam removed the body and the carrier, and the second game showed Sam alone. Both copies
were alive throughout, shut down without fault records, and the original saves matched. Not checked: real rain, the exos
tint on the carrier (the sender wore none), whether the suit colour visibly changes Fragile's suit, and a story load with a
carrier up. Two runs.

**2026-12-16 (later), live, two copies on one PC, Episode 3 save, outdoors at Lake Knot.** Real rain (the lab's rain command, `WEATHER test: rain`): the
sender's own game raised the hood (`skeleton speed, hood up (porter)`), the second game set the carrier's hood part 54 and drew the raised hood on
Fragile (porter suit) over the speed skeleton's lamps; with the lab's hood down the head showed again (picture crops kept with the notes). The
exoskeleton tint: with the sender's tint at 20 and 40 the carrier's skeleton frames turned from dark to light grey (`exos variation N added`,
`removed` back at none or 3), seen in the pictures. The suit colour (0, 2, 9, 12 set on the sender): the second game logged `suit colour N set` for
the body and the carrier and read the value back from the body's table (12.0); on Fragile (porter suit) and on the Bridges porter the suit does not
change, only the raised hood does (dark blue, red, gold, green). (Corrected 2026-12-17, see below: the Sam double's whole suit takes the colour; it
is the character models that do not.) A private room entry from the terminal with the carrier up: carrier and body went at the event, came back after the load with the hood
(41 parts set). Not seen: the colour on a character body whose own model has a coloured piece (none found), a story load other than the room's.

**2026-12-17, live, two copies on one PC, Episode 3 save (Lake Knot terminal), `character_looks` on; suit colour.** The game's own Sam with colour 2
written into the porter turned red all over (suit, not only the hood), and so did a Sam double drawn with colour 2. Fragile's porter suit, the Bridges
porter and Sam's MULE suit as character bodies did not change, although `suit colour 2 set` was logged and the value read back from the body's table:
their models do not read the suit colour. The carrier's raised hood (Sam's porter suit) did, so v0.4.2 drew a red hood over Fragile's navy suit
(picture, the v0.4.2 build). With the fix (no colour on any character body or on its carrier) the second game logged no
`CHARLOOKS ... suit colour` line and drew the raised hood in the suit's own navy (picture). Both pictures were taken in one run each that
held the copies from deploy to shutdown, with the deployed build's hash checked before and after. Result: passed.

### Seeing yourself as your character (`self_character`)

> **2026-12-28, live, the same save, group play, as Fragile.** She handed order 21 in at the Craftsman's: the hand-in scene showed Fragile, not Sam, and so did
> the cargo menu after it. Leaving a private room she stood outside with her backpack, and a friend as Higgs beside her with his.
>
> **2026-12-28, live, two copies on one PC, Episode 3 save (the Engineer's shelter), group play, Fragile hosting and Higgs joined.** Fragile stayed Fragile in
> the pause menu, in the cargo menu (her figure with the load, 248 ms after opening) and at the delivery terminal. Each showed one pair of boots; the
> memory of both copies read the porter's own boots hidden. Loads lay under the cover and straps on both. Higgs was there, with backpack and cases, in the
> first picture after the pause menu and the cargo menu closed. After a terminal his backpack was missing for about 8 s (the wait after a game event,
> now 1.2 s for a terminal).
>
> **Later the same day, two more rounds in the same place with that change.** Ten characters were put on the friend one after another and looked at from the
> host's copy (Cliff, Heartman, Die-Hardman, Lockne, Amelie, Fragile's suit, the porter, the medic, Sam as a MULE, Higgs), with Deadman and Mama played: each was
> itself, with one pair of shoes (Amelie barefoot, as in the game), backpack, cases, pod and cuff in place. The terminal's Private Locker page showed Fragile with
> her load. After a terminal the friend stood there with backpack and cases in the second picture (about 1.3 s; before about 8 s). Seen and left: a small yellow
> piece of the pack shows through Deadman's coat.
>
> **The same day, a third round at Lake Knot City.** Found: a friend drawn as a character had no solid body (`COLLIDE ... attaching the capsule failed` on every
> character body: the game puts a capsule into the world only for an owner whose own collision is on, and a character's is off for good), while the pack and the
> cases worn on it were solid. With the fix the log says `on: the body blocks the porter` on a character's body, Fragile walking straight at Higgs was stopped 0.85 m
> from him and slid past, either of them walked out freely from standing inside the other, and the terminal opened with the friend at 8 m, beside her and inside
> her (four of four). The Recycle page showed Fragile with her load. The way into the private room and the room itself showed plain Sam, nothing doubled.
> Not seen yet: a delivery, the pages Claim Materials, Share Locker and Fabricate, and the Xbox app's build. Result: partly passed.

> **2026-12-16, live, two copies on one PC, Episode 3 save (Lake Knot terminal), group play.** Both games had `my_character`
> fragile; the first had the self view on (the default), the second off. The first game's log: `SELFVIEW mesh controller
> checked`, the body made in 129 ms with collision off (`physics instances 0, collision flag 0`), latched over 10 frames and
> fitted, then `SELFVIEW showing fragile in place of Sam (show 1, fitted)`; its stats lines read the porter's part-0 word as
> `0x8000000000000000` (our bit alone), the pose published every tick (`published` rising by about 80 a second), `throw calm,
> trips 0` while Sam stood, walked for 5 s and ran for 6 s. Its own screen showed Fragile (her hair and studded jacket) with
> Sam's backpack and pouches where Sam stood, not Sam. The mod's lab request for the private room state (`privateroom 1`,
> not a real entry) took the body away and cleared the bit first: `SELFVIEW Sam shown again: the private room`, part-0 word
> `0x0`. In a second run with `others_gear` on (as the launcher writes it), the second game drew the first player as Fragile
> through the other players' path (`CHARACTER ... shown 1`, poses fitted and published), unchanged by the self view. Not
> seen yet: a real private room entry, a cutscene, a load, the clothes change and the bike; a third run stopped at Steam's
> "not logged in" message on the lab copies. Result: partly passed.

> **2026-12-16, live, the merged v0.4.1 build (stages 7, 8 and 9 together), two copies on one PC, Episode 3 save (Lake Knot
> terminal), `others_gear` on as the launcher writes it; five runs.** The first game (Fragile, self view on) entered the
> private room from the terminal for real, twice: `SELFVIEW Sam shown again: a cutscene` as the elevator cutscene began,
> then `body not shown: the private room (taken away)` and `a load (taken away)`, the stats reading `clothes busy` in the
> load. Its own screen showed plain Sam in the elevator cutscene and in the room. Back outside (the lab's room exit), Sam
> was shown for the hold, then Fragile again (`SELFVIEW showing fragile in place of Sam (show 2, fitted)`, part-0 word
> `0x8000000000000000`). On a spawned bike the screen showed Fragile mounting, riding and getting off (`RIDE local kind=1`,
> then `kind=0`); walking and running showed Fragile wearing Sam's backpack and pouches. Every stats line of every run read
> `trips 0`. The second game drew the first player as Fragile with gear (`CHARACTER ... shown 1`), unchanged by the self
> view. With Sam's back to a pillar the camera went inside the body and the player looked out through Fragile's head;
> fixed the same day (the body goes under the ground while the camera is within 0.5 m, counted as `camera inside` in the
> stats) and seen again at the same spot with no head drawn. The clothes change was seen only inside the room's load,
> where the load already keeps Sam plain; a clothes change outside a load was not seen. Result: passed.

> **2026-12-16, live, two copies on one PC, Episode 3 save, `others_gear`, `others_carry` as the launcher writes them; own gear on the self body.** The first
> game (Fragile, self view on): `CHARGEAR own gear: the self body wears this porter's gear`, four copies made (head, cuff, boots helper, backpack) and
> `GEARFIT` read them at 0 to 12 mm from where this porter's own pieces stand, six cases on the backpack copy (`STACK ... 6 cases`), four of the porter's
> own pieces hidden (the game shows them again every tick: `again` rose by about 30 a log line, so they are hidden again each tick). Its own screen showed
> Fragile (hair, jacket) with the backpack, cargo and the arm devices on her, no second backpack, from behind and from the side. A clothes change outside a
> room (the lab wrote suit, cap and streaming variant bytes into the running porter) gave `SELFVIEW Sam shown again: the game is changing Sam's clothes`,
> `body not shown ... (kept)`, `showing fragile ... (show 2, fitted)`, the copies off (0 hidden) and made again; no crash record. Not seen: running, the bike,
> a real terminal or cargo-menu outfit change; one picture after the change showed the backpack copy standing off her back although the joint offsets read
> 12 mm (unexplained), and the BB pod was not drawn on the self body. The camera against a wall went inside the body several times (the existing rule);
> in that state the gamepad stick did not move the porter after a keyboard key had been used. Result: partly passed.

> **2026-12-16, live, round 2, two copies on one PC, Episode 3 save, `others_gear`, `others_carry`, `character_gear`, Fragile self view; pod, walking, bike, clothes change.**
> The BB pod and baby (helper `HLP_Bbp`, two entities) were hidden on the first copy's porter (read from the process) and shown on the second's: they follow Sam's pod
> part, which the self view's mask hides, so the plan left them out. With `podFollowsMask` the self body has six copies (the two pod entities too), `GEARFIT` reads
> both at 0 mm, and a picture from the front shows the orange pod on her chest. Walking, running (shift) and the bike (debug menu bike, got on at the left door,
> `RIDE local kind=1`, ridden about 5 s, got off, `kind=0`) were photographed from behind or the side: the character, the pack with its cases and the pod stayed
> on her; on the bike the pack stood on her back. Hiding again: about 2 to 11 us a tick over 2,800 ticks (worst tick about 1.3 ms), the game shows the pieces
> again each tick (about two per tick), so the cost is kept. Clothes change in the field (suit, cap, variant bytes written into the porter): the same log lines as
> round 1, three changes in round 2 (two on the earlier build without the pod fix); pictures one second apart showed Sam in the new outfit, then Fragile with the pack on her back; the pack stood off her back in
> the pictures of the later changes and a side view ten seconds after one (the pack touched her back); a picture about three seconds after the first change of this round (first build) did show it beside her torso again, so it is a short window after a change, and
> its cause is unknown (a body not yet posed while the copies are placed is the guess, not checked). The bike hint on the screen and a tutorial pop-up swallowed
> a key press once each. Not seen: a real terminal outfit change; the other copy's picture of this character. Result: passed, with that one picture open.

> **2026-12-17, live, two copies on one PC, Episode 3 save, `others_gear`, `others_carry`, `character_gear`, Fragile self view; the pack beside her
> after a clothes change.** On the v0.4.2 build each field clothes change (the variant byte written into the porter) logged `GEAR player
> ... removed 6 pieces` as the body was hidden, the body stood in again 1.5 s later, and the copies were made again only 3 to 4 s after that
> (`plan: 6 pieces`, `6 pieces on the body`); the camera inside the body did the same each time (13 removals in the run). Meanwhile the porter's own
> pack drew on his hidden skeleton: a picture in that window shows the pack off her back and no pod, one after it the pack and pod on her. After the
> load the body also stood in before its copies existed. With the fix (two runs): no removal in either run over four clothes
> changes and 25 and 31 camera-inside episodes; at each change the body stood in again with its 6 copies the same tick (`6 of the porter's own pieces
> hidden (6 copies ...)`), the cases on the pack back 0.2 s later; after the load `CHARGEAR own gear: the self body waited 5067 ms` (5033 ms) for its
> copies before it stood in. A side picture shows the pack and pod on her back. Each run held the copies from deploy to shutdown, with the deployed
> build's hash checked before and after. Not seen: a picture taken right at a change with the camera clear of walls (the pictures of the fixed runs
> were against a wall or with the camera inside the body); a real terminal outfit change. Result: passed.

> **2026-12-21, live, two copies on one PC, Episode 3 save, Fragile and Deadman with cargo, both running at 54 to 66 frames a second:
> movements counted from memory (`dskit smoke smooth`).** Two testers' videos showed the own character jerking beside a smooth second
> backpack. With the bodies moved by the tick alone (a build with `MOD_LIVE_BODIES_TICK_ONLY` defined), a second: the own character 15.0 and
> 15.4 movements beside 63.0 and 56.2 frames, its backpack and cases 15 to 16, the other player's character 16.2 and 15.8, and Sam's own
> backpack left unhidden in 50 % and 47 % of the frames: all four checks failed. With the bodies moved in every frame: own character
> 60.0 of 60.0 and 54.8 of 54.8, the other player's 60.0 and 54.8, backpacks and cases in every frame, Sam's own backpack hidden again in
> every frame: passed (three runs). The whole character, not only its place: the pose (a hash of its joint matrices) changed 18.5 and
> 27.5 times a second before, 96 and 67 after (at 84 and 66 frames a second, standing on open ground at Lake Knot).
> The other players drawn as plain Sam had the same fault: 16 movements a second at 58 and at 97 frames a second, 17 to 19 m away. With
> their mover target set in every frame and the body updated in every frame: 93.3 of 93.3. Videos of all of it, before and after, were
> recorded from the game windows for the owner. Not seen: a carried player (still moved by the tick), the Xbox and Epic copies, two PCs.
>
> **2026-12-22, the smooth smoke with the other player as plain Sam (s0 Fragile, s1 Sam, both with cargo).** Both copies load the save at
> one spot on a walkway, where the camera can face a railing and a run stops: the smoke now takes both to open ground at Lake Knot,
> 3 m apart. Passed: the plain Sam on the other screen, his backpack and his cases in every frame (backpack 0.99 to 1.23 m from his
> body). The same run on a build with the bodies moved by the tick alone: 16 movements a second beside 83 frames. One run failed with
> the backpack mostly 0.39 m from the body: that Sam had stumbled under his load, his own backpack 0.43 m from him in his own game too,
> so the smoke now takes another sample when a Sam falls (`fell or stumbled`).

> **2026-12-21, live, two copies on one PC, Lake Knot, a truck from the debug menu: players in a vehicle.** Fragile drove in circles at
> about 11 m/s with plain Sam as her passenger. Before (bodies placed in the tick): in her game Sam was 5 to 7 m behind the truck, in his
> the driver 1.8 to 2 m in front of her seat, both moving 16 times a second. After (`mod/rideseat.h`): both moving in every frame; the
> passenger in the driver's game 7 to 8 cm from the true cab seat (median, read from memory against the truck's own axes), no frame over
> 0.5 m in 12 s; the driver as plain Sam in the passenger's game 12 cm (median) with the lead along the truck's velocity, 21 cm without.
> A first build matched the passenger's seat afresh from each sample and put him on the third roof row for seconds on curves; found in a
> video and confirmed by three independent reviews of the change, fixed by the height test and the seat kept for the ride (rideseat
> mutants ANY_HEIGHT, NO_LOCK). The reviews also found the driver check at 6 m instead of its stated limit, a vehicle's path kept across
> teleports, one torn read dropping a seat, no Photo Mode or world-change guard, and a Sam rider's cases skipped in the tick: all fixed.
> Videos of the driver's screen, before and after, were recorded for the owner. Not seen: the bike, three or more riders on one truck,
> the passenger's own screen on video, the Xbox and Epic copies, two PCs. Seen and not from this change: in the passenger's game the copy
> of the driver's truck is put back on course with jumps of 8 to 14 m (follower teleports), and the driver with it.

> **2026-12-21, live, two copies on one PC, Episode 3 save, Lake Knot: a player drawn as a character slid away standing still.** The
> lab's videos kept losing the player who played Deadman or Fragile: standing still on open ground, that porter slid 28 m in 16 s (the
> public build too); the plain-Sam player never moved. Same build and script with `character_gear` off: 0 m, so the own gear's copies on the
> character pushed their own porter. With every piece worn on the self body switched to not solid (`chargear::SelfUnsolid`): 13 pieces
> switched, none unread, 0 m in 20 s with `character_gear` on. One run each; not seen: the Xbox copy (its switch is the passenger's).

### Story fact mirror reads

**2026-12-11, live, two copies on a group server.** With `story_facts_apply` off, the warm group probe
read the Global FactDatabase maps. The maps exposed 1,785 boolean entries and 208 integer entries,
matching 60 of the 158 allow-listed facts. The loaded sequence networks matched zero. Both copies
passed isolation checks, shut down without fault records, and left the original save hashes unchanged.
Order context, delivery of a changed fact to other games and native setters remain unverified.

**2026-12-13, live, two copies on one PC, Episode 3 save, `story_facts_apply` on in the guest.** Twice, once with every other
co-op feature on: an allow-listed fact that neither game had loaded was raised in one game, went through the server, was raised
once in the other game and still read 1 there a minute later. A fact outside the list was refused. No story step was played
with the mirror on.

**2026-12-16, live, two copies on one PC, Episode 3 save, the writes on in the guest, two runs.** In each run a fact the
game keeps in its save, raised in the host's game, was set once in the guest's game with the game's own setter and still
read 1 there a minute later. The guest then made a checkpoint and started again from it with the writes switched off: it
reached the world, read the fact 1 from the saved game and set nothing. Neither game left a fault record, both copies
passed isolation checks and the original saves matched. The writes are on by default since this run. An order step
played with the mirror on and three games remain to be checked.

### Story cutscenes started together

**2026-12-10, live, Order 16 with default settings.** Two copies on one PC used the server rule `players` and the
local skip setting `each`. At Port Knot City's distribution centre, the host entered the trigger for the arrival
cutscene (`cs02_s03300`, mission 130). The guest waited outside the trigger. The host sent a plan, the guest started
the scene through its play fact, and both games identified the same sequence. The guest restored the play fact after
the scene began. Both games set the completion and catcher spawn facts. Both copies passed their isolation checks and
the save hashes matched after the run.

**2026-12-10, live, Order 16 with server rule `all`.** Three copies on one PC began with Order 15 complete and
mission 130 inactive. The nearby guest, 27 m from the host, started the scene through its play fact. The other guest,
about 2 km away, moved into range once before starting it. All three games identified the same sequence and set the
cutscene completion and catcher spawn facts. The nearby guest's own trigger stayed unset. Holding F10 skipped in one
game. A guest's single vote left the scene playing.

**2026-12-10, live, Order 1 with server rule `all`.** Two copies entered the hand-in chain. The first game sent a plan
for `cs00_s00300`. The guest was loading for the plan's 30 s window and then began the scene independently.
The follow exclusions and what happens when a leader ends the scene before a follower can start remain unverified.

<a id="shared-story-cases"></a>
### Shared story cases

**2026-12-01, reported live fault in the former row-write implementation.** Order 5 (mission 60, six cases,
terminal **Min 6**) had three rows marked delivered from another player's hand-in and three cases carried.
The terminal showed **Completion Impossible 3/6**, took a partial delivery and left the order under way with
all six rows delivered and no carried cases. Order 1's minimum of one case concealed this fault. A separate
reported terminal check counted two carried cases plus one lying 4.3 m from the porter as **3/6**. The design
now delivers friends' shares as actual cases at the destination, with no story row writes. The earlier live
records below describe the former implementation; they do not verify destination arrivals.

**2026-12-01, live destination arrivals (build of commit 006f7899).** Two and three real games on one server, one PC,
orders 1 (four cases, minimum one) and 5 (six cases, minimum six). Two games: the first player handed in a partial
share; the second player's carried cases stayed and the friend's units appeared lying at that game's own terminal, not
before the porter was there; the second player finished with carried plus lying cases; the first player, carrying
nothing, finished from the other cases lying at the terminal. Three games: two players handed in partials, the third
finished, then the other two finished carrying nothing. On order 5 the middle player's hand-in also took the first
player's cases lying there, and all three still finished. Every game closed order 5 with result 4 and its own cutscenes,
and no friend's hand-in completed an order or changed a receiver's rows. No crash and no fault line. The players' splits
were set up by the test, and the porters were placed near the terminal rather than walking there. The first order 5
attempt stopped at a 2 m limit in the test for lying cases; the limit is now 5 m. Unknown: other orders, several
destinations, a real network, a holder who disconnects, a late joiner, an older save loaded, and the early finish and idle
player with this design.

**2026-12-01, live finish styles (one PC).** `story_finish=together`, order 5, rerun with fcec67a1 and 45f5f3a8: passed with two games
(plain, and with `story_last_case=always`) and with three (one, then two of three there: nothing appears; all three: everything;
a 1.2 km walk away and back changes nothing; each player finishes their own order). `story_early_finish=ask`, order 1, two games: the early
confirm was held back with nothing handed in, the other player saw the question (picture), held F10, and the second confirm finished
the order with its story; the other kept the order and finished it. Nobody answering: nothing was finished, a partial delivery
passed, and after the other player left the asker finished alone. `all`, two games: held back twice, partials passed and the order completed
with the friend's arrived cases. `allow`: the early confirm passed and no question line appeared. Early finish and idle player passed with
three games (order 1). `story_finish=host`, one real game and a hand-written launcher session file (743e573f): after order 1's hand-in, its
death scene and the private room the mod named an autosave covering order 10; that file, loaded in a fresh game, had order 1 finished and
order 2 under way. The launchers were not part of that run. Unknown: the launcher to launcher transfer, staging and the offer at the next
start with a second account; other orders; a controller; a real network; the caption in other menus. Rerun the same
day on 4c47b781: `ask` and `all` passed with two and with three games (order 1); the asker's line shows as a caption in the terminal,
dimmed by the menu (picture), and everyone finished.

**2026-12-01, the launcher's shared story and play style, two PCs with two Steam accounts (86fca065).** Both launcher windows, the host's
game started by its launcher (a test copy), the server on loopback and reached through a private tunnel. The host's newest save reached
the group server; the joiner's launcher showed the style line on the rules screen, took the save for the other account and kept the 17
earlier saves in their own playthrough, unchanged. That save loaded in the joiner's game: all 722 mission rows equal the host's own load
of it (order 5 finished, order 6 available). A second join kept the joiner's own save. With `story_start=host_first` a newer host save
replaced nothing; with `host_always` it was taken, the old saves went to the history and Undo put both back unchanged. `play_style`
reached the server and the joiner's game configuration (`together`, `all`, `all`), the joiner's saved choices stayed, and turning it off
took it back. Unknown: the Steam start and the installed build, LAN, VPN or internet routes, the host's save after real play, both players
in the world with a style, and which save the game's Continue picks when there are several.

**2026-12-01, the installed player build on two PCs (v0.2.4-test.6, dd92919c).** Installed and removed with the setup verbs on both PCs,
started through Steam from the launchers, joined over Tailscale by invite (an invite of Tailscale routes only; the launcher's own invite
went over the LAN). The joiner's launcher showed the style line and took the host's save, and its playthrough had the host's name.
`auto_continue` was added to both configurations by the test; with two saves the game's Continue loaded the newer one. All 722 mission
rows were equal. In a second run from an Episode 3 save both porters stood in the world: each game drew the other's body and name tag,
round trip 2 to 39 ms, no fault line while in the world. The host's save was sent again while playing and after the exit, a second join
kept the joiner's save, and the note that the host is further ahead appeared. Data folders and ordinary saves were as before afterwards.
Found: the game faulted as it closed in 4 of 5 exits (window close), both players had the same colour, the joiner's account kept a placeholder name,
and the invite listed the host's WSL adapter first. Unknown: play with a style in effect, the Setup window, internet routes, exits from the
game's own menu.

The closing fault was fixed and checked on one of the PCs with the installed v0.2.4-test.7: 5 of 5 exits by window close were clean (two from the
world, two from the title, one from the private room; exit code 0, no crash record, no Windows error event).

**2026-11-30, a tester's crash in the two-player link (v0.2.3, host), explained 2026-12-01.** The host's game faulted 20 ms after the mod
took the resident double for the partner, at the moment the scene that leaves the private room before Order No. 4 ended. The crash
dump has that double on the faulting worker's stack and on no other thread. The stand-in now waits for 100 ticks of settled play after an
event, as a body does (fake-world test and mutant). The
executed address is inside the cargo display handler (0x2747a90) that the mod's own bodies skip; the borrowed double ran it
unguarded (live 2026-12-01: about 20,000 times in 3 minutes). It is now named to that guard before it wakes until it is given
back (game-free test and four mutants). Live 2026-12-01, two copies: without either fix three exits from that room (scenes
watched and skipped, the guest with the tester's load) did not crash; with the first fix five exits were clean, with no double
taken after the event and the partner's body made 6 to 7 s later; with both, the double drawn as the partner skipped the
handler (90,117 times on one copy in about 12 minutes), one exit with it and one with a made body were clean. Unknown: the
exact race, why the tester hit it, and a frame of the room's scenes with the guard on.

**Boss-trap jobs, 2026-12-01.** The `bosstraps` property of `test_jobs_world.py` fails now and then, with no fight at the trap or
none for the first player: 4 of 12 runs of v0.2.3 and 5 of 12 of this version, on one idle machine, with the same two
messages. Cause not found; not checked in the game.

**Photo Mode, 2026-12-01.** Opening it removed the other players' bodies (the porter is unreadable in its menu); they stay
(fake-world test `death_photo_group`). Not run in the game.

**2026-12-01, live hand-in gate (lab verbs only, one real game, order 1, commit fcec67a1).** At the delivery page the reader gave
the order, the choice and the four included units exactly as the page showed. A held-back confirm (keyboard, mouse, and one
6 s hold, which gave one verdict) returned to the terminal's menu with the order under way, four cases carried and no row
delivered; the page opened again each time; with the block off the same confirm completed the order (rows delivered, result
4, Results screens). No failed check, no crash. Unknown: a partial delivery with the block on, a controller, several orders
in one batch, a save load while the page is open, other terminals.

**2026-12-01, live group meeting (`story_finish=together`, order 5, two real games).** With one player away nothing appeared at the
other's terminal, also with `story_last_case=always`; when both were there every game had all six, the friends' carried cases
staying on their backs, and the waiting and meeting notices appeared (their words not read). **Failed:** a 1.2 km move showed a
loading screen, which cleared the meeting and the waiting cases went; fixed in fcec67a1, not yet rerun. A player who left:
the other finished alone after the 120 s lease. Early finish and idle player with destination arrivals passed on order 1 with two games.

**2026-12-01, live choices on order 5 (two real games, one PC).** With commit 006f7899: `story_last_case=always` (the player
at the terminal got the three missing cases while the other carried them and finished alone; the other's carried copies
went, all six arrived at that game's own terminal, and it finished carrying nothing); `story_delivered_cargo=keep` (both
carried all six; after one finished, the other kept all six, none doubled, and finished) and `remove` (the six carried
copies went, then arrived at the terminal); host rule `story_cases=off` with the players' own setting on (no feature line,
nothing held, removed or made, both finished); the host rule changed off, on, off during play (holds began after on; after
off every game had all six cases, none twice, and no new line). First attempts of always and remove stopped on a test
fault: a finished order shows no unit rows. `story_take_cases=share`: **failed first** (the second taker kept all six: the
terminal loads the cases on the porter while the row still reads available, so they counted as carried before), and passed
with commit 8008b895: the first taker kept six, the second ended with none, each unit carried once, still so after the
take-over wait; the log shows that a notice appeared, its words were not read. Unknown: these choices with three games or
on other orders, two players taking the order within the same seconds, and a holder leaving after a shared take.

**2026-12-01, game-free destination arrivals.** Planner, story configuration, standard group-order and event-reader
checks passed. The real event-server simulator passed with two and three games, including the Min-all six-case
fault, distant and gated recipients, stored partial records, journal reload, loss, final-send retry and a receiver
that sees only the unit event. All 43 planner mutants and 25 matching server/simulator mutants were killed;
24 story policy/take mutants and five configuration mutants were killed. Launcher option-text and owner-rule
checks passed with their 19 mutants. The Windows replay translation unit compiled. Journal format 3 reads formats
1 and 2 and retains arrivals through loads; story unit row writes and delivery cleanup are removed. Unknown:
destination arrivals and the terminal's full story sequence in real games. No game clients were run.

**2026-11-30, game-free.** `make -C mod storycases-test storycases-config-test` and
`make -C world storycases-test` passed. The planner tests cover main/sub scope, the final open row, carried copies,
lease expiry, loss, put-down, recovery at a destination, gated/event looks, reordered reads, server epochs,
rollback and persistence before removal. The real event-server simulation ran two and three games at three
deterministic seeds, with lost and reordered requests and reads, duplicate carrying and deliveries, holder
disconnect, older saves and server restart. It checked holders or persisted recovery for absent cases, then
independent completion after recovery. Twelve planner mutants, three server mutants and the config mutant were
killed. The existing group-order and event-reader tests passed. The native fake mod linked, the Windows runtime
translation unit compiled, and both proxy variants rebuilt. Unknown: the complete feature in real games,
including the terminal's final story sequence; no game clients were run.

**2026-11-30, two real games on one PC, order 1 (four cases), from cases lying in the world:** passed. Each
player picked up a different case; it stayed with that player and left the other game's world. The first player handed
in three; the other player's two carried duplicates were removed. The first player did not get the fourth case while
the other carried it. The other player handed it in and the order completed with its cutscenes; the first player then
got a copy, handed it in at the terminal, and the order completed with its cutscenes and order 2 started. No crash.
The same run split order 2, which has one case, and told one player to wait. Orders of one case are excluded since
then (33 planner mutants killed); a second run of the same steps passed and neither game shared order 2.

**2026-11-30, three real games on one PC, order 1 (four cases):** passed once, after two failed runs stopped at a tutorial box
that the test did not expect and one run that found a fault: a case whose holder lost a duplicate was recreated at once in
another game although a third player still carried their. The other games now wait 15 s (35 planner mutants killed). In the
passing run the first player handed in two cases and the second one, all three games counted three, the first two waited
for the third player's case, the third completed the order, and then the other two each got a last case and completed it,
all with their cutscenes and order 2 under way. The cases were divided by a test command, not by picking them up. No crash.

**2026-11-30, early finish and idle player, order 1, cases divided by a test command:** passed with two and with three
games. Early: one player completed the order first with a single case while the others carried theirs; the others kept
every case, only that unit was delivered in their games, and each then completed the order. With two games the first
player's own recreated case lay beside the terminal, which took it too; the other game agreed. Idle: the waiting players
had no copy for 40 s and said they waited; after the holder's game was closed they had one within 122 to 130 s, and each
completed the order. One three-player idle run stopped at a test fault after the first of the two completions; its rerun
passed. No crash.

**2026-11-30, host rule, two games, order 1 from cases lying in the world:** passed with the server rule `story_cases=on` and
`share_story_cases` absent from both players' configurations: pick-up holds, partial hand-in, both completions with their
cutscenes. Unknown: `story_cases=off`, changing a rule during play, three players picking cases up, a real network disconnect, a late join, orders other than
order 1, and the settings `story_last_case=always` and `story_delivered_cargo=keep` in a real game.

<a id="shared-lockers-through-the-server"></a>
### Shared lockers through the server (the game's own mission calls; policy `lockers`)

Static research (2026-11-20, `mod/game_offsets.md` "Shared lockers through the server"): the game's shared locker is its *share box* (slot 20 `Public` of a facility's carrier); a case left there becomes an online mission (`addMissions`, mt LostObject, `sid` the facility), counted items a Supply mission; a mission another game is handed with a `sid` is put in that facility's shared locker by the game itself, up to 100; a take is a `setMissionProgress` (high for the shapes and the routines, medium for which menu action reaches them). Built and tested without a game (2026-11-20, [Shared lockers](reference/server-api.md#shared-lockers)): `coop-world` keeps what each player leaves in a facility's shared locker and hands it to the other players whose games ask for that place (never their own, never one taken, at most the game's caps per place), the first taker has it and every later one gets 409, its depositor's game reads what became of it, they get a like for each player's take (and the taker's game's own likes only beyond that), only they delete it; the rule `lockers` (on in friends and public, off in solo), bans and `remove-player` apply; kept 30 days, the world file keeps them; eleven mutants. The mod adds nothing: a signed-in game (`online_server`, on in group play) makes these calls itself. First live run (2026-11-21): a deposit is kept and the game's arrival `findMissions` names the facility, but the game launched first on a PC was signed out by the second game's Steam ticket and sent no mission call again (the mod now puts it back, [A private online server](reference/features/strand-server-client.md)); not yet seen: a game handed a deposit, the menu deposit, a take, what the depositor's game shows, and what a supply's items carry.

> **2026-11-22, live (reported check).** A case put through the game's own Share Locker menu at Lake Knot (facility 226, area 22123) was one `addMissions` item: `mt` `LostObject`, `omt` `Private`, `qid` and `sid` both the facility's construction id, `aid` its area, `eid` -1, and one case in `b` (its count in `a`, no `am`). The server kept it, and a `findMissions` from another player's game at that place handed it out. The game asks `findMissions` for a place when its porter arrives there, then on its own timer of about 1200 s of game time; a deposit made after another player's ask reaches that game only at its next ask. Result: the menu deposit and the find passed. Unknown: whether a handed-back case shows in the other game's locker, which state a take sends, what the depositor's game does with `getOrderedMissions`, and what a supply's counted items carry. Replayed game-free by `world/lockers_test.cpp` (`liveDeposits`).

<a id="deliveries-made-together-in-group-play"></a>
### Remote delivery through the terminal chain

**2026-12-11, live, two copies on one PC.** At Port Knot City, the host started the lab delivery
for Order 14 (native record 120) with all four unit rows open and all four pieces present.
The terminal chain ended with the game's order recorded as completed. No mission cargo records
remained, all six save-gate counts read zero, and the server marked all four pieces delivered.
Both copies passed their isolation checks, produced no fault records and left the original save
hashes unchanged. Autosave after delivery and other orders remain unverified.

**2026-12-12, live, two copies on one PC.** One Order 14 run wrote a new automatic checkpoint after
completion, with the save job clear and all six save-gate counts at zero. The ledger recreated
two delivered cases after the order had ended. A second run with a fresh order check before
case creation ended with no mission cargo records and all four ledger units delivered. Its
60-second watch recorded no new checkpoint. Both runs passed fault and isolation checks and
left the original save hashes unchanged.

**2026-12-12, live, two copies on one PC.** The Order 14 terminal chain completed with all four
ledger units marked delivered, no remaining mission cargo and all six save-gate counts at zero.
During a 150-second watch the game wrote a new automatic checkpoint. After the save job cleared,
the order remained complete, its cargo records were absent and all six lists were empty. Both
copies passed isolation and fault checks, and the original save hashes matched.

### Deliveries made together in group play (`group_together`; policy `together`; `…/coop/together`)

Built and tested without a game; not run live (2026-11-21; [Deliveries made together in group play](reference/features/deliveries-together.md), [Deliveries made together](reference/server-api.md#cargo-vehicles-hand-overs-and-deliveries), `mod/game_offsets.md` "Deliveries made together"): a standard order (premium or not) this porter completes with other players shown within 30 m of them in the last minute is said to the server with their relay ids; the server credits only those its relay's own places put near the terminal or the porter in the last minute, never the porter, once per delivery, with likes from the porter in each helper's like history (type `together`); credits kept a week in the world file; each game tells its own credits once in the info log, the porter who was credited. Rule `together` on in the friends and public presets, off in solo; the launcher writes `group_together` in group play with the notice token. Game-free tests: 10 server mutants, 8 decision mutants, a config mutant, a launcher mutant, and a fake-world test through the real `coop-world` with a mutant build. Unknown until a live run: the record's reads for a hand-in at a terminal, and what the helper's game does with the like-history entry. Not built: a grade, the helper's own order stats

<a id="shared-delivery-board-in-group-play"></a>
### Shared delivery board in group play (`group_board`; policy `board`; `…/coop/board`)

Built and tested without a game (2026-11-21; [Delivery board in group play](reference/features/delivery-board.md), [Delivery board](reference/server-api.md#chat-map-pins-travel-board-colours-and-statistics)); not run live. Each game reads its own active orders (number, destination terminal ID and area, cargo count, volume classes S/M/L/LL/Human, premium flag) from the mission table the order code already reads, and posts a changed summary at most every 10 s; the server keeps the latest per player in memory (60 s without a GET or POST removes it), and P then Next page shows the others' orders. Fake world (`test_board.py`, a base-path mutant build), 4 server mutants, 3 mod mutants, a config mutant. Unknown: a premium order's predicted grade (shown as unknown), localized facility names. Not written by the launcher yet

<a id="strand-contracts-on-the-server"></a>
### Strand contracts on the server (the game's `setStrand` and `getRelationships`; policy `contracts`)

Static research (2026-11-21, `mod/game_offsets.md` "Strand contracts"): the pinned build names both calls and their bodies (`setStrand` `{"add":[ids],"del":[ids]}`, `getRelationships` `{"uid"}` answered `{"strand":[{"uid","t"}],"history":[...]}`); one function of its strand manager sends `setStrand` from entries flagged to add or cancel and asks `getRelationships` on a timer, at most 30 contracts (medium: the menu action that reaches it was not traced). Built and tested without a game (2026-11-21, [Strand contracts](reference/server-api.md#strand-contracts)): `coop-world` keeps each player's contracts (players of this world only, never themselves, at most 30) in the world file, answers them with the players they met (likes given or received), and puts the contracted builders first in what their game is handed: structures and signs (before what it was handed there before), shared-locker cases and lost cargo; the players a game names in `findQpidObjects` `u` count too. Nobody reads another's; `remove-player` takes them away; `off` keeps them and changes no answer; the launcher's API reads them (`GET …/coop/contracts`, no window yet). Twelve mutants and a socket test. Not run with a game: that the game's menu sends `setStrand` to the server, the id form, when it asks `getRelationships`, and what it puts in `u` and `targetIds`.

<a id="other-players-on-the-games-map"></a>
### Other players on the game's map (`player_map`; policy `map`; `…/coop/map`)

**Live (2026-11-19, two games on the checkout's server):** the partner listed under their name on the game's map, a ring of 16 test icons drawn with their names, Enter on one harmless, no fault, saves unchanged. The nearest 128 on the same map and the longer waits for a crowd are tested without a game, not yet with a crowd. Off under the public preset, so on the VPS until its owner turns it on

<a id="map-markers-shared-in-group-play"></a>
### Map markers shared in group play (`group_markers`; policy `map`; `…/coop/pins`)

Built and tested without a game (2026-11-20); not run live. The pins a player puts on their map (the game's user markers, read only, never the partner path's own) are said whole to the server when they change and every 20 s; the others' are drawn on each map as icons of the map's "Custom Marker" kind labelled "Ann's marker", nearest players first, that map only; no marker or save record is made. Tests: 11 mod mutants, a config mutant, 10 server mutants, two fake-world games through the real server (a mutant build fails it). Not done: the pins in the world's HUD, route lines, enemies one player tags shown to others; the launcher does not turn it on yet.

<a id="server-page-in-the-game"></a>
### Server page in the game (`server_info`; `online` in `GET …/coop/policy`)

**Live (2026-11-19, two games on the checkout's server):** P opens the game's common dialogue with the server's name, the two players online, who is near and the rules on pages. Linked servers' players are not counted. The published server does not report `online` until it is updated

<a id="player-statistics-and-leaderboards"></a>
### Player statistics and leaderboards (`player_stats`, on in the launcher's group play; policy `stats`; `…/coop/stats`)

Built and tested without a game (2026-11-21). `coop-world` counts per player what it accepts: orders taken and deliveries together, units handed in, structures uploaded and raised to levels 1-3, likes given and received, road materials, cargo set down and taken, MULEs downed, and (player keys only) distance walked and driven and time played from the relay's presence samples; saved with the world file, bounded (fixed counters, at most 256 replay markers a player), no positions or keys kept. P shows a "Players" page per statistic (top five and the player's own line with rank), or only their own totals under `stats=own` (the solo and public presets). Server, broadcast-client and mod layout tests with mutants; the fake game reads the pages from a fake server. Unknown: whether the travel totals match what the porter did (the presence flags for vehicles and private rooms were never checked against these totals), and how many lines the game's dialogue shows before it cuts a page.

<a id="in-game-keys-page-and-test-mode-switches"></a>
### In-game keys page and test-mode switches (`help_page`; F3 with `test_mode`)

**Live (2026-11-19, one real game):** hold F1: the session's co-op keys on the game's common telop. F3: the game's common dialogue with stamina, blood and the porter's battery, every button and Esc, each switch checked against the real value. That run also showed that v0.1.0-alpha.1 kept neither blood nor stamina full (it wrote copies the game overwrites); now it does. A vehicle's battery is not known yet

## Two-player link and foundations

The two-player link was retired on 2026-12-07; its records here are kept as history. Tools and tests that these entries name
(`coop-partner`, `partner-test`, `wire-test`, `link-test`, `timing-test`, `environment-udp-test`) were removed with it.

<a id="disposable-test-copies-with-their-own-saves"></a>
### Disposable test copies with their own saves

Profile, settings and gameplay checkpoints written only inside each copy; real saves byte-identical after every run.

<a id="two-copies-at-once-under-one-steam-account"></a>
### Two copies at once under one Steam account

The game's single-instance mutex is made per-copy; both reach gameplay and take input.

<a id="read-the-local-players-pose"></a>
### Read the local player's pose

Position (3 x float64) and rotation (3x3 float32) through the game's own local-player path; stable at rest, consistent while walking.

<a id="exchange-poses-between-two-copies"></a>
### Exchange poses between two copies

Over loopback: median error 5 mm, all compared samples within 0.5 m and 10 degrees after excluding samples next to height-change snaps (`mod/analyse_presence.py --snap-window 2`).

<a id="modded-copies-stay-off-the-publishers-service"></a>
### Modded copies stay off the publisher's service

The game's config and online-server connections are refused; it switches to its own offline mode. A private server on loopback or a listed partner address is reachable (`online_server`, below).

<a id="the-partners-own-body"></a>
### The partner's own body (`own` mode, 2026-11-08)

The mod makes a second Sam with the game's entity creator and dresses it with the game's own in-place art-parts swap (the call the porter's streaming control makes on the resident double), after waiting until the game has dressed the porter. Close-ups over 8 frames: a clean porter-suit Sam; the earlier apply-a-second-outfit dress showed two outfits overlapping. Two copies in own mode: each body within 5 mm of the other porter, visible 100 % of the time, no hang. `peer` (borrow the resident double) stays the default mode.

<a id="the-partner-shown-without-commands"></a>
### The partner shown without commands (2026-11-08)

`partner: "own"` starts own mode with no test command; the launcher now writes it with the game-thread hook and `partner_gear` (it wrote network-only `self_tick`, which drew nothing). Live, two copies configured that way: both made their body, drew the other porter, copied the gear and pinned the partner on the map (`partner_marker`); no fault recorded. A return to title and Continue made a new body with gear.

<a id="the-partners-gear"></a>
### Shot capture and relay

**2026-12-10, live, two copies on one PC.** On open ground, the host's rifle produced 15 captures and its socket accepted
15 matching datagrams. The guest received and replayed all 15 rounds with zero refusals. A repeat run confirmed that
the relay received and forwarded all 15 datagrams. Earlier field runs reported zero receipts with a 14 s guest wait.
The lab counters report every 30 s. Tracer alignment and damage filtering on a replay that hits a target remain open.

**2026-12-10, game-free, real loopback sockets.** The server forwarded the shot payload unchanged to every nearby
test client shown the sender. The same check passed on Linux and Windows. This covers the relay with test clients.

**2026-12-13, live, two copies on one PC, hits on a friend.** The guest stood 2.5 m in front of the host's muzzle and the host
fired an assault rifle at them. All 35 shots of the run were replayed in the guest's game. Five of them hit their Sam and were
dropped, and their blood read 1000 of 1000 before and after. The run's own verdict was a fail: it also asked for a destructible
part, which the porter does not have; the check now goes by their blood. Hostile mode was off.

### Held-item replication

**2026-12-10, live, two copies on one PC.** While the host changed what Sam held, the guest received the matching
held-item descriptors for an assault rifle, electrical and hematic grenades, coating spray and a ladder. The guest
also received the clear state. Prop rendering had `others_held_apply` off for this check.

### The partner's gear (opt-in, 2026-11-08)

`partner_gear` copies the porter's visible gear (backpack with its pouches, wrist cuff) onto the own body with the game's entity creator and attach call. Live, one copy and the stand-in: the backpack follows the body walking and running, hides with it, and a two-minute soak with park, return, removal and re-creation ran without a fault (crash recorder on). Two copies in `own` mode with gear on both passed `peer_free`. Each side sends what its porter shows (CARGO type 7) and the partner's body wears that set, and its outfit (art parts, CARGO type 8): live in two copies each body's parts then equalled the other porter's. Carried cargo is not drawn.

<a id="the-guest-starts-from-the-hosts-save"></a>
### The guest starts from the host's save (launcher, 2026-11-14)

The lobby offers the host's newest co-op checkpoint; the guest's Ready fetches it over the lobby socket, re-signs it for the guest's Steam account and makes it the guest's only co-op save (the earlier ones move to a backups folder). Live, two copies: the host on an Episode 3 save, the guest on Episode 1; after the install both loaded by themselves, both read episode 3, and each showed the partner within 5 mm of the other porter; the guest's Episode 1 saves were in its backups folder byte for byte. The two real launcher windows, driven with window messages: offer shown with the save's title, "Getting the host's save: 17 / 53 / 89 %", Ready, and the host's "Your friend is ready". Not tried: two Steam accounts (the re-signing equals an independent implementation byte for byte, and a save re-signed that way loads).

<a id="the-ordinary-saves-copied-into-co-op"></a>
### The ordinary saves copied into co-op (launcher, 2026-11-14)

Saves, "Copy my saves into co-op": checkpoints (and settings, when co-op has none) are copied, read only; co-op saves already there move to a backups folder. Game-free tests only.

<a id="setup-from-the-launcher"></a>
### Setup from the launcher (2026-11-14)

Started from the extracted package the launcher asks once and adds `avrt.dll` to the Steam game folder and the mod to the co-op data folder; About removes it again. Since 2026-11-17 it runs the same install logic as Setup (receipts, refuses another mod's `avrt.dll`). Game-free tests only.

<a id="setup-and-the-release-package"></a>
### Setup and the release package (2026-11-17)

`DeathStrandingCoop-Setup.exe` (payload checked against its SHA-256, `/extract`), a PowerShell window with every Steam library's install as a card, one state-driven button, Uninstall, shortcut, invite links and opt-in firewall rule; `status`/`install`/`uninstall` verbs with the standard exit codes; receipts beside every installed file. `tools/release.sh` builds the zip, the single-file Setup, checksums, `coop-mod.json`, VERSIONINFO and the publish notes, then checks them. Game-free tests and mutants (`launcher/install_test.cpp`, `dist/test_dist.py`, `tools/test_release.py`); the PowerShell parses in Windows PowerShell 5.1; on Windows the built Setup unpacks its verified payload and its verbs refuse a folder without `ds.exe`, another build and a missing `--yes` with the standard exit codes (`tools/test_setup_windows.ps1`). Not run on Windows yet: the window, the firewall step, a real install and uninstall. [installer.md](reference/installer.md)

<a id="different-episodes-are-told-in-the-game"></a>
### Different episodes are told in the game (with `notices`, 2026-11-14)

When the handshake finds the two games in different episodes, the info log says so once per connection ("... is in a different episode. Start from the same save to share the story."). Game-free tests; not yet seen live.

<a id="the-guest-catches-up-with-the-hosts-story"></a>
### The guest catches up with the host's story (opt-in `story_resync`, 2026-11-15)

When the guest presses the catch-up key (or, in `auto` mode, when the host's story has moved), the host's game is asked for a checkpoint, the file goes to the guest over the mod's link, is put in place re-signed for the guest's account and the guest's game is asked to load it as the pause menu does. Live, two copies, key mode, six runs of six after the fixes below: the host 150 m away, the guest's key, a 287 KB autosave written, fetched and loaded in about 2 s, the guest standing 1.4 m from where the host saved, the two seeing each other again. One copy: the game's save request writes an autosave within 45 s, its load call loads it, and a save file replaced under the running game does load (the question the design rested on). Found by the live runs and fixed: the news' size travelled in an event position, which the wire holds to 100 km (a test now sends every newer event type through the real core); the host offered the newest readable save, not the one just written; and the game leaves whatever was in its buffer after a size's terminator in the save header, which the parser refused in two saves of five (the launcher's join handoff used the same parser). Not run live: `auto` mode, and `share_story_orders` (the host's main and sub orders through the game's own mission requests, game-free tests only; what a main order's request sets off in the receiving game is unknown). (The two-player link's design document was removed with it.)

<a id="story-progress-in-the-handshake"></a>
### Story progress in the handshake

The episode is read from the game (read-only) and sent when the session starts (episode 1 in the test save); `progress_mismatch` warns (default) or refuses.

<a id="join-at-host"></a>
### Join at host (opt-in)

`join_at_host` with `join_move: "native"` moves a guest that is over 300 m away next to the host once per session with the game's own player teleport (the world map's fast-travel path). Live, one copy and the stand-in host 600 m away: moved, read back 1.6 m from the target, the game set Sam on the terrain there and he stayed; no fault.

<a id="what-the-partner-carries"></a>
### What the partner carries (opt-in)

`carry_visual` reads the porter's carried cargo read-only and sends a summary; the partner logs it. A cargo record names its slot, not its carrier, and the game uses records beyond the first 511: with that fixed (2026-11-09), the Episode 3 porter's stack read as 10 entries (backpack stacks and both waist slots) where it had read none. Nothing is drawn yet: the game draws each case as a mesh instance of a real cargo record (game_offsets.md).

<a id="the-partner-on-the-map-and-pings"></a>
### The partner on the map, and pings (opt-in)

Live: a map pin follows the partner, a ping is sent and placed in both worlds, the pin is removed when the partner leaves.

<a id="crash-and-hang-recorder"></a>
### Crash and hang recorder (opt-in)

`COOP_CRASH_RECORD=1`: module map at start, a record with module+offset stack for fatal-class exceptions, a minidump on an unhandled one. A research build's forced divide fault on a worker thread was recorded, dumped and recovered live. It found tonight's first bug: the game's crash dialog of 2026-11-07 was the proxy itself (two threads patching import tables at once), fixed with one lock (`redirect/iat_patch.h`).

**2026-12-11, game-free, Windows launcher and PowerShell.** The launcher opened with a synthetic
`error.txt` in its isolated game folder. Its crash card showed the report name, Send diagnostics
and Dismiss. Dismiss hid it and persisted across restart. A newer report showed the card again.
The PowerShell fixture exported the masked `game/error.txt`, verified the manifest hashes and
excluded synthetic saves, game binaries and the fixture player key. The launcher button's
Explorer integration and a real game crash remain unverified.

<a id="riding-read-from-the-game"></a>
### Riding read from the game (2026-11-08)

Episode 3 save, a truck: a seated porter is a child entity of the vehicle; the reader checks the parent's class (bike, truck, speed car), its kind field and that the vehicle lists the porter. Presence carries what the porter rides (kind, offset, yaw/pitch/roll); two copies live: the other copy received the truck with its 15 degree pitch on a ramp.

<a id="the-partners-vehicle"></a>
### The partner's vehicle (opt-in `partner_vehicle`, 2026-11-08)

While the partner rides, a vehicle of the same kind is drawn under them with the game's pooled vehicle creator (no nearby vehicle needed) and moved every tick by its own mover's transform playback; it stays parked where they get off, is replaced when they ride another kind and removed when they leave. Live, one copy: truck and bike drawn and following, removal clean; with the stand-in partner riding a bike, the bike appeared under it and stayed parked after it got off; no prompt to use it was offered; no fault. The partner's body sits on it in the game's riding pose: the body's animation controls are now bound against the network it actually runs, and the game's entry pulses (`Action_Rewind`, `Action_Rewind_NoInter`, `Is_Force_Upper_Reset`) are sent once on getting on; live with the stand-in on a bike it sat with hands on the handlebars and stood up again when it got off. The display vehicle has no game setup, so it gets an empty cargo carrier the mod owns and is marked occupied: without that, the porter's cargo and use checks near it faulted (three runs). An unattended one-copy regression (the stand-in rides a bike, gets off, leaves, then rides a truck beside the porter; classes, positions, the body's riding control and removal read from the process) passes with no fault record. Two real copies (2026-11-09): one player got into a truck in the garage and drove it up the exit ramp; the other copy drew the partner's truck where the real one stood and followed it up the ramp with its pitch, with the partner's body in the driver's seat (within a few cm of the seated porter) and the riding pose set; when they braked and got out, their truck stayed parked and they stood beside it. The rider's steering (`Turn_Heading`) travels too: steering right, the partner's body followed the driver's control from 0 to full lock (180). Its paint too: the partner's truck is drawn in the driver's colours (live: green, the same paint word).

<a id="shared-rain-and-timefall"></a>
### Shared rain and timefall (opt-in `share_environment:"rain"`, or `"host"` with the hour too; 2026-11-09)

The host sends the game's rain condition where it stands with its time sample; a guest whose world disagrees there places the game's own timed local weather influence (rain or clear) around the host and renews it while the host stays wet or dry; it is owned by the mod, so the game does not save it. Live, one copy as guest and the stand-in host reporting heavy rain: the game showed its timefall tip, Sam put his hood up and the ground turned wet; when the host left, the rain lapsed by itself. The launcher uses `rain`, which never applies the host's hour (that setter can advance the day counter and shows no change of light); live, rain was shared and no hour applied.

<a id="the-partners-carried-cargo"></a>
### The partner's carried cargo (opt-in `carry_visual`, 2026-11-09)

What the partner carries on the backpack arrives as the carry summary; the partner body now shows one case per carried item, packed in two columns by size on the copy of the backpack it wears, moving with its back. The cases are the game's own cargo case meshes: each item's case model and appearance as the game selects them for carried cargo (its definition looked up by the item id, the record's variant bit sent along), a plain case for an unknown item, and none of weapons, body bags, carts or machines drawn as cases; their collision is switched off; no cargo record, carrier or cargo table is made or touched, so nothing is saved or counted as anyone's cargo. Live, two copies on the Episode 3 save (nine cases on the backpack): each copy drew nine cases on the other's body, they followed it while it walked, and when one copy closed the other removed them; no fault. The game's own packing is not reproduced. The drawn cases first looked much lighter than the porter's own: tools and equipment travel in the game's packaged-weapon and construction-machine cases (dark), and the mod drew a plain delivery case for those types. It now uses the model the game selects for them too (2026-11-10; read live from the game's own case meshes: same footprint, at most four child parts); body bags and carts still fall back to a plain case. A carried record without an id of its own is named by its list item.

Order cargo and equipment from a terminal (2026-12-01): each was drawn as a plain medium case, since the sender named it by the record's own name hash; it is now named by its list item. Live, two copies in the two-player link with the save of order 4 (an S case, four ladders and a climbing anchor): before, five to six plain medium cases on the back, shoulders and hips; after, the owner's own models, appearances, places and rotations, read from both processes. Not followed: cases on the arms and hips move with the limbs in the owner's game and keep their last measured place on the backpack in the other (walking: up to 0.66 m and 90 degrees off), and a ladder on the tool rack is not drawn.

<a id="driving-at-speed-between-two-copies"></a>
### Driving at speed between two copies (2026-11-09)

One copy drove its truck 140 m out of the garage at up to 12 m/s (43 km/h); the other copy's partner truck followed it with a median gap of 1.35 m (about the 120 ms interpolation delay at that speed), at most 2.4 m, with no jump between samples, and came to rest within 1 cm of the real truck when it stopped.

<a id="the-partners-name"></a>
### The partner's name (opt-in `partner_tag`, on in the launcher, 2026-11-09)

The partner body shows the partner's nickname above its head in the game's own hologram-name label; the names travel between the mods on every connection. Live, two copies: each showed the other's name over the partner body and the label went when the other copy closed; no fault.

<a id="names-over-character-bodies"></a>
### Names over character bodies, three at once, bodies before cases (2026-12-16)

The game's HUD shows the three nearest hologram-name records, its own and the mod's alike. The mod now registers at most
three, players' bodies before body-less labels (cases of a shared story order on the ground), so cases near a player no
longer push his name out (a tester's log had the player's tag beside three case labels). A tag the game refused three
times (no record list: a menu or a load) is asked for again when it is next shown, not only after a new world. The tag
goes on the character body also with `character_looks` off. A character body that loaded but failed its checks is
refused until the next world, not for the session. Game-free: `nametag-test`, `charlooks-test`, `charbody-test` and their
mutants. **Live, two copies on one PC, Episode 3 save, indoors at a distribution centre (`partner_tag`, `others_gear`):**
the first game took 17 characters in turn (`dskit chartour --front 3.2,0.3`: Fragile, Cliff, Deadman, the porters,
Die-Hardman, Heartman, Mama, Lockne, Amelie, Higgs, the guard, the medic, Sam (MULE), Fragile (suit), Deadman (lab coat),
Deadman (variant 1)); all validated (77 joints, Sam's names), none refused. The second game's close-ups from the front show
each body standing whole with its hands (Amelie's bare hands; Fragile's, Die-Hardman's and Deadman's dark hands or gloves
by the hips) and the name over its head. One tag record stayed registered through all 18 switches (`TAG player 202 shown`
once). The name also stood at 15 m and 30 m. A body put 60 m away outside the building left the world (the game's own
removal); the tag went with it and came back with the next body (`TAG player 202 shown` again). The other game showed the
first game's name over its Sam. Both copies were alive and shut down cleanly. Not run live: a tag beside cases on the
ground (the HUD order is game-free only), a story load with a character shown, `character_looks` off, a refused body
tried again in a new world. Deadman without hands (a tester's daylight picture of v0.4.0) was not reproduced: his hands
are drawn in every picture of this build; they are dark and sit at his hips, against a dark suit.

<a id="deadmans-hands"></a>
### Deadman's hands and other players' Sams in a suit (2026-12-17)

**Deadman's hands.** Every mesh part of a character body comes from its own model: the art-parts swap and the looks'
part setter act only on Sam bodies and the hidden exo carrier, so nothing of the mod hides or swaps a character's hands.
Deadman's suit (`deadman`) wears **black gloves** of its own model (his lab coat body has bare hands). Sam's arm angles,
copied joint by joint, lay those gloves against his much wider black jacket and belly: in the tester's daylight picture
the near forearm comes in front of the jacket and the hand is lost in it. Deadman's five bodies now turn both upper arms
out by 14 degrees (`characters::Fit` `arm_spread_deg`, written by the animate hook and by `charfit::apply`; every other
body 0). Game-free: `charfit-test`, `animpose-test`, `charpose-test`, `characters-test` and their mutants (arm spread off,
on every joint, inwards, dropped by the hook, dropped by the poser, ignored by the table). **Live, two copies on one PC,
Episode 3 save, indoors at a distribution centre** (`dskit charlook.py`, a new kit verb that forces a character on the
first game, places it in front of the second game's porter, reads the body's joints with `charjoints.py` and photographs
it): before (runs `wucp1a`, `wucp1b`), side close-ups show the right glove under the cuff light by the hip and the left at
the far hip, black on black, and the hand joints 0.32 to 0.40 m out from the chest, 0.9 m high; with the spread (run
`wucp1c`) 0.49 m out at 0.92 to 1.03 m, and both gloves stand clear of the jacket in the picture (the far one against the
background). With the second porter holding his straps (both mouse buttons) the hands are at 1.2 m, 0.28 m from the
chest, gripping the straps on the chest, the glove showing above the cuff light: that is where the hold puts them.
Not seen live: the tester's daylight place, Deadman's other bodies with the spread (only `deadman`), a walk or a run.

**Other players' Sams no longer drawn naked.** Other players' Sam bodies are dressed from this porter's own body variant
(the game's art-parts swap). A body dressed while this porter wore the private room's clothes, nothing (a naked
variant), the skeleton-only variant or was switching kept that for the rest of the world, so another player who chose
Sam was drawn naked or in room clothes. The body now waits up to 600 ticks (30 s) for this porter to wear a suit, and a
body dressed in anything else is dressed again (at most four times a world) once a suit is worn; a dress that fails
removes the body and makes it anew. Game-free only: `double-test` and the `ownbody` mutants (five new). Not seen live: a
body made in the private room's clothes and dressed again. A player who picks Sam (naked), Fragile (naked) or Cliff
(naked) is drawn naked on purpose; the launcher's **My character** and **Show other players as their characters** texts
now say so (`options-text-test`).

<a id="likes-for-the-partner"></a>
### Likes for the partner (opt-in `partner_likes`, 2026-11-09)

Pressing L sends the partner a like; the partner's game gives its porter the like the game's own way (the like counter popup, saved like totals). Live, two copies: one press raised the other porter's likes by one with the stock popup. Off by default because the likes are real (saved, counted toward the porter's evaluation and trophies).

<a id="shout-scan-and-vitals-for-the-partner"></a>
### Shout, scan and vitals for the partner (opt-in `partner_shout`, `partner_scan`, `partner_vitals`, 2026-11-15)

A shout and an Odradek scan travel as one-shot events; the partner's game tells a scan in the info log and asks the partner body for a voice line; blood, stamina, overloaded and off balance go as three bytes when they change and are shown after the name on the partner's tag. Live, one copy and the stand-in: the scan counter rises by one per scan, the call-out is seen, the partner's tag and scan notice are shown, a scan and a shout are each sent once, and the six voice calls and the scanner-pulse call run without a fault (what is heard and seen of them has not been judged). The two status pairs read once a second: the second falls steadily in a sprint and stays down (stamina), a 12 m drop takes the first from 1.00 to 0.82 (blood) and costs stamina too (`mod/game_offsets.md`). Not run: two real copies.

<a id="session-notices-in-the-games-info-log"></a>
### Session notices in the game's info log (opt-in `notices`, on in the launcher, 2026-11-10)

The game's own message feed tells the player what happens to the session: the partner joined, left, went into a cutscene or private room and came back, and, once, that nobody has arrived yet (with a hint to check the firewall). The mod adds a finished line to the info-log queue with the game's own add function, under the game's lock; no table item, nothing saved. A partner whose game is still loading is announced when they are in the world; with `partner_likes`, a like they send is named with the game's like icon; a solo session started from the launcher shows none of this. Live, one copy and the stand-in: all five lines appeared in order and were read back from the queue in the game's memory; two copies: joined, left and joined again when the partner quit and restarted; no fault.

<a id="return-to-the-title-screen-and-load-again-while"></a>
### Return to the title screen and load again while connected (2026-11-10)

One copy opened the pause menu (scripted keys, no window focus), returned to the title screen and loaded its save again. The other copy hid the partner and said they were away, then back; the returning copy made its own body, gear and name label again in the new world; both showed the partner 3 to 5 mm from the other porter; no fault record in either process.

### Shared title-screen Continue and Load gate

**2026-12-16, live, two copies on one PC, the default config of a shared story.** Each copy's config had
`story_shared: true` (what the launcher writes for one shared story) and no `title_flow` key, on a friends server with an
owner (the host's key, `identity=keys`). Both logs said `TITLEFLOW on: shared-story title flow (session 1, apply on)` and
installed the gate; the host's status said `leader=1`, the guest's `owner_seen=1`. `dskit smoke titleflow` (no lab verb):
the guest's pad Continue was refused (`TITLEFLOW refused title load slot 15 255: waiting for the host to release
Continue/Load`) and it stayed on the title; the host's own pad Continue went through and released it (`TITLEFLOW the host
loads slot 15 255: the guests are released (nonce 1, their games continue too)`); the guest's game loaded the same slot by
itself (`TITLEFLOW synchronized load nonce 1 slot 15 255: asked the game to load`) and both reached gameplay.
`TITLEFLOW_NEWGAME_TOGETHER=1`: the host walked the native New Game panels and accepted (start type 1, world module up);
the first run failed (`host_newgame_logged`: the New Game was only inferred once the porter was in the world, after the
opening cutscenes), and after the fix (the world module ends the title visit) the guest heard the host's New Game at once
(`TITLEFLOW host started synchronized New Game (nonce 1 difficulty 2); Continue/Load gated: start New Game too ...`), its
pad Continue was refused (`synchronized New Game is active`) while it stayed on the title, the mod started no New Game for
it, and it walked its own native New Game panels to its own world (`ng_accept=1`, `ng_world=1`). Saves unchanged, no fault
records, in both runs. The default run passed again with the fix.
A game without `story_shared` is unchanged: `TITLEBOOT_PARTS=named_save,logo_skip dskit smoke titleboot` on the same
build, with no `title_flow` or `story_shared` key written, passed with no `TITLEFLOW on:` line and no gate in either log
(`title_flow_default_off_s0/s1`), both named saves loaded and the logo skip installed.

**2026-12-11, live, two copies on one PC on a friends server.** The Continue/Load hook installed in both copies. The
guest's pad input reached the game's Continue request for slot `15 255`. The mod refused it while the host held the
gate, and the guest stayed on the title screen. After the host released the group to Continue, the same slot loaded and
the guest reached the world. Both copies stopped without fault records, passed isolation checks and left the original
saves unchanged.

**2026-12-11, live, title menu observer, two copies on one PC.** Both copies observed the native
title menu Update instance. Each had recorded ten callbacks by the status read. The guest's title
instance became invalid on entering the world through the synchronized Continue. Both observers
were disarmed and the original save hashes matched. Automatic New Game remains unverified.

**2026-12-11, live, two copies on one PC.** The host walked the native New Game panels through
scripted input guided by the current screen. The observer saw start type 1 on the same title-menu
instance, with the fade object present and the world transition 1,549 ms after accept. The guest stayed
on the title screen. The input-lock observer did not latch a value. Both copies passed fault and
isolation checks, and the original saves matched.

**2026-12-11, live, two copies on one PC.** The host repeated the staged native New Game. The observer
latched start type 1, the fade object and input lock on the same title instance. The world started
1,618 ms after accept, and the guest stayed on the title screen. Both observers were disarmed.
Both copies passed fault and isolation checks, and the original save hashes matched.

**2026-12-11, live, two copies on one PC.** At the native New Game font-size panel, the read-only
adapter saw start type −1, Normal difficulty (2), populated cue and fade-callback pointers, and the
current input lock clear. An earlier input-lock latch was still recorded. The host's scripted Enter
set start type 1 on the same title instance and started the world. The guest stayed on the title
screen. Both copies passed fault and isolation checks, and the original save hashes matched.

**2026-12-12, live, two copies on one PC.** One copy requested manual save type 1, slot 0, and the other
requested autosave type 4, slot 6. Both entered gameplay at their pinned checkpoint coordinates, 1,499 m apart.
The second copy entered its private room through the terminal and reported facility 105 in the current
construction list on a settled room state. The room-wake call remained disarmed. Both copies passed
fault and isolation checks, and the original save hashes matched.

**2026-12-12, game-free, static RE and unit tests.** The −1 pre-accept start type is the pinned
constructor and page-init value: `DSUITitleMenuFunction::ctor_impl` (`0x326F220`) and vfunc_13
(`0x3278430`) write the word `0x02FF` at `+0x130` (`0xFF` = −1, `0x02` = Normal), both now checked by
`titleflow::newGamePins`. The pre-accept guard accepts only −1 and refuses start type 1/3,
a held or unknown input lock, and an accept latched on the observed instance; a stale `ng_lock_seen`
from an earlier title instance no longer blocks. The explicit one-shot `titleflow direct [NONCE]`
lab path and a MinGW vectored-exception guard were built and cross-compiled. Unit and mutant checks
passed.

**2026-12-12, live, two copies on one PC, authenticated session owner.** The guest received the host's
New Game directive and stayed unready at the title screen. The host's explicit lab call dispatched at
the native font-size panel. The observer latched input lock and start type 1 on the same title instance.
The host entered the world 1,127 ms after the call. Both copies passed isolation and fault checks,
and the original saves matched. Automatic New Game remains open.

**2026-12-12, live, paired lab dispatch.** The guest received the authenticated host's New Game
directive and the mod refused its call before Ready. After Ready, both games accepted the same
directive exactly once and refused a repeat. Each reported native start type 1, input lock and a
world start on its own observed title instance. Both reached the first-run settings and then the
opening cutscene with separate scripted input for those menus. Both copies passed isolation and
fault checks, and the original saves matched. Automated first-run setup through playable gameplay
remains to be checked in a live run.

**2026-12-12, live, private room at facility 105.** The native lookup returned the construction
record for the occupied room. The room's wake flag was already set and private-room flow mode 1
was already active. The acceptance guard left the wake command disarmed. Both copies passed
isolation and fault checks, and the original saves matched. A native wake transition remains open.

**2026-12-16, live, two copies on one PC on a friends server, three runs.** The Continue/Load hook installed in both
copies. While the host held the gate, the mod refused the guest's Continue for slot `15 255` and the guest stayed on the
title screen. In two runs the host's release made the guest's game load that slot; in a third run the host released any
load and the guest's own second Continue went through the hook to the world. Neither copy left a fault record, both
passed isolation checks and the original saves matched. The gate is on whenever `title_flow` is since these runs;
`title_flow` itself stays off by default.

<a id="the-real-launchers-configuration"></a>
### The real launcher's configuration (2026-11-10)

The launcher wrote each test copy's config (`--dev-direct --prepare-only`, host and client), and two copies started from exactly that (plus automatic loading of the save) reached the world, saw each other 3 to 5 mm apart and started every play feature by themselves: own body, gear, name, map pin, partner vehicle armed, carry summary, the joined notice; nothing refused, no fault. The Steam start and the lobby window are not part of this check.

<a id="the-mods-cost-per-frame"></a>
### The mod's cost per frame (2026-11-09)

A profiler logs, once a minute, every stage of the game-thread tick whose slowest run took over 1 ms. With two copies in the play setup the tick had cost about 105 ms (each memory read was two system calls, twice, and stages re-read the same chains); after caching region checks, reading aligned values once and reading each chain once per tick it costs about 5 ms on average in the same setup. The once-a-second read of the porter's gear (a few hundred scattered entities with an Episode 3 cargo stack) took 6-10 ms; with one copy per entity and a region cache that answers from any remembered region it takes about 2-3 ms. The signature checks that the cargo stack, likes and map markers run before their first native call (each reads the whole code section, about 200 ms) now run on a thread of their own instead of the game thread: their worst tick went from about 200 ms to under 4 ms.

**2026-12-13, live, two copies on one PC, two bodies outdoors.** The foreground game ran at 91.9 and 88.7 fps with the optional
co-op features off and at 86.1 and 83.8 fps with all of them on: about 6 percent, 0.7 ms a frame. Before the carrier search, the
gear looks and the enemies' channel search were made cheaper the same day it was about 9 percent. The runs differ by about
3 fps among themselves. The slowest part of a tick is now the case ledger (1.8 ms on average, up to 15 ms), which is on in both.

<a id="signed-in-to-a-server-of-our-own"></a>
### Signed in to a server of our own (opt-in `online_server`, 2026-11-11)

The game never signs in by itself in a modded copy: its login task is only started by a title-menu message that does not arrive. With `online_server` the mod points the sign-in address at the players' own server (`world/`, `coop-world`), makes the gateway bodies plain JSON and asks the login task to sign in. Live, two copies with an Episode 3 save and the server on loopback: both signed in as two players and kept asking for the shared world (objects of the area, missions, highway resources, like history); no fault record. Served objects (2026-11-11): two cairns another player had built on the server were activated in the game's own list of online objects and stayed (read from the process; a cairn for another area never appeared). Uploads (2026-11-11): a ladder built with the game's upload flag was uploaded by the game, kept (the server's ids now start with the type letter, which the game requires), listed as activated and found by the other player on the server. Two copies (2026-11-12): a 30 m bridge one copy built with the upload flag was received by the other copy, which listed it as an activated online object and made a net bridge record at the builder's position; it stayed, and the builder was not handed its own bridge. Not working yet: the receiver's bridge is not drawn (its record stays in the pending construction state, which the game does not draw; the builder's now stands at once, 2026-11-12); a ladder between two copies (the crowded test save asks for none), a build through the game's own menus, and rain shelters (the receiving game makes them and takes them down again). The launcher has an opt-in "Shared world" setting: the host's launcher starts the server and both configs get its address; live, with the configs the real launcher wrote, two copies signed in as host and guest.

<a id="the-partner-is-down-or-caught-by-bts"></a>
### The partner is down or caught by BTs (with `notices`, 2026-11-12)

Each mod reads its porter's state read-only (the entity's dead bit and the animation controls `Is_Dead`, `Is_Drag`, `Int_Is_GazerCatch`, with the game's own predicate) and sends it in presence (flags Down and Caught, raised after 0.4 s of the state); the partner's info log says "... has been caught by BTs", "... got free", "... is down", "... is back on their feet". Live, one copy and the stand-in partner reporting those states: the four lines appeared in order in the game's message feed, and the copy's own reader followed the porter crouching and standing up (a state the test can cause) while reading alive and free. Their body lies on its back where they fell while they are down and stands again afterwards (seen live with the stand-in; the body takes no death pose from the game: its `Is_Dead` control set by name, and the entity's own control request table, both left it standing, so the mod lays the body's transform down). Live with two real copies (2026-11-14): a porter walked into the gazers of a rain-active BT area was really caught, then died in the catcher fight; their game read caught, then dead, and the partner's game showed "has been caught by BTs", "free" and "down" in that order.

<a id="the-partner-calls-out"></a>
### The partner calls out (with `notices`, 2026-11-12)

Holding the game's shout key shows in the porter's upper-body animation values (`Basic_Upper_Type` 10 with `Basic_Upper_Force_Type` 4); the mod reads them, raises the presence flag Call for 1.5 s per call, and the partner's info log says "... is calling out." (at most once every 8 s). Live: one copy read its own shout start and end, and the stand-in's call was told in order with the other notices. Nothing changes on the partner's body, and their voice is not heard.

<a id="a-slow-or-lossy-link"></a>
### A slow or lossy link (2026-11-12)

The delay at which the partner is shown follows the link: the mod measures how late the partner's samples arrive and shows them that much further behind (120 ms at the least, 500 ms at the most, changed at a tenth of real time so it does not show), and it keeps correcting its clock mapping from the quickest round trips. A stand-in link in the mod (`link`: `internet` = 2 % loss and 40..80 ms each way, `poor` = 12 % loss and 100..300 ms, on every packet) makes two copies on one PC behave like two homes. Live, both porters walking over `poor`: with the fixed delay the partner was up to 25 cm and 48 degrees off its own track; now at most 19 cm and 7 degrees (median 5 mm), shown 350 to 440 ms behind, and both still stand within 6 mm of each other at rest. Game-free: with latencies up to 150 ms and one packet in ten lost, the partner is drawn between two real samples in all but 0.4 % of frames. The cargo, name, like, body, gear and truck-drive regressions also pass over `poor` (two copies, 2026-11-12): the ordered streams resend what the link loses. With `notices`, each player is told once when the connection has been slow for five seconds (the partner shown 300 ms or more behind) and when it is steady again; live over `poor`, both copies showed it.

<a id="the-launcher-reads-windows-firewall"></a>
### The launcher reads Windows Firewall (2026-11-12)

The lobby says in one sentence whether the game can receive the partner's data (allowed, blocked, no rule yet, off, unreadable), from Windows' own rule list, read-only; also in the diagnostics file and from `--firewall-status`. On the development PC it reported "no rule yet" for a copy with no inbound rule and "allowed" for a folder whose `ds.exe` has an allow rule. Rules that name no program are ignored: counting them had called every folder allowed.

<a id="structures-built-with-the-games-own-controls"></a>
### Structures built with the game's own controls (2026-11-12)

One player picks the construction device on the game's tool wheel, aims and places a postbox; the partner's game shows it at once as a built Net postbox at the same place (two copies, Episode 3 save, read from both construction tables and seen on screen). Heavy structures the mod asks for (post, watchtower, generator, rain shelter, zipline, 30 m bridge) used to stay unbuilt until the next load: the game's request has a byte that makes it wait for the build effect its own menu plays, and the mod's request no longer sets it. Only what is built in the session is sent (decided by the build time the game stores in the record): before, every structure in a player's save was sent as new when the game brought it in after a load, 30 of them in the test save, and came back each time the player returned to it. Walking out of a structure's range and back is no longer taken for a dismantle and a new build (its record changes state, and is briefly taken away, while it stands). The safe house was refused by the game in this test; dismantling through the game's menu and upgrades are untested.

<a id="a-mule-one-player-puts-down-is-down-for-the"></a>
### A MULE one player puts down is down for the partner (opt-in `share_enemies`, 2026-11-12)

Each game still simulates its own enemies; what is shared is who is down. Every MULE is a persistent actor placed by a locator whose UUID is the same in every player's game (live, two copies: the same 159 MULE and camp actors with the same UUIDs; positions up to 17 m apart). The mod watches the life state of its game's 150 MULEs (4 ms per look), sends each one that goes down with how (knocked, fainted, asleep, dead), and the partner's mod puts the same MULE down with the game's own defeat function. Live, two connected copies: one copy's nearest MULE was made to faint, the other copy's game put that MULE down in the same way within the next look and it lay on the ground there (screenshot); both games ran on. Camp alarms too: when a camp in one game comes to know someone is there (caution or alert), the same camp in the partner's game is told with the game's own function; live, eight camps one copy alarmed were on caution in the other within a second (the game makes it caution when nobody is near the camp, alert when someone is), and nothing was sent back. Not shared: where MULEs are, who they chase, a MULE that gets up again (each game wakes its own), cargo they carry, BTs. A real sighting was shared live (one copy's porter was spotted near a camp; the other copy's camp was put on alert). A MULE counts as down once two looks in a row show it (one was reported down for a moment right after connecting, untouched). Putting a MULE down from outside is not always taken by the game: live, an alerted MULE ignored "asleep" (also when the damage was attributed to the player) while "fainted" worked in both games; a MULE the partner reported down that still stands a second later is therefore made to faint. A real hit by the player is untested (the test command put the MULEs down).

<a id="bts-kills-the-boss-fight-and-the-cleared-area"></a>
### BTs: kills, the boss fight and the cleared area are shared (with `share_enemies`, 2026-11-12)

Each game runs its own BTs. Live with two copies in one BT area: the same 74 BTs under the same identities in both games; the host's rain makes the area active for both; a BT destroyed in one game is destroyed in the other; a boss fight summoned in one game started in the other within seconds (tar, ruins, the partner standing in it), and when it ended in one with the area cleared, the other ended and showed the same cleared sphere. The two bosses share one health bar (live: 25 % taken off in the host, 40 % in the guest and 90 % in the host left both at 75, 35 and the 0.05 % floor; the mod never writes zero, the last real hit kills). A real capture (2026-11-14, two copies, no test commands after the rain): the caught porter's game started its own catcher fight and the partner's game started one too, with its tar flood and the game's notice. The partner's body lay in the BT drag pose. A fight that ends without a cleared sphere, because the porter voided out, died or got away, keeps the partner's news of their still-running fight from starting a new one for two minutes. Before this fix the partner's repeat dragged the porter straight back into a fight after their voidout. A real kill (2026-11-14): a gazer shot with the Anti-BT handgun in one copy (the game's own death, no test command) was removed in the partner's game too. Not done: BT positions and who they notice are per game; a real grenade and a real boss kill were not played.

<a id="catcher-event-feed"></a>
### Catcher event feed (`catch_feed`)

Built and tested without a game; not run live. [Catcher event feed](reference/features/catcher-feed.md) has the rules and the
live steps. Game-free: the hashes, the ring (order, wrap, a full ring, four producer threads), the record reader over fake
memory, every edge rule (spawn confirmed by its record, duplicate, late end, record end without a notify, id reuse), the
pins over a fake image, `OutcomeTracker`, and the config default, with fifteen feed mutants and one config mutant; consumer
integrations and guards in `fights_test.cpp` (four `FIGHT_CATCH_*` mutants), `storyboss_test.cpp` (five `STORYBOSS_CATCH_*`
mutants), and `jobs_test.cpp` (three `JOB_CATCHFEED_*` mutants). Statically (2026-12-10, the
pinned executable and the code database): the notify's signature, hashes and callers, and that the pinned bytes read as
expected. Unknown: that the entry jump runs in the real game, and which hashes a real fight sends.

<a id="voidout-craters-in-group-play"></a>
### Voidout craters in group play (`group_voidouts`)

Built and tested without a game; not run live. Independent opt-in: new craters go through the server's `enemies` world events and persist across restarts; receivers use the checked partner crater writer in the matching area, retry when unavailable, suppress echoes and skip existing/queued craters within 5 m. Nearby recent events name the player in the info log. Unit tests, mutants and three fake games against the server handler cover geometry, policy, persistence, retry and duplication. Healing remains each game's own; server history has no expiry and may restore a healed crater after a load. [Voidout craters in group play](reference/features/voidouts.md) has exact live steps.

<a id="voidout-craters-are-shared"></a>
### Voidout craters are shared (with `share_enemies`, 2026-11-13)

The game keeps a voidout's crater as a record in the boss BT manager's crater list and turns it into a crater entity and a terrain rebake after a short countdown. Each mod sends the craters that appear in its game; the other adds the record to its own queue already activated (the crater and its rebake, without the blast's effects on things standing there). Live: a 30 m crater added in one copy appeared in the other at the same place, a deep bowl with its floating debris, and nothing was sent back. A real voidout (2026-11-14: a porter caught by BTs died in the catcher fight) made a 75 m crater that the partner's game added; nothing was sent back. Not done: healing as the story moves on is each game's own.

<a id="a-downed-or-caught-partner-in-the-games-own"></a>
### A downed or caught partner in the game's own poses (`partner_poses`, on by default, 2026-11-13)

The body runs the porter's animation network but none of their player states, so the mod writes what the game's death and BT states write (`Is_Dead`, `Is_Drag`, their `Temporary_*` values, the rewind pulses) and opens the `Is_Actions` gate it had held shut. Live with the stand-in: a downed partner lies curled on the ground in the game's collapse (laid on their back by the mod: the rest of the game's fall is ragdoll physics the body does not have); a caught partner is dragged face down, clawing at the ground, as the game shows it; both stand up again when the partner is back on their feet.

<a id="the-partner-moves-like-their-porter"></a>
### The partner moves like their porter (`partner_animation`, on by default, 2026-11-13)

Each mod reads every animation control of its porter's network every frame (their own MorphemeAnimationManager records: the 133 bools and 136 floats of the game's player registration, plus `Sprint` and `Speed`) and sends them beside presence (core `ANIMATION`, about 20 samples a second, a few hundred bytes each); one-frame pulses are kept as "rose" bits. The partner's game writes them into the body's network (an instance of the porter's own) at the presence delay: values that changed are set, pulses are triggered once. So the body shows whatever the porter's network plays: resting and sleeping, their walking stride and speed, tiredness, load, balance, slips, pick-ups, gestures. The mod's tick runs every 50 ms, so a light reader between ticks (an optional export the proxy calls every game frame; reads only, its own lock) samples the porter's controls every frame: one-frame pulses are no longer missed (live: 4,500 to 5,000 frames a minute on the foreground copy, ticks unchanged). Continuous values (rates, weights, headings, look angles) are blended between the two samples around the shown time; kinds and states step. Cases the partner holds in their hands travel in the same sample (relative to their root) and are drawn with the carried-cargo meshes where their mirrored hands hold them (with `carry_visual`). Live 2026-11-14: a lab command moved the porter's top back items into their right hand with the game's own calls while the script gripped (a held case stays only while the player keeps a mouse button down); their mod read 2 cases in their hands, the partner's game went from 10 to 12 cases on the body, and the body held a small item at its raised right hand (the repair spray), seen from 1.5 m. While the partner is down, caught or riding, the mod's own poses hold the body instead. Live: in one copy (echo on the own body) the body sat down, dozed off and walked one second after the porter; between two copies the partner's body sat down in the rest pose and walked, and a read-back of both games mid-rest found every control on the body equal to the porter's.

<a id="the-partners-floating-carriers"></a>
### The partner's floating carriers (opt-in `partner_cart`, 2026-11-14)

Each mod reads the carts of its world from the cargo manager (a cart's carrier has type 2, an id of GameActor unit 9, and flag bit 0 while it is attached to the porter) and sends the attached ones, at most two, as offsets from the porter in the animation sample. The partner's game makes a real floating carrier for each with the game's own cart creator, moves it to the partner's body plus that offset every tick with the teleport message the game's own cart placement sends, and removes it with the game's GameActor removal when the partner detaches it or leaves. Live, two copies: a cart attached in one game appeared in the other at the same place and followed the walking porter (the two positions equal at each of four samples over 6 m); when the partner's game closed, the cart was removed and nothing was left. The cases on the cart travel like the back's (each relative to the cart, sent when they come to rest, event type 17) and are drawn on the copy with the carried-cargo meshes: live, three cases moved onto the cart in one game (lab command `tocart`) appeared on the copy in the other (its stack 8 -> 11 cases). A player who attaches the partner's copy does not keep it: the mod removes it and makes it again at the partner (live: attached in one game, removed and made again, nothing sent back, both games running on). Not done: only the nearest cart's cases; riding the cart downhill was not tried. Riding it standing still was: the cart stays attached (flag bit 0) and keeps being sent, and in the other game the partner's body stood on the copy in the riding stance (live 2026-11-14). The copy has no cargo record, and the game keeps carts through their records: a cart made that way, autosaved at a terminal and the game reloaded from that autosave, was gone (2026-11-14).

<a id="the-partners-vehicle-turns-its-wheels"></a>
### The partner's vehicle turns its wheels (with `partner_vehicle`, 2026-11-14)

The game poses a vehicle's wheels, their suspension arms and steering by writing joints into the model's pose from its wheel physics, which the partner's display vehicle does not have. The driver's game reads its own vehicle's wheel joints and up to three parents each (the truck: 16 of 47 joints) and sends them with the animation sample; the partner's game writes them into the display vehicle's pose each tick (same model checked, blended between samples). With them goes the handle joint from the vehicle's resource (the truck's steering wheel in the cab, the bike's handlebar). Live, two copies, a truck held at full steer in the garage: on all three read-backs all 47 of the display truck's joints equalled the real truck's (18 sent), the turned front wheels, their arms and the cab's steering wheel included. A 40-cycle two-copy soak with the animation and wheel traffic ran clean. A model of at most 48 joints goes whole (the bike's pose also leans the body and moves the front pair's arms and handlebar linkage): live 2026-11-14, a reverse trike from the online garage held at full steer, 37 of 40 joints equal on both bikes (the other three moving parts within 0.11, the partner shown a moment later), and the truck still passing the drive regression. The picture of turning wheels was not taken (the watching porter kept dozing off in front of the camera).

<a id="recorded-animation-for-one-copy-tests"></a>
### Recorded animation for one-copy tests (lab option `record_animation`, 2026-11-14)

With it, every animation sample a copy sends also goes into its presence log; the stand-in partner replays it with `--replay FILE --with-animation` (each sample once, on the walk's timeline, `--where-recorded` for the recorded places). Live: a two-copy recording of a porter walking, resting and walking on, replayed to one copy: the partner's body held Is_TakeABreak exactly while the recorded porter rested (34 to 42 s set, 25 and 48 s clear; rest recorded 32 to 45 s).

<a id="a-resting-partner-sits-down"></a>
### A resting partner sits down (`partner_poses`, wire flag `Rest`, 2026-11-13)

Each mod reads its porter's `Is_TakeABreak` control (raw bits: the game's floating-point mode reads a bool byte as zero) and sends a rest flag while it is set and the porter stands still; the body then gets the controls the game's rest state writes (`Is_TakeABreak`, `TakeABreak_State`/`_Type`, the rewind pulse, `Is_TakeABreak_LoopEnd` when getting up). Live, two copies: one porter rested (and later slept); the other game showed them sitting on the ground in the game's rest pose and standing up again when they got up. Sleeping is shown as sitting. With `partner_animation` (the default) the mirrored controls show rest and sleep instead; the flag stays for notices and as the fallback.

<a id="roads-paver-deliveries-and-built-roads-are"></a>
### Roads: paver deliveries and built roads are shared (opt-in `share_roads`, on in the launcher's setup, 2026-11-13)

An auto-paver is one of the game's constructions; both games hold the same 52 pavers under the same ids. Live with two copies: 100 metals delivered in one game were counted as delivered by others in the other; when the first game supplied the rest, its paver went to level 2 and the other game's paver did too, and the other game printed the road. Loading a save is not mistaken for deliveries (several pavers changing at once, or another world, only teaches the mod the new numbers). On joining, each world is topped up to what the other holds (live: an Episode 1 save joined to an Episode 3 save with 12 roads built ended with the same 12 roads built and the same partial materials on 7 more pavers). Not done: a delivery through the real terminal menu (the test uses the game's own delivery routine through a mod test command), road repair. Through the private server instead (2026-11-17, built without a game): row "Roads, signs and lost cargo through the server".

<a id="the-structures-a-save-already-has-reach-the"></a>
### The structures a save already has reach the partner's world on joining (opt-in `share_saved_structures`, on in the launcher's setup, 2026-11-13)

Live: an Episode 1 save joined to an Episode 3 save; the 30 structures the Episode 3 player had built were created in the other world as structures of another player (ladders, ropes, posts, bridges, generators). A structure that already stands at the place is skipped, so joining again does not double them. Not checked: upgrade levels and custom settings of those structures (not carried), very large numbers.

<a id="structure-upgrades-are-shared-in-both-directions"></a>
### Structure upgrades are shared in both directions (2026-11-13)

A structure that reaches a higher level in one game (the builder's own, or the partner's copy of it, which either player can upgrade as in the game) is raised in the other: the mod gives the other game's structure the materials it lacks for that level with the game's routine for other players' materials and puts it on the game's level-up queue. Live: a generator built by the host and upgraded to level 2 there reached level 2 in the guest's game about 50 s later; upgraded to level 3 from the guest's game, the host's own generator followed. On joining with `share_saved_structures`, the levels of the save's structures are sent too. Materials are shared as they are delivered too (live: 50 metals and 50 chiral crystals delivered to a generator in the host's game were counted in the guest's copy, and 50 delivered to the copy in the guest's game were counted on the host's generator), so both players can fill one structure. Not done: a real delivery and upgrade through the structure's menu (the test goes through the game's own delivery routine).

<a id="the-partners-cargo-sits-where-the-game-packed"></a>
### The partner's cargo sits where the game packed it, hips and arms included (with `carry_visual`, 2026-11-13)

The game writes each carried case's world transform into its cargo record; each mod sends its porter's cases relative to their backpack and draws the partner's at the same places on the copy of the backpack the body wears, so sideways and stacked cases look as packed and the cases on the hips and arms are drawn (before: back cases only, in two neat columns). Live: 11 cases on the partner including one on each hip. They are fixed to the backpack, so hip and arm cases do not follow those limbs; cases in the hands are not drawn.

<a id="riding-along-on-the-partners-bike"></a>
### Riding along on the partner's bike (with `partner_vehicle`; key J; 2026-11-14)

The same key next to the partner's bike puts this porter behind its driver. The display bike's driver helper holds a rider 3.6 m behind it whatever offset is given (measured live), so the bike uses the game's "hold at a fixed place" form of the mover mode, and the mod moves that place with the bike every frame. Live, two copies (the online garage's trike): on with J, mover state held, the driver's game showed the partner seated behind them in the riding pose, after a drive the rider was 0.65 m from the driver, off with J, no fault records. The rider stands (their own game keeps their own pose). The bike also keeps this porter out of its box now, like the truck.

<a id="riding-along-on-the-partners-truck"></a>
### Riding along on the partner's truck (with `partner_vehicle`; key J, `passenger_key`; 2026-11-13)

Standing next to the truck the partner drives, the player presses J and their porter is held on the truck's side with the game's own "follow a helper" mode of the player mover (the one the game uses to carry the player on a buddy bot): no seat, no physics, the partner stays the driver. They get off with J, and is let go by themselves when the partner gets out or leaves, a game event starts or the link drops, then set down beside the truck. Live with the stand-in partner driving a truck 25 m out and back: the porter went with it the whole way, got off with J and walked on; when the partner disconnected they were let go before the truck was removed. Not done: a seated pose (they hang on the side as the game's MULEs do), the bike, the partner's view of them (their samples carry a passenger flag; the driver's game seats their body in the cab beside the driver in the riding pose: live with two copies and the garage truck it held steadily and the real truck stayed upright, where a body held against the truck's side had pushed it over; the drive itself was not repeated in that run), a real partner driving over rough ground. Whether J is free in the game's default keys is not checked.

<a id="the-partners-truck-keeps-this-porter-out"></a>
### The partner's truck keeps this porter out (2026-11-13)

The partner's truck is the mod's display vehicle, which the game made without physics (its collision parts have no collision objects, read live), so a porter walked through it. Now a porter found inside its box (7.6 by 3 m, 3.3 m high) is put just outside the nearest side each tick, as a wall would stop them. Live: placed inside the truck twice, they stood against its side at once. Not done: the bike, cargo and other things, standing on its roof.

<a id="two-faults-of-the-game-after-taking-an-order"></a>
### Two faults of the game after taking an order with a partner connected: found and fixed (2026-11-13)

Both looked like a hang near delivery points; with a real order at a real terminal the game stopped about one run in six. (1) The render culling job reads a drawable's place in its tree without a null check or a lock. The mod made a bad entry by replacing the cuff link's copy on the partner's body when its owner's cuff changed model at a terminal: the gear mirror now knows a piece by where it hangs and leaves copies alone; a guard answers that read and mends the entry if it happens another way (the guard alone kept the game running live; the mending has not fired live). (2) The game appends deferred calls to an entity's queue with no lock, trusting that only the entity's own update group touches it; the partner body, a second entity of the player's kind, was updated beside the player and its code reached the player's entities, which corrupted the player's queues. The body is now joined to the player's update group with the game's own link call, so the two are updated in order: 14 runs in a row of the failing scenario without one guarded fault (before: 5 of 33 stopped). Guards for the second fault stay in as tripwires.

<a id="a-standard-order-one-player-takes-on-is-the"></a>
### A standard order one player takes on is the partner's too (opt-in `share_orders`, 2026-11-12)

The mod reads the game's order records, and when a standard order (the repeatable deliveries and collections) starts, is completed or is given up in one game it asks the partner's game for the same through the game's own mission requests. A partner who connects later is told what is under way. Main and sub orders are never shared: they move the story. Live, two connected copies (Episode 3 save): two orders started in one copy were under way in the other within a second and showed in its order display; one was then completed and one given up, and both games ended with the same states (success, failed). Each game makes its own cargo for the order, so the players do not yet carry one shared load: completing in one game completes in both, whoever delivers. Taking an order at a real terminal was then run live too (scripted keys through the game's own menus, two connected copies): one player took standard order no. 445 at the Lake Knot distribution centre, and when they headed out the partner's game had the same order under way; the partner saw "away" and "back" around the order cutscene. Handing in was run live as well: with the partner connected, the player carried the order's cargo to the Engineer's shelter, handed it in at the delivery terminal there (the game's own "Deliver Requested Cargo"), and the order was a success in both games. In that run the partner's game already had the order under way from its own earlier autosave, so what was shown is the completion reaching the partner; a mirrored order is saved by the partner's game like any other. Giving up was made with the mod's test command only. What each player is paid is unchecked, and each game still has its own cargo for the order.

<a id="a-long-jump-with-a-partner-connected-no-longer"></a>
### A long jump with a partner connected no longer crashes (2026-11-12)

When the player was moved 1.4 km in one step with a partner connected, the game took the borrowed body back for an event of its own and the next animation value the mod set for it went to a control that no longer existed: the game read through a null pointer (fault at `ds.exe+0x1a52b0e`, called from the mod). The mod now sets a control only while its entry is in the body's running network. Live, the same jump with the partner connected: no fault, the game ran on. The game's own fast travel is expected to take the same path and is untested.

<a id="one-shared-load-per-order"></a>
### One shared load per order (opt-in `share_order_load`, 2026-11-15)

With shared orders each game makes its own cargo for an order, so two players carry two loads. With this setting the game that took the order on for the partner removes the cargo it made (only cases lying in the world), and a case of the order that the taker puts down is made in the partner's game as the order's own cargo through the game's own cargo creator. Live, two copies: one took a standard order at the terminal; the other game removed its four cases and held none, the taker carried four. One copy: the creator remade a removed case as the order's cargo and the game refused a second one; an order stays under way with none of its cargo in a game. The hand-over (2026-11-16, two copies): the taker put one of the four cases down; the partner's game made it as the order's cargo (same unit and handle, same condition values, shown with the game's own label and "Carry on Back"); the partner picked it up and the taker's copy went; they carried it to the Engineer's shelter and handed it in at the terminal there (a partial delivery), and the unit was delivered in both games while the taker kept the other three. Found by that run and fixed: a handed-in case leaves the porter like a put-down, so it was sent to the partner, whose game made the delivered unit again at the delivery terminal; a case whose unit is delivered is now neither sent nor made. The taker then handed in their three cases at the same terminal and the order was a success in both games, with no cargo of it left in either. With `share_rewards` the facility's connection points ended equal in both (793; the partner's game, paid less for the order, added the 86 it lacked). Each game pays its own porter: the one who handed in three cases got 183 likes, the one who handed in one got 97.

<a id="connection-levels-rise-together"></a>
### Connection levels rise together (opt-in `share_rewards`, with `share_orders`, 2026-11-15)

Each mod reads every facility's connection points and level; when a facility's points rise in one game the new total goes to the partner, whose game is topped up to it with the game's own routine for a delivery's connection points. Totals only, never down, never zero, nothing sent back. Live, two copies: one point added to a facility in one game reached the other, which added the shortfall; both read 216, the other 71 facilities unchanged, nothing bounced. The level follows inside the same routine, up to the facility's level cap (a story fact): live, a facility at level 3 with cap 5 went to level 4 on one point and to 5 at its points cap, and a facility whose cap is 2 stayed at 2 with points for level 6 (the game keeps the points and gives the levels when the cap rises). A real delivery between two copies (2026-11-16): an order handed in by both players in parts left the facility at the same points in both games (see "One shared load per order"). Likes and porter grade are each game's own and are not shared: the two porters were paid 183 and 97 likes for that order.

<a id="mules-where-the-host-has-them"></a>
### MULEs where the host has them (opt-in `share_enemy_positions`, 2026-11-15)

The host sends the pose of the standing MULEs near either player five times a second (within 80 m, 100 m for one it already sends); the guest moves its own copy of a MULE with the actor's own teleport when it is more than 4 m off. Live, two copies about 60 m from a camp: 20 moves in 40 s, and the MULEs the host sent stayed within 0.5 to 4.1 m in twelve comparisons (before, the same MULE could stand a hundred metres apart in the two worlds). The guest's game gives its MULE another goal, so one the two games send different ways walked off and was put back about every 2 s, a jump of 4 to 5 m. With `enemy_position_goal` (opt-in, 2026-11-15) the guest instead writes the host's place into the MULE's own forced destination (what gives a MULE its goal was read from the executable and then in two running games, `mod/game_offsets.md`): the game's walk takes it within half a second and the MULE walks there. Live, the same two-copy scenario: 144 destinations taken and 4 teleports in 40 s where there had been 20, the MULEs within 0.1 to 4.6 m of the host's, no fault. A second run had a truck patrol in range and many MULEs standing: 170 destinations taken and 59 teleports (18 of the first 20 for the patrol's five riders), the MULEs compared within 1.3 m; so the gain depends on how many of them walk. It only works on a MULE that is walking: one that stands in a wait step or runs after somebody is still teleported. The riders of a truck patrol are not moved by the teleport at all (live: five of them 140 m from the host's, put there every second without effect); a rider is a child entity of its truck (read live 2026-11-16), so the host now flags riders and the guest leaves them alone, and any other MULE a teleport does not move is tried again later and later. Not done: truck patrols in the same place (each game's own), a standing MULE, what a MULE turns to when it arrives.

<a id="a-refused-module-no-longer-ends-the-game-and-a"></a>
### A refused module no longer ends the game, and a player can admit one (2026-11-15)

Under the allowlist a module that is refused when it is asked for is answered as a failed load and the game goes on (a third-party input method's DLL, which Windows loads into every process, used to end it); `strict` ends the process as before. A player can list exact `.dll` paths for one copy in `extra-modules.txt` in the copy's data folder. Live: with a valid list the game started and the entry was in the audit log; with a list the proxy does not understand it refused to start. Also from reports by an outside contributor: a loopback peer in the proxy's peer list is accepted (the launcher's one-copy and solo sessions ended the game at start), the game's own folder is admitted on the direct path, XInput's device interface is admitted for Xbox pads, each module is held loaded while its imports are patched, and the Windows-native (MSYS2) build needs no overrides.

<a id="many-sams-in-one-game"></a>
### Many Sams in one game (lab command `crowd N`, 2026-11-16)

Can a game show more than one other player? The lab command makes N more bodies exactly as the partner's own body is made (the game's entity creator, the in-place dressing, the porter's animation network, joined to the porter's update group) and drives each with the partner's animation controls in rings around them. Live, two copies in a distribution centre: 3, 10, 20, 40 and 80 extra bodies were all made, dressed and driven (none refused, none undressed), sat down together when the partner sat, were removed again on `crowd 0`, and neither game recorded a fault. The mod's own cost grew evenly, about 0.17 ms per body per tick (3.2 ms at 20, 6.5 ms at 40, 15 ms at 80). The frame counter in the screenshots, with two copies sharing one PC, read roughly 35 with none, 31 with 20, in the twenties with 40 and 15 with 80; that is one reading each at a small size, not a measurement. Not done: bodies of different players (each has the one partner's animation, gear only on the first), bodies on uneven ground, more than 80, and a long run.

<a id="other-players-through-the-relay"></a>
### Other players through the relay (opt-in `others`, `relay`, `relay_key`, `player_id`; 2026-11-16)

Besides the one partner, a game can show up to 32 other players, presence only. The players' own server (`coop-world --relay-port`) is told where each player is twice a second, tells each game who is near (within 150 m, until 200 m) and carries the datagrams of those pairs only; the mod runs one presence session and makes one body per player who is near. Live, one copy in a distribution centre, the relay on loopback and the stand-in tool `coop-swarm`: 5 and then 30 stand-in players walking a circle around the porter were all connected, each got a body, and all 30 were shown walking in a line around them (screenshot); the game ran on with no fault record and unchanged saves. Found and fixed on the way: sessions that dropped and reconnected all the time (the datagrams were stamped with a later clock reading than the session tick), and a game thread held for over 5 s when 30 players arrived in one tick (now one new body a tick). Two real games seeing each other this way: next row. Not done here: players leaving and returning, uneven ground, and a relay beyond loopback. Names over the others' heads and stand-ins that replay a recorded player's animation ran live the same day (next row). Built and tested without a game, not run live: the partner together with other players in one game (a fake-world test).

<a id="a-group-on-one-server"></a>
### A group on one server (config without `peer`; 2026-11-16)

A `mod.json` with no `peer` is a group config: no partner link at all, only the server (`server`, `relay`, `relay_key`, `player_id`, `others`), which must be on loopback or listed in the proxy's network policy. Live, two copies on one PC, each with such a config and the relay on loopback: both came online, each was told the other was near, made a body for them and drew their name over it with the game's own label ("Visiting Sam" in the screenshot); one walked and the other's game followed; no fault record, saves unchanged, three runs. Then 15 stand-ins (`coop-swarm --replay --with-animation`, replaying the animation one of the games had recorded) joined around the first game: it showed all 16 (bodies made 16, shown 16), four name labels at a time (the nearest), the stand-ins in different moments of the recorded walk; the stand-ins counted the game's animation samples arriving (2,800 in 54 s). The launcher's group flow (one player starts the server, any number join with a `DSG-` invite) is built and tested game-free and has not been seen on a screen or run with a game. Not done: more than two real games, two PCs and a server address beyond loopback, names for every body at once (lab command `tag all`, not run), a player leaving and returning. Gear and carried cases of other players (opt-in `others_gear`, `others_carry`; live once, 2026-11-16): with both on, in the same two-copy run with 12 stand-ins, the watching game made the visiting player's 7 gear pieces on their body (backpack, cuff, boots and the rest they wore) and their 11 carried cases on its backpack copy, and removed both when they left; the stand-ins send no gear. The screenshot did not show it clearly (they stood behind the porter); the mod's log is the evidence. Not checked yet: the game's deferred calls on other bodies over a long run, the culling guard with many copies, memory over many arrivals and departures.

<a id="boots-on-made-bodies"></a>
### Boots on the bodies the mod makes (2026-11-30, live on two copies)

A tester reported that the feet of the other player do not load at times. The game keeps the boots out of the body's art parts: the porter's inventory makes a separate boots entity, hung on the porter, whose boots component poses it from its parent's legs and chooses the boot parts from three state bytes the porter's equipment writes. A body made from the double's resource had bare trouser ends. Each made body (the partner's and every other player's, whatever the gear setting) now gets a copy of the porter's boots entity hung on it the inventory's way; the copy's state bytes are kept equal to the porter's, it is shown and hidden with the body, dressed like the porter's boots set when that changes, and removed before the mod removes the body (a body that went with its world takes its copy with it). Host tests `bootsOnBody` (double) and the boots-entity checks (gear), with mutants.

Live (2026-11-30, two copies, ep1): both games logged `BODY boots: a copy of the porter's boots is on the body` and `... the copy wears the porter's boots states (3 4 4)`; with the partner's body echoing the porter, the screenshot shows black boots on the made body, following its legs mid-step (before: bare trouser ends). Stopped cleanly, no fault record, saves unchanged, both slots verify. Group play (two copies, ep3-28h): both games gave the other player's body its boots copy (states `0 5 5`), each showed and labelled the other, no fault record, saves unchanged; the run's twelve stand-ins never connected to the relay (`all_others_shown` false), so many bodies with boots at once are not checked, and whether that failure predates this change is unknown. Two earlier attempts were not drawn and are recorded in `mod/game_offsets.md`: a copy without the state bytes (all boot parts off) and the boots art parts added to the body itself (they skin to a skeleton of their own). Not checked: a porter changing boots in play, many bodies at once.

<a id="a-partner-body-made-during-a-game-event"></a>
### A partner body made during a game event (2026-11-30, live on one copy)

A tester's report (v0.2.1, new game, after the first mission): past Resume Game, after the cutscenes and the lift up from the private room, the game crashed on a worker thread ("Worker 2"). The minidump's stack is the facial rig's mesh hierarchy build (`DSFacialRigComponentRep`'s `OnMsgBuildMeshHierarchy`) reading a freed static mesh. During a game event the game's resident double wears the event's clothes, and the mod made and dressed the partner's body from it then; those meshes were freed when the event ended, and the body's face was built from them when it was first shown. Now no body is made or dressed while a game event or cutscene is on, and only after about 3 s of play since one (`EventSettleTicks`; the event's flag can drop for a tick between two scenes); the resident double stands in meanwhile. A body made in play is kept through later events. Host test `ownBody` (double) with mutants `EVENT` and `EVENT_SETTLE`.

Live (2026-11-30, one copy with a stand-in partner, ep1 save at the first mission's completion): on the previous build the route (cutscenes skipped, private room, lift) crashed with the tester's stack, the body having been made during the private room's event. On this build the body was made about 3 s after the event ended, in the porter's clothes, shown at the top of the lift; the game ran 90 s more, stopped cleanly, saves unchanged. Not checked: two real players on this route.

<a id="the-first-story-orders-with-three-games"></a>
### The first story orders with three games (2026-11-30, live)

Group play, two or three copies on one PC on one loopback server, started from saves, cutscenes skipped, the porters moved between places by a lab command, deliveries made at the game's own terminals and markers.

Private room after Order No. 1: on the previous main build two of three games crashed ~2 s after the scene (three games; the other players' bodies made during it, `OwnBody::tick` called without the event from `others.cpp`); on the fixed build all three ran on and showed both others (one run). Delivery of Order No. 2: the previous build crashed all three games; a build with only the boots taken off crashed two of three; with the bodies away during events all three passed (others' gear off). With `others_gear` on (the launcher's setting) both games of a pair stayed on a black screen, also on the previous build; with the backpack copy left out they passed, and with the porter's backpack reference and two inventory names restored after a copy (`BackpackRestore`) two pairs and three games together passed. The three games then went on: the body carried and cremated at the incinerator (Order No. 3), three simultaneous voidouts at the BTs outside and the repatriations, the return scene and the private room after it, Order No. 3 completed in all three, about an hour, no crash record. Order No. 1 delivered at its terminal through the private room: two games, on a build without backpack copies.

Two-player link: the same delivery with two games and the partner's gear: gear and body off when the event started, made again about 3 s after it, both games in play 100 s later, no fault record (one run; the previous build was not run on the link here).

Cause of the delivery crash: the game re-dresses the porter and its own double and unloads the old outfit; bodies the mod made are not told. That this unload is exactly what faulted is inferred (the fault is in a worker drawing a freed part), not read from the crash. Not checked: a new game from the opening, the journeys between places, anything after Order No. 3, three games on separate PCs, the cost of making the bodies again after every event.

<a id="a-partner-body-that-cannot-be-dressed"></a>
### A partner body that cannot be dressed (2026-11-15, game-free tests only)

On a brand-new save the porter wears a one-part set, so the body made for the partner could not be dressed and was kept: gear and name label followed a body nobody could see. It is now removed and the game's resident double stands in until the porter is dressed. Not seen live: there was no prologue save to try it on.

A tester's report (issue #10, 2026-11-27, new game, end of the first mission) is the first time this ran: after the delivery cutscenes the world changed while the game waited on Resume Game. The wait for a dressed porter had been counted from the first world, so it had already run out and the body was made anyway on the first tick after Resume, before the porter or the double was dressed. It could not be dressed and was removed, and a second body was made 0.7 s later, while the game still had the first queued for removal. About 6 s later the game crashed on a worker thread: an access violation reading `0x578` at `0x296f4fe`, in the `MsgEntityUpdate` handler of `DSOdradekArmEntity` (message table `0x4be92c0`, handler `0x296cdb0`). The arm reads its parent's `DSPlayerController` (arm `+0x418`, looked up by `0x2978ee5`), and that controller's `+0x54d0` was null. Which body's arm it was, the removed one or the new one, is not established (no dump was read). Changes (game-free tests and mutants `WAIT_WORLD`, `REMAKE_SETTLE`, `DRESSABLE`; not yet seen live):

- Each world waits for its own porter to be dressed.
- When the wait runs out and neither the porter nor the resident double wears more than one part, no body is made. It could not be dressed and would only be removed, so the resident double stands in until there is something to dress from.
- After an undressed body is removed, the next one waits about 5 s (`RemakeSettleTicks`), so the queued removal finishes before a new body is made.

<a id="a-split-delivery"></a>
### A split delivery (`share_order_units`, on in the launcher, 2026-11-12)

The game keeps a delivered state for each cargo unit of an order. With this setting, a unit that goes to delivered in one game is marked delivered in the partner's game and the partner's own copy of that cargo is removed, so that what each player hands in adds up and the last hand-in completes the order for both. Live, two connected copies with order no. 445 under way: one copy's unit 1 was marked delivered with the mod's test command; the other copy marked its unit 1 and removed one of its four cargo records; both games ran on. The game does count units marked this way (one copy, 2026-11-12): with two of the four units marked delivered and their cargo removed, its delivery screen showed those two as delivered and the two carried ones as deliverable, and handing the two in completed the order. A really delivered unit's row also holds a packed word and the cargo's two condition values; the mod now sends those with the unit so the partner's row is the same as after a real hand-in. A real partial hand-in between two connected copies followed (2026-11-12): one player, carrying two of the four units, chose the game's "Make Partial Delivery and Continue" at the Engineer's terminal; their order stayed open with those two units delivered, and the partner's game marked the same two units delivered with the same packed word and condition values, removed its own two copies of that cargo and kept the two still owed. The whole split ran between two connected copies the same day: one player took order no. 445 at the terminal and kept two of its units; the other picked the other two up from the floor by the terminal (the partner's game puts the order's cargo there), went to the Engineer and made a partial hand-in; the first player's delivery screen then showed those two units as delivered, with their weights, beside their own two as deliverable; they handed their two in and the order was a success in both games. The launcher's play setup turns this on. Not run: a unit both players carry at once (only cargo lying in the world is removed from the partner's game), and what each player is paid.

<a id="bt-areas-follow-the-shared-rain"></a>
### BT areas follow the shared rain (with `share_environment`, 2026-11-12)

BTs are tied to timefall: the game makes a BT area active while its weather map is wet there. The rain the mod already shares from the host is that same map, so a guest standing in a BT area gets the encounter when the host has timefall. Live, one copy as guest in a BT area in clear weather (its 74 BTs and the catcher territory loaded on approach, none active) and the stand-in host reporting heavy rain: within a minute the game's own "timefall here" switch was on, the area was in its list of active BT areas, ten BTs 20 to 45 m away had the active flag, and Sam's scanner came up (read from the process, and a screenshot). Each game still simulates its own BTs: where they are, who is noticed or caught, and a boss fight are not shared; a caught or downed partner is only told (the notices).

<a id="a-guard-for-a-game-fault-seen-with-a-partner"></a>
### A guard for a game fault seen with a partner connected (2026-11-12, not confirmed live)

Twice in eight runs, with a partner connected and the player arriving at a delivery point with an order's cargo, the game hung: during its own arrival event its entity creation called a completion callback that had a target and no function (a worker thread jumped to address zero at the call in `ds.exe+0x22bdee0`, the main thread waited for it for ever). The same arrival without a partner was clean. The mod now answers exactly that fault (an execute fault at address zero returning to that one call site) by returning to the caller, and logs it. Why such a callback exists while the mod is in the game is not known, and the fault did not come back in the three runs made after the guard went in, so the guard has not been seen to act.

<a id="towing-a-floating-carrier-behind-a-vehicle"></a>
### Towing a floating carrier behind a vehicle (2026-11-20)

While a porter drives a truck or bike, the passenger key (J) hooks their nearest floating carrier within 8 m to the vehicle with the game's own link routine (the one Attach Carrier uses); pressed again it lets it go. Live in one copy: hooked at 3.7 m, followed the driven truck 92 m, let go. The carrier is one of their carts, so the other players see it where their game puts it.

<a id="timefall-shared-in-group-play"></a>
### Timefall shared in group play (with `group_enemies`, the server's `enemies` rule, 2026-11-20)

Each player speaks only for the ground under them: where their own game's weather map says rain, their mod says "rain" for that 500 m cell, again every 20 s while it falls; the server keeps it a minute. The others place the game's own timed rain influence at each wet cell within 1 km and renew it while it is said. Clear is never forced, nothing is placed during a game event, and a cell where the mod's own rain falls is never reported back. Live with two copies: the host's rain was said, the visitor's game placed it and its map turned wet (-1.13), nothing came back.

<a id="other-players-beyond-the-bodies-drawn-as-hud"></a>
### Other players beyond the bodies drawn, as HUD markers (opt-in `player_hud`, needs `player_map`; 2026-11-20)

The players the server lists on the map who are not drawn as bodies here get a marker in the game's own HUD list, added every frame through the list's sort call (no marker, entity or save record is made). Live: test markers drawn through walls at 12 m and 40 m with the HUD's "last known MULE" icon (kind 0x98, the one kind drawn at any distance and pinned to the screen edge off screen); the launcher turns it on for group play; the icon is a placeholder. Built, not run live: lab-only `puppet.map` options to draw the markers with another kind's icon without touching the game's markers (`hudicon`), to log the game's icon items (`hudicons`) and to put names over the nearest far players (`hudnames`).

<a id="pings-and-likes-in-group-play"></a>
### Pings and likes in group play (opt-in `group_pings`, keys B and L; 2026-11-20)

Built and tested without a game: B pings where the porter stands and L likes the nearest other player within 25 m, through the relay's broadcast mode (new types SIGNAL and SIGNALLED), not the server's events: the server passes a ping to the players near who are shown the sender (its place at most 300 m from them) and a like only to the player it names while they are near, shown the sender and within 50 m; at most one signal every 500 ms and 20 a minute. The others' games show a ping as a HUD marker for 30 s (a second set on the HUD markers' hook, the far players' placeholder kind 0x98) and an info-log line naming the sender, and give a like the game's own way (real likes, at most 3 a minute from one sender, 10 in all). Fake world through the real `coop-world` (`test_pings_group.py`, a mutant build) and 14 more mutants across the wire, the relay, the decisions and the config. **Live (2026-11-20, two games on one server):** the host's ping reached the visitor and its HUD took the marker; the host's like was given in the visitor's game; nothing came back. The first live run found the like dropped: the game's likes were looked for only when the first like arrived, and that like was lost while the search ran; they are now looked for as soon as the porter is in play. The launcher writes `group_pings` for every group game, and `group_orders` with the notice token (2026-11-20; tests, mutants GROUP_NO_PINGS, GROUP_NO_ORDERS). **B held (0.5 s) pings where the player looks** (2026-11-21): the HUD's own camera read in the HUD's job with the game's call (`0x3703ab0`), its ray to the porter's ground height, at most 290 m; built and tested without a game (fake world through `coop-world`, 3 mutants), not run live: which camera row is the view direction is logged, not known.

<a id="down-caught-calls-shouts-and-vitals-of-the"></a>
### Down, caught, calls, shouts and vitals of the players near in group play (opt-in `group_signals`, `group_shout`; 2026-11-20)

Built and tested without a game; not run live. No new message: the presence flags Down, Caught and Call every game already publishes become info-log lines naming the player for the others near (within 300 m: down, back on their feet, caught by BTs, got free, calling out; each player's own edges, up and free only after a told line, a call once every 8 s, at most 12 lines a minute, never the player's own); blood and stamina (the status component read live on 2026-11-19) and the heavy and off-balance states ride the presence's health and stamina bytes and show after the name on each tag; with `group_shout` a call within 80 m plays the partner path's voice call on the caller's body. The bodies' down, caught and resting poses were already shown. Fake world through the real `coop-world` (`test_signals_group.py`, a mutant build), 13 mutants of the decisions and a config mutant. A HUD marker on a player near while they are down or caught (the game's MULE "fainted" and "restrained" icons on the far players' kind; 2026-11-21): built and tested without a game (fake world through `coop-world`, 4 mutants), not run live. Not done: the scan for the players near; the launcher does not write it yet

<a id="blood-for-a-downed-or-caught-player"></a>
### Blood for a downed or caught player (opt-in `group_rescue`, key N; 2026-11-20)

Built and tested without a game; not run live; the launcher writes `group_rescue` when the player's `new_group_features` setting is on. Within 3 m of a player whose presence says down or caught, N offers them a quarter of this porter's maximum blood (SIGNAL kind 61 to that player only, within 8 m by the server's record). Their game gives it only while its own porter reads down or caught, at most one transfusion in 10 s from anyone, with the game's blood setter (`0x27400f0`, signature-checked, static research only), and answers (kind 62); only the answer costs the helper the same share, never below a quarter. Both info logs name the other player. Pulling a caught player free of the BTs' drag is not built: no routine of the game ends the drag from outside (`game_offsets.md`, "Blood for a downed or caught player"). Unknown until a live run: whether blood given to a porter who is down changes anything for them. Tests: `rescue_test.cpp` with 8 mutants, `CONFIG_GROUP_RESCUE`, the wire and the server's reach (`RELAY_RESCUE_REACH`), `test_rescue_group.py` (four fake-world games through the real server) with its mutant build

<a id="gestures"></a>
### Gestures (opt-in `gestures`, NumPad 1-5; 2026-11-21)

Built and tested without a game; not run live. Five variants of three player messages request the game's own `InGameGesture` action on the game thread, with pinned signatures. Refused while not in play, unreadable or busy, and beyond one every 2 s and ten a minute. The watch reports the observed type within 2 s; later observations cannot count as success. The existing animation mirror carries the flag, type, variant and entry pulses. Unit tests and eleven mutants cover the keys, guards, watch and mirror; a relay simulation with independent clocks and three mutants verifies delivery to two nearby receivers, completion, skipped samples and no animation at 100 m. The fake-world key test and event mutant cover dispatch, and the config mutant covers prerequisites. Gesture sources participate in the adapter build identity. The actual poses, cancellation and camera effects, native calls and animation on a real body remain unverified. Not in the launcher's group config; live steps in [Gestures](reference/features/gestures.md).

<a id="odradek-scans-shared-with-the-players-near-in"></a>
### Odradek scans shared with the players near in group play (opt-in `group_scan`; 2026-11-21)

Built and tested without a game; not run live. A porter's scan (their scan counter going up) is read 3 s after the pulse: the BTs it revealed (the porter's Odradek reaction points that pulse reached, sent by their locator UUIDs, the same in every game) and the cargo lying within the scanner's range (which cargo the game itself marked is not read), at most 32 marks, sent through the relay as a SIGNAL of kind 69 to the players near who see them. Theirs are told by name in the info log ("Ann scanned: 2 BTs, 5 cargo near you.") and shown as HUD marks for 20 s, a BT where the same BT is in this game. The game's own reveal of a BT or the terrain colours is not done from code: statically two calls with partly read arguments (`mod/game_offsets.md`, "Odradek scan", with the live experiment). Fake world through the real `coop-world` (`test_scan_group.py`, a mutant build), 13 mutants of the decisions, wire, client and relay mutants, a config mutant. The launcher does not write it yet

<a id="the-player-list-and-watching-a-player-in-group"></a>
### The player list and watching a player in group play (opt-in `group_roster`, hold O, [ and ]; 2026-11-21)

Built and tested without a game; not run live. Hold O (not Tab: the game binds Tab to its cuff links): the game's common telop lists the players on the server, near ones from the relay and far ones from the server's map list, with distance and direction (or "another region"), state (loading, in private room, down, caught, riding) and this game's ping to the server in the title; at most 32 players in eight-row pages (PgUp/PgDn). Far players are fetched independently of `player_map` under the server's map policy. While it is held ] and [ watch a player: their row and name tag marked, a "Watching Bob: 320 m north-east" line, a HUD marker at their place; Esc or release stops it. The camera is not moved: static research found no game path that makes it follow another body (`mod/game_offsets.md`, "Watching another player", with the live experiment for a camera turn). Per-player ping is not shown (the relay carries none). 18 mutants of the pure logic and a config mutant; fake-world oracle through the real `coop-world` (`test_roster_group.py`, a mutant build) added, execution pending. Not done: a live check of readability at 1280 x 720 and of the redraw; the launcher does not write it yet

<a id="the-group-story-display-story_panel"></a>
### The group story display (`story_panel`; 2026-12-04)

Built and tested without a game; not run live. The order strip and the group panel are the game's own HUD text (the technique the native-UI probe proved in the game: our own `HUDText` made with the element factory, listed as a top-level draw item, hidden then shown, text set through the game's setter, the pause-menu layer, `<ds-ficon name=actc_Decide>` and `<color name=...>` markup; see `mod/game_offsets.md`). Game-free: `hudtext-test` (layout, escaping, diffing, rebuild on a new canvas, element cap; 10 mutants), `storypanel-test` (the rows of every golden group story state, when each is shown; 10 mutants), `test_storypanel_group.py` (one fake game replaying the goldens: the strip, the held panel, cutscene and death hiding, decisions with countdowns, the key held, the feature off; 4 fake mutants), the config unit test (2 mutants) and the launcher's tests. Unknown until a live check: how the text looks at 1080p and 1440p, whether the strip overlaps the game's order tracker, what the HUD does during cutscenes, loading and photo mode (nothing is drawn while the mod's facts say so, but the HUD update must run to hide), and what a reload does to the elements.

**2026-12-07, game-free.** The HUD text runs on `mod/ui_native.h` (the game's calls, their pins, the readers and the HUD tap), so the native-UI probe is built only into lab builds: `make -C mod ui-native-test` (4 mutants), `hudtext-test` (11), `storypanel-test` (11), `storycards-test` (9) and `uiprobe-test` (25) pass; a release `mod.dll` links without the probe. Not run live since.

First live run (2026-12-04, one copy, replay of the recorded states): the rows were drawn in the game's font with the yellow colour, held F4 added the panel rows, the game survived; every row sat at the top-left edge on top of the others, because the game's layout gives an element with no parent an identity transform and ignores its position. Live since (sp3 to sa1): the text in a layer of our own is placed and readable at size 14, one element per row at a 34 pixel step (`<br>` blocks collided), shown in play only (under the pause menu it drew dimmed and sliced, so it is hidden there).

### The lab interpreter's verb table (2026-12-08)

Game-free; not run live. The `puppet.cargo` lab interpreter left `tickOnce` for `mod/mod_runtime_lab.cpp`; `mod/labverbs.h` routes a line by its first word to the handlers that read it (a line is parsed once per handler, not by 47 chained parsers). `make -C mod labverbs-test` (3 mutants: the second word decides, a prefix match, an unknown verb reaching every handler) checks each word once, the order and the refusal of an unknown verb; the fake and Windows builds compile, and every verb the debug menu, the job actions and the kit send routes. Live checks not run: a kit probe driving `puppet.cargo` verbs (for example `list 0`, `rain 60`, `mstate`, `catcherat_end 101`) must answer as before.

<a id="carrying-another-player-in-group-play"></a>
### Carrying another player in group play (opt-in `group_carry`, key H; 2026-11-21)

Built and tested without a game; not run live. H within 3 m of a player who is down or caught asks to carry them through the relay (SIGNAL kinds 73..76: ask, accept, end, the carrier's hold every 8 s; the server passes an ask within 8 m, the rest as a like); their game agrees only while its own porter is down or caught, and holds the porter 0.35 m behind and 0.25 m above the carrier with the passenger code's hold at a place, moved every tick and frame; the carrier's game draws the carried body at its own back. H again on either side ends it; so do a game event, the other gone 3 s, no hold heard for 20 s; lost messages heal (each End twice, a late accept or a stale hold answered with an End). Info-log lines on both sides. Fake world through the real `coop-world` (`test_carry_group.py`, a mutant build), 15 mutants of the decisions, a relay mutant and a config mutant. Not done: whether the game holds a dead, collapsed or dragged porter at all (live step), the body attached to the carrier's `HLP_DeadBody` helper (a live experiment, `mod/game_offsets.md` "Carrying another player"); the launcher does not write it. H is also the hand-over key: with both on, each press goes to carrying when a player near is down or caught or a carry goes on, to the hand-over otherwise (`test_carry_group.py` route, mutants CARRY_KEY_ROUTE, CARRY_KEY_GREEDY and a mutant build)

<a id="one-colour-per-player-in-group-play"></a>
### One colour per player in group play (opt-in `player_colours`; 2026-11-21)

Built and tested without a game; not run live. **Partial: no colour is drawn in the game yet.** The server gives each account the next of 8 colours (contrast at least 3:1 on black and on white) in join order, keeps it in the world file with the player's relay id, and lists the players the relay placed in the last 5 s at GET `coop/colours`; chat lines carry the sender's colour. The launcher's Settings, **Your colour** (Automatic or a palette name), goes with the notice-token request at sign-in. The mod reads the list every 5 s, logs each change (`COLOURS ...`) and hands the colour by relay id to the name tags, chat and ping lines and the player list, but the game adapters have no tint control: no RGB field or setter is established for hologram names, the info log's colour byte is an index into an unknown table, and the map icon's +0x3c is alpha (`mod/game_offsets.md`, "Player colour rendering limits"). World and mod tests with 13 mutants, a launcher mutant and a config mutant; a fake-world test through the real server (`mod/test_colours_group.py`: one roster in both games, each ping line in its sender's colour) with a mutant build. The launcher writes `player_colours` for group play with a notice token (mutant GROUP_NO_COLOURS).

<a id="what-many-players-cost-measured"></a>
### What many players cost, measured (2026-11-20; one copy, a fast PC, 15 s frame windows)

0 others 112-117 fps. 16 drawn bodies 73; 32 drawn 42-44; 64 or 128 near (32 drawn) 39-41: the mod's cap holds. 300 structures from the server cost ~10 fps; 200 crates ~15, 600 asked (368 made) ~45. Of a body's cost: hidden bodies are nearly free (107-112 with 32 hidden); joining every body to this porter's update group (`body_update_link`, the guard for the deferred-call corruption) is most of it (32 not joined: 79-83 fps); shadows off +4..8, cloth simulation off +2..4; the bodies' update rate and lowest detail level change nothing. The 170-380 ms stall when a body was made was the mod's own (the code signatures were scanned again for every body): now once per image. Players choose how many others are drawn as full bodies in the launcher's Settings (0..32, default 15). Built from these, not run in a game yet: bodies beyond 30 m (`body_detail_metres`) cast no shadow and run no cloth simulation, the game's own values back when they come near (5 m margin); hiding beyond a distance is there and off (`body_hide_metres`; a hidden body is a far player on the HUD); [Bodies far away](reference/features/others.md#bodies-far-away).

<a id="release-proxy-name-avrtdll"></a>
### Release proxy name `avrt.dll`

The proxy also builds as `avrt.dll`, a DLL the game imports but does not ship, so an install never replaces a game file. Live in a test copy (game's own `d3dcompiler_47.dll` untouched): loaded at startup, the mod started, the game reached gameplay. Without the launcher's ticket or an explicit test environment the release proxy does nothing, so a game started from Steam runs untouched.

## Running the game-free tests fast

For contributors. `make test` runs every game-free suite one after the other. These targets run the same tests side by
side and skip suites whose inputs have not changed. None of them starts the game.

| Command | What it does |
|---|---|
| `make test-par JOBS=3` | Every unit (one mod or world test target, one step of `test-base`, the core and the launcher suites), `JOBS` at a time. The files the units share (fake.so, the server, the swarm tool) are built once first. Prints one line per unit and a summary; exits 1 when any unit failed. |
| `make test-changed` | The same, only for the units whose own inputs changed since they last passed. Prints each suite as RUN or SKIP with the reason, then how many units of each changed suite run. `FORCE=1` runs them all. Every run of `test-par` and `test-changed` records each unit that passed and each suite whose units all passed. |
| `make test-quick` | `make test-changed` with `MUTANT_SAMPLE=0.2` (mutant sampling, [mod/mutants.py](../mod/mutants.py)). A sampled pass is recorded as sampled and never covers a full run. |
| `make test-mod SHARD=2/4` | One quarter of the mod's tests ([tools/make_shard.py](../tools/make_shard.py)); CI uses it. |

`TEST_WRAP="command args"` puts a command in front of every build and unit, for a limiter of heavy jobs. `JOBS`
defaults to 3; units start only while 3000 MB of memory are available (`TEST_PAR_MIN_FREE_MB`), and `MUTANT_JOBS`
defaults to the machine's threads divided by the units running (2 to 8). Units run longest first, using the times of the last runs
(`~/.cache/openstrand/testtimes.json`). Each unit's output is in its own log; the summary shows the end of every
failed one.

**Parts.** A test that runs long is split into parts so the units can spread over `JOBS`: the launcher's `test` rule lists one
target per Python test and one per stage of `launcher/test_mutants.py` (`make -C launcher launcher-mutants-core`), the world's
mutants run as eight shards of the flat mutant list (`python3 world/test_mutants.py 3/8`), the mod's game thread tests are
`game-thread-test-N` (13 parts, its mutant sweep `test_game_thread_mutants.py i/4` in four of them) and the case ledger's
fake-world test is `pytest-cases_group-PART` (`PARTS` in `mod/test_cases_group.py`, each part runs its properties and mutant
runs side by side). Two checks run with them: `game-thread-test-parts` (`mod/test_game_thread_parts.py`: no recipe line in
two parts, no two parts writing the same mutant files, each part builds what it runs, every sweep shard once) and
`pytest-cases_group-parts` (every property and mutant run in exactly one part). The old target names remain and run every
part (`game-thread-test`, `pytest-cases_group`, `launcher-mutants-test`); test-par runs their parts as units instead.

**Isolation.** Units run in one checkout at the same time, so no test may use a fixed port, a fixed temporary path or a
build output another unit writes. Ports come from [tools/testports.py](../tools/testports.py): a random port in
20000-29999 (or from `TEST_PORT_BASE`), claimed with an exclusive lock file until the test process exits, checked
free for TCP and UDP. Binding to port 0 and closing the socket is not enough: the kernel can hand the same number to
the next caller before the first has started its server. The launcher and VPS tests that use the group port range
(49100 and up) claim the same way. Temporary files use `tempfile`; each mutant sweep has a prefix of its own under
`build/`. A new test follows the same rules, and a new world test is added with the `wtest` macro in
[world/Makefile](../world/Makefile).

**Cache.** [tools/test_cache.py](../tools/test_cache.py) gives each suite (base, common, core, redirect, dist, mod,
launcher, world) a key: the names and content hashes of every file under the paths the suite reads (tracked or untracked
and not ignored, uncommitted edits included), the compiler, python and node versions, and `MUTANT_SAMPLE`,
`MUTANT_SEED`, `MUTANT_BASE`. The paths are in `SUITES` in that file; they are generous on purpose (a suite that
starts reading another folder gets it added there). A pass is recorded in `~/.cache/openstrand/testcache`
(`OPENSTRAND_TESTCACHE` overrides it), and only after every unit of the suite passed.

Inside a changed suite each unit has a key of its own (`unit_keys` in the same file): its commands as
`make -n -B` prints them (the target and all its prerequisites as if out of date, recursive makes included), every source
those commands name closed over C/C++ includes (`"x"`, and `<x>` against `-I` folders), Python imports and path literals,
and the suite's data files (anything but C/C++, Python and Makefiles under the suite's paths), with the same tool versions
and settings. A unit whose Python lists code folders (`glob('*.cpp')`, `iterdir`, `os.walk`, `git ls-files`: the audits)
takes every file of its suite instead. A test edit therefore reruns only its own unit, a header edit the units that
include it; a source of `mod.dll` still reruns every fake-world test, since each one loads a build of all of them. The
shared build before the units builds only what the units that run need.

**Compiler launcher.** Every mod build goes through [tools/objcache.py](../tools/objcache.py): each source becomes an
object cached by its compiler, flags, the macros it mentions and the content of every header it read. The runtime parts
and `mod.cpp` start with `runtime.h`, which starts with `mod/runtime_headers.h` (every header the runtime reads); the
launcher precompiles that header once per flag set (`OBJCACHE_PCH` in `mod/Makefile`; `OBJCACHE_PCH=` compiles without
it) and caches it the same way, so an edit of any header it holds rebuilds it, and the objects made with it list its
headers as their own. The binaries are byte for byte the ones built without it (`mod.dll` and `fake.so` compared).

The Makefiles of the mod, the server, the launcher and the proxy call it with `--deps`: beside each binary it writes `build/X.d`, a make rule with every file the objects
read, and the Makefiles include those. An edited header, however deep, so makes every binary old that read it; a header
that is gone does too. Rules name sources only. Before, 56 hand-kept lists said which binary read which headers, and an
edit of a header no list had left an old binary that passed for a new one. What has to be generated first is still named
in the rule, and `tools/test_objcache.py` finds a rule that forgets it. The launcher that runs the command as it stands
(on Windows, or with `OBJCACHE_OFF=1`) writes the same file from the compiler's `-MM`; `OBJCACHE=` writes none, and every
binary is then made again each time. The wire identity (`mod/build_id.py`) follows the includes as well: 885 sources,
where the lists had 820.

> **2026-12-26.** `tools/test_objcache.py`: a small make project (a header behind a header, one of a second source, one
> that nobody reads, one that is gone) with the launcher and with the command as it stands, all eleven mutants killed,
> four of them for this. A build from a fresh copy of the sources (`fake.so`, tests of the mod, the launcher and the
> server); an edit of `scenerykinds.h` makes `lamps-test` and `arena-test` old and nothing after that. The commands of all
> 495 units of the suite are the same in a tree with built files and in one without.

> **2026-12-07, one PC under load (another full test run beside it).** One member added to `Runtime` (`runtime.h`,
> 18 runtime parts recompiled): `fake.so` 168 s of compiles without the precompiled header, 120-126 s with it (wall
> 24-33 s -> 22-30 s); `mod.dll` (MinGW) 214 s -> 166-184 s (wall 58-64 s -> 41 s). One runtime part edited
> (`mod_runtime_cutscene.cpp`): `fake.so` 15.9 s -> 8.8 s of compiles (wall 12.8 s -> 7.3 s), `mod.dll` 17.1 s -> 11.4 s
> (wall 12.1 s -> 9.2 s). The wall time of a header edit is set by the longest part, `mod_runtime_tick.cpp`.

Each `pytest-*` target in `mod/Makefile` builds only what its test uses: the built files on its command line and the
fake builds (`fake.so`, `fake-*.so`) and `build/coop-swarm` its scripts name. A new mutant `.so` named in a test needs
only its build rule.

> **2026-11-29, game-free, one PC (16 threads, 15 GB), `make test-par JOBS=3`.** 189 units (all suites), warm build
> cache: 15.9 min wall, 47.6 min of unit time, 189 passed, run twice with the same result (the first run built the 229
> shared mod files and 52 world files in 9 min, once). `make test` on the same suites took about 105 min. The longest
> unit, the jobs world test (413 s), is now the floor. Group tests that ran side by side with up to 7 other tests used
> their own ports and temporary folders and showed no collisions.

## Suites, research runs and open checks

### Boss and room research

The [research register](verification/offsets.md#boss-and-room-research) records the first one-copy checks: the
private-room exit and landing, the titan recreated outside its replay with its arena held, and Cliff's soldiers. These
are research commands, not player features. Later live runs settled what those checks left open: the titan and the
whale fight in the open world ([Arena scene load](#arena-scene-load)), Higgs, Cliff and the soldiers are placed in the
open world ([Higgs and the WW1 soldiers](#human-bosses-streamed)), and bosses are placed and released at will
([Titans and whales at will](#bosses-at-will)). Still unknown live: a Higgs or Cliff fight against the porter.

> **2026-11-24, live, one copy.** The keep route for the human bosses: soldiers kept from Cliff's Boss Battle replay
> (71 objects) survived Higgs's replay and the loads; Higgs kept from his replay (156 objects). In the first run the
> porter was killed in the Higgs fight before the keep was finished, and the keep was refused ("needs a loaded
> world"); with a faster keep, after the save load the mod made 4 soldiers (each with its weapon) and Higgs (his lines
> played) in the open world, beside 6 titans on hold, with no fault and the saves unchanged. Result: passed. The open
> world without a replay is recorded under [Higgs and the WW1 soldiers](#human-bosses-streamed).

### Arena plan inventory

2026-11-24, game-free: `arenaplan` reads titan/whale mission resources and their scene/fact references from fake
memory, rejects missing reads and changed roots, and leaves the fake world unchanged on successful inspection.
All 11 protection mutants fail their oracle; the debug-menu suite passes with both command entries. The mod DLL
and both proxy DLLs cross-build. No game was run. The
[research reference](../mod/game_offsets.md#direct-arena-loading-inventory) records the binary-proven activation
exports.

### Arena scene load

2026-11-24, game-free: `arenascene` reads the scene manager, the arena's scene with its ancestors, children and
streaming links, the mission's large scene and the catcher territory from fake memory and writes nothing.
`arenaload` by Location links and requests the mod's own streaming reference only after every check and unlinks a
link that is not the arena's; `arenaloaded` sets the record and lists the territory once the fake collection holds
it and reports complete only with the body data; `arenaunload` gives back exactly what was set, in order. The scene
route (`arenaload .. scene`) keeps its checks. `arenaload .. template` takes the file's own territory object, only
when asked and only a single one. All 39 protection mutants fail their oracle; the debug-menu suite passes with the
ten entries; the mod DLL and both proxy DLLs cross-build.

2026-11-24, live, read only: `arenascene` in the open world and inside the titan and whale replays. The open world
registers neither arena scene nor the missions' large scenes; each replay runs in an area of its own and links the
arena's objects by a level-data Location. `arenaload titan` by Location in the open world: the link and the request
were accepted, the file loaded with 33 objects, none of them the territory a replay shows (the file holds its
template), and `arenaunload` gave everything back without a fault. No territory has been listed from a file. The
[research reference](../mod/game_offsets.md#arena-scenes-the-scene-tree-and-loading-one-where-the-player-is) has the
readings, what was read in the executable and the live sequence.

> **2026-11-24, live (reported check), one copy, an ordinary open-world save (no private room, no replay, no save
> load).** `arenaload titan template`, then `arenaloaded` until complete: the titan arena's objects file streamed by
> its Location, the file's own territory taken, the mod's scene record set and the territory listed the game's way, the
> unit and body data loaded, `catcherkeep 3`; `catcherfar 1185 295 149 3` made the titan (its parameter resource set,
> LOD 2). It came onto the porter, hurt them (blood 1000 to 985) and killed them: Game Over after about 46 s. The whale
> (`catcherfar .. 2`) the same: it hunted the porter and killed them. In an earlier run of the same day `bosshit 5`
> took the titan from 200000 to 190000, `catcherat_end 107` ended the fight, `catcherfar_drop 0` and `1` and
> `arenaunload` gave everything back, with no fault. After a Game Over, `arenaunload` and `bosshit` were refused
> ("world/room unavailable or loading"): what the mod held was left across the Game Over and the reload. Result: the
> direct load and fight passed for both bosses; the cleanup after a Game Over is unknown live.

> **2026-11-24, game-free.** Titan and whale traps of jobs (`job_arena_bosses`): the driver (`make -C mod
> bosstrap-test`, 5 mutants), the runner and the glue (`jobs-test` `arenaTraps`, 3 more mutants), the entry check after
> a load (`arenaload-test`, 1 more mutant), the give-back of one type (`spawners-test`, 1 more mutant) and the fake
> world through `coop-world` (`test_jobs_world.py bosstraps`: preload, fight, beaten, release in order; a Game Over and
> its load with no end for the old fight; abandon; a convoy whose titan is never offered; mutant build
> `fake-arena-trap-offered.so`). Passed. Not run in the game: the job wiring (preload, the trap's fight, the
> boss's life read by actor id, every release path, the cleanup after a Game Over and its reload), the convoy.

> **2026-11-24, live, one copy, a job's titan trap lost on purpose (the porter killed near the titan).** On f2cfa66
> the trap's fight was ended by its id before the load ("ended before the load (titan, fight 1)"), but after the Game
> Over's load the game crashed reading `+0x70` at `ds.exe+0x235e9ae`: the released titan's entity stays in the world
> until the load's teardown, and its `MsgPrepareForRemoval` reads child references the teardown has cleared. On
> 5aec0f2 the mod's removal of the entity was refused by its own guard (it expected the base world's vtable) and the
> same crash followed. On 1300a51 (the guard reads the derived world's vtable): the titan's entity taken out of the
> world, its 3 children's references cleared, Game Over, load, no crash, no fault, saves unchanged. Result: passed for
> a lost trap. Not run live: a beaten titan trap, the whale trap, the convoy.

<a id="several-bosses"></a>
### Several bosses at once

> **2026-11-24, game-free.** [Several bosses at once](../research/multiple-bosses.md): the census and its rules
> (`make -C mod multiboss-test`, 8 mutants); keyed `catcherat` / `catcherfar`, a shared territory never moved again,
> `catcherat_end 2 ID` to one id, commands 1 and 4 refused with two fights, the keyed drop and the give-back held while
> `C+0xc0` names the data, a world change forgetting keyed fights (`spawners-test`, 12 more mutants); per-boss arena
> loads with `pool N` raised, read back and written back, `arenaunload` held by `C+0xc0` (`arenaload-test`, 4 more
> mutants); two arena traps watched and beaten by their own fights (`jobs-test`, 2 more mutants); the fake world
> through `coop-world` (`test_jobs_world.py twoboss`: a titan and a whale from one trigger, each at its place,
> beaten one after the other, both given back in order). Passed. Not run in the game: every live step of the
> research's plan (two quads in one BT area, a titan and a whale, two titans from one unit, the job with both).

> **2026-11-24 and 2026-11-25, live, one copy, through the boss API and the spawn registry.** Six titans from one
> unit pool of 6, three whales at once, and three titans with a whale and an octopus, each read at its own place
> ([records](#bosses-at-will)). Result: passed for these. Not run live: keyed `catcherat` fights in one BT area, the
> titan and whale traps of one job.

<a id="human-bosses-streamed"></a>
### Higgs and the WW1 soldiers streamed by Location

> **2026-11-24, game-free.** [Human bosses streamed by Location](../mod/game_offsets.md#human-bosses-streamed-by-location-humanload):
> `humanload` links and requests the files by Location, `humanloaded` finds the unit resource among the files' objects
> and their references, registers only complete weapon parameters, raises the pool before the unit is made and reads
> it back, hands the unit to `higgsat` / `warriorat` as a streamed keep, `humanunload` gives back exactly what was set,
> nothing of an old world is written, the probe writes nothing (`make -C mod humanload-test`, 16 mutants); several Higgs
> from one pool and the streamed keep refused by restore and drop (`higgs-test`, 1 more mutant). Passed. Not run in the
> game: the files are not known yet (the read-only `humanscene` in replays 34 and 36 names them), and nothing after it.

> **2026-11-24, live, one copy in the open world (no replay).** `humanload soldier` with a pool of 8, `humanloaded`
> until loaded, `warriorat 4` made 4 soldiers, `humanunload` gave them back. `humanload higgs` loaded, but `higgsat`
> refused: the Higgs assault rifle's weapon id named no weapon parameter (his weapon component would fault).
> `humanload cliff` loaded the files with no Cliff locator among their objects, and `cliffat` refused. 23 checks, no
> fault. Result: soldiers passed; Higgs and Cliff refused with their reasons.

> **2026-11-24, live, one copy.** Higgs with stand-in weapons (the enemy assault rifle's parameters registered under
> his weapon ids): made in the open world; first gone by his release, then released as one live Higgs. Cliff, with his
> locator found five levels deep in the WW1 area file and their rifle's parameters registered from it: `cliffat` made
> and released them and the files were given back; `spawn cliff`, `cliff_ww2` and `cliff_vn` passed through the
> registry. Result: passed.

> **2026-11-25, live, one copy.** Higgs with his own weapons: his assault rifle and knife and their projectiles found
> in the beach area file (2386 objects) and registered, no stand-in; made, released, unregistered. A Higgs placed below
> rising ground fell through the world (height 151 to -4149 in 40 s) and a later spawn crashed the game (read
> `+0x154` at `ds.exe+0x2fd8a6b`); a guard then released him at the fall without a crash, and with Higgs placed 4 m
> above their point they stayed up. Result: passed after the fixes.

> **2026-11-26, live, one copy, the automated live matrix.** On 794e80d a Higgs spawned 0.7 s after his release reused
> their id and actor and crashed the game (`ds.exe+0x2fd8a6b`); `cliff_ww2` the same (`ds.exe+0x2213444`); a roaming
> Cliff stood 1213 m off. On d757ede: Higgs respawned with no crash and two Higgs were alive, but his `hold` did not
> hold (he walked 28-30 m to the porter; `hold` is refused for Higgs since), a despawned group read alive, and the
> first `spawn cliff` crashed the game. On 6941507 the second Higgs's release was refused ("ObjectUUID is not in the
> game's locator set") and the next `spawn cliff` crashed the game (write at `ds.exe+0x2fd62e9`). On 38ef031 (one Higgs
> at a time): 10 of 10, Higgs roaming, on his ring and respawned, a second refused, Cliff of each era at his point
> (0.0 m), Cliff respawned. On 9416495 (each Higgs his own unit and locator id): two Higgs alive, two Higgs then Cliff,
> three cycles of three Higgs. 12 of 12 with the patrol-path rows, no fault record. Result: passed.

<a id="bosses-at-will"></a>
### Titans and whales at will

> **2026-11-24, game-free.** [Titans and whales at will](../mod/game_offsets.md#titans-and-whales-at-will-bossapi): the
> Director against a fake executor (one load with the group's pool, no reload while one of the kind lives, whales one at
> a time with the controller check, a refused spawn retried then refused, releases retried, another world forgetting
> every boss and giving the load back), the whale controller fix on fake memory, the lab lines (`make -C mod
> bossapi-test`, 9 mutants); the keyed-fight and pool bound 64 (`multiboss-test`, `arenaload-test`). Passed. Not run in
> the game.

> **2026-11-24, live, one copy (625b7e0), godmode on.** `bossplace titan 6 hold`: a pool of 6, six fights, each titan
> 13-15 m from its point; `bossrelease` gave every fight and the arena back. `bossplace whale 3 roam`: three whales
> fought at once (pool 3) and were released cleanly. The whale controller fix found no
> `DSStrandObjectControllerComponent`; the whales worked without it. No fault. Result: passed.

> **2026-11-24, live, one copy, titans among 29 stand-ins.** With one path shared by every titan, ten titans walked
> together into one bunch. A hold of their own (a 9-node 2 m ring per titan, through its move helper's
> path) first did not attach ("no AIIndividualComponent on the entity"); the titans walked onto the porter and the
> Game Over followed; the mod ended all six fights by id and the copy was stopped before any load, with no crash. With
> the AI component found by the game's type-id range (dc67fac): six titans each on its own route, 5-15 m from its point,
> the nearest two 22.9 m apart; the six bodies removed on cleanup; no fault. Result: passed.

> **2026-11-25, live, one copy, three whales on hold near the porter.** A hook on the whale's fetch of the
> porter's place: the whales went 500 m north, then onto the porter within about 2 min. Putting a held whale back at
> its anchor when more than 120 m away: put back once (mid-air), then no whale actors once the porter was 300 m away,
> and the arena's give-back stuck through `bossrelease` (fixed: game-ended fights released); a second run: put back
> every 2 s, but the whales ended on the porter. The whale's own OverridePosition: the whales stood exactly on their
> anchors at the second read, then their attack pulled all three to the porter. With the whale mover clamped to 80 m
> of the anchor (f923087): three held whales on their anchors for 90 s, then at the clamp's edge, no catch. No fault in
> any run. Result: the hold passed within 80 m.

> **2026-11-25, live, one copy: the octopus and the quad on hold.** A clamp in the locomotion mover: refused ("no
> LocomotionMover"), both went to the porter. A clamp at the entity-position setter: the quad "held" but still circled
> the porter; the octopus stood at the same place, about 20 m from the porter, wherever it was asked. Placed at its
> point: the quad held exactly (no move over every read). A clamp at the octopus's actor setter, 10 m radius: the
> whale, the octopus and the quad each within 10 m of its point. The quad's fight ended when the porter left its
> territory (140 m); with held bosses' territory kept at 400 m it held. Result: passed.

> **2026-11-25, live, one copy: instant despawn and bosses together.** Two titans, a whale and a quad despawned in
> 62-66 ms, the boss census empty, their territories back 50-304 ms later; spawned again at the same points they were
> ready in 188-239 ms. An octopus after a ghost preload was never placed (fixed the same day: ready in 205 ms and held).
> With the arena's unit pool at 1 only one of three titans was in the world while the registry counted three; with a
> pool of 8, three titans, a whale and an octopus were in the world together (read at their places), and `scenefog off`
> cleared the sky. No fault. Result: passed after the fixes.

<a id="spawn-registry"></a>
### Spawn registry: every boss and enemy at will (`spawn`, `spawned`, `despawn`)

Reference: [spawn registry](reference/features/spawn-registry.md). Until a fix on 2026-11-25, `spawned` counted bosses
still queued behind their arena load as alive; boss counts below before that fix are the registry's count.

> **2026-11-24, live, one copy.** `spawn octopus 1` (the first octopus at will), `quad 2`, `titan 3 hold`, soldier
> groups by tag (`despawn` of one tag left the other group), `soldier_ww2 3`, `soldier_vn 3`; each
> despawn gave the files back. 29 checks, no fault. Result: passed.

> **2026-11-24, live, one copy.** `btat gazer`: a first gazer was gone by its release (made without the area's
> settings); with them it stayed 60 s and its release was verified. `muleat` made a MULE and a Demens at points away
> from any camp; their release crashed the game (every mod locator had id 0, so a second release ran past the game's
> list); with an id per locator, MULE 2 and Demens 1 were made, released and dropped. `jellyfish 3`, `soldier_afg 2`,
> `gun_demens 2`, `gun_ww1 2` (after a crash with no weapon parameter: its weapon now comes from the body data), a
> launcher with gas shells and the WW1 tank passed. `mule_friendly` crashed the game at its drop (execute at 0 on a
> worker thread); with the friendly MULE pools kept until the world changes, spawn, despawn and 60 s after passed. The
> first ghost route crashed the game (a job thread read a curve with no keys) and the ghost was refused again.

> **2026-11-24, live, one copy, a job through the server.** A Strandbox job of format 2 with spawn traps per stage.
> A first run passed a format 1 job unchanged and the format gate, but the test had put the porter below the ground.
> On real ground: soldiers 3; titans 2 on hold with a quad 1; `soldier_ww2 2`; each group alive, then despawned at its
> stage's end. 20 of 20 checks, no fault. Result: passed.

> **2026-11-25, live, one copy.** `plane_ww1 2`, `launcher_b`, `plane_ww2`, `plane_vn`, `launcher_vn` and
> `launcher_ww2` 2 each passed. `tank_ww2`, `gun_ww2` and `gun_vn` found no such unit (the census agrees) and were
> removed. Soldiers of all four eras, 3 each, with the tank and `plane_ww1`, alive together and released (earlier only
> one era at a time: one load per unit resource since). Result: passed.

> **2026-11-25, live, one copy: hands and the ghost.** `btarea` at a real BT area made it active (74 gazers), but no
> hands came while the porter stood in it; a crowd the mod asked for was made and never shown. Walking the porter
> through the gazers set off the game's own chain (a gazer hunting, the crowd attached, the porter caught). `huntnear`
> moved a hunting gazer from 20 m to 2 m: the crowd attached, the porter was caught and, with godmode off, killed;
> Game Over, no fault. `spawn hands` in the BT area then moved a hunting gazer from 40 m to 2 m of the point and was
> released; outside a BT area it is refused ("hands need a BT area"). `spawn ghost` twice at the same point, godmode
> off: both grabbed the porter and cleared, and the cleared sphere at the point was taken out each time. Result: passed;
> every kind is spawnable, none refused.

> **2026-11-25, live, one copy: counts.** 30 soldiers alive (pool 60, 118 fps). 20 MULEs and 20 Demens crashed the
> game on two worker threads in the weapon component: the game has 288 weapon slots for every armed body, 2 per MULE.
> Paced against the slots: 20 MULEs and 20 Demens (free slots 115 to 35); 40 soldiers and 40 MULEs at once (115 to 25,
> 125-130 fps, back to 115 after the release). 40 gazers, 30 jellyfish, 10 titans on hold and 6 quads at once, all
> released. With the mod's overflow pool of weapon slots, 80 MULEs and 40 Demens crashed the game (a job-thread write):
> the MULE manager's actor pool of 256 was full. With `mule_actor_pool` patched at start-up (494): 120 MULEs and 40
> Demens alive, 0 of the 288 game slots free and 205 of the overflow's 256 in use, all released, the actor pool back to
> 344 free, no fault. Result: passed.

> **2026-11-25, live, one copy: scenes and placement.** 28 stand-ins with three titans and a whale on hold, an
> octopus, a quad, Higgs, Cliff, soldiers, MULEs, Demens, gazers, jellyfish, the tank and a launcher, all alive in one
> scene, 105-110 fps with the stand-ins. Spawns in parallel: 21 groups in 22.3 s (about 5 min before), each ready in
> 62-875 ms. `groundz` at the known open-ground point read 149.77 m (149.8 m known); spawns given without a height
> stood on the ground (Higgs 0.5 m above it, soldiers on a slope, a titan). Result: passed.

> **2026-11-25, live, one copy: spawn mode.** Every kind's files kept loaded cost about 0.9 GB of working set on
> 6.13 GB (the four boss arenas about 0.23 GB, the 15 human and machine kinds about 0.63 GB, MULEs and BTs nothing).
> The pad script could not open Strandbox (**F6** is read from the keyboard only), so `spawnmode on|off` was added.
> `spawnmode on` preloaded 23 of 23 kinds in 14.6 s (1.15 GB by the mod's measure, 0.87 GB of working set); ready
> then: titan 265 ms, quad 194 ms, soldier 49 ms, gazer 44 ms, tank 48 ms; a boss despawned in 76 ms. `spawnmode off`
> left the human units shared by two kinds loaded. Result: passed, except `spawnmode off`.

> **2026-11-26, live, one copy: the automated live matrix.** Spawn, option, hold, despawn, Higgs, Cliff and tar
> checks, 73 of 73 passed in one launch on 16e0566
> ([record](#full-live-suites)).

<a id="trap-options"></a>
### Trap options (`name=value` on `spawn`, job format 3, Strandbox's **Spawn option** row)

Design: [boss trap options](design/boss-trap-options.md).

> **2026-11-25, live, one copy.** Soldiers on hold ready in 54 ms; `until.seconds=20` gave the group back;
> `wave.count=3` every 20 s (titans ready in 182-241 ms); a MULE group following; every despawn 0 ms. `weather=off`,
> `move.radius=30` and `ground=keep` worked; `life=150` was refused as not built yet. A titan following closed on the
> porter. Soldiers made at their own point (the first two nodes of the nearest world path lent for the call); a hold
> loop of 4 nodes, radius 3 m; Demens `aware=alert` 3 of 3; WW2 soldiers `aware=calm` asleep 3 of 3. A titan's drawn
> route was laid (5 nodes) but he stayed put for 30 s. Result: passed except the titan's route (passed in the boss
> options run below).

> **2026-11-25, live, one copy (68f8525).** Enemy options: `weapon` (a WW2 rifle; Demens weapon 80), MULE `speed` 200 %
> on 3 and `steal=false`, soldier `life` 300 % (6000) with `target=none` and asleep on 3, gazer `life` 50 % on 4, Higgs
> `kind.ring=6`, `kind.phase=1` and `life` 150 % (19500), quad `kind.reinforce=false`. `mercy` acts only on a catch and
> was not checked. Result: passed.

> **2026-11-25, live, one copy (030b5c7).** Boss options: a titan on its drawn route patrolled the loop (points 0 to 4
> and back to 0); quad `life` 200 % (54000 to 108000), its abandon distance 140 to 400 m, held; whale dive and fly
> flags 0, abandon 320 to 400 m, held; octopus `aware=calm` (asleep, 0 m moved), `weather=off`, abandon 200 to 400 m.
> Every group ready in about 180-190 ms, despawned in 0 ms. Result: passed.

> **2026-12-27, live, two copies.** `games=nearest` in a job for a group, three times: with the first player nearer the
> place the MULE stood in their game and not in the other, with the second nearer the other way round, and with both
> side by side in the first one's only. The settings of a spawn on the **Traps** page of the Strandbox on foot change
> with left and right (the kind through titan, gazer, Demens, soldiers and guns; the count). Result: passed.

<a id="patrol-paths"></a>
### Mod-owned patrol paths for spawned soldiers and MULEs

Reference: [spawn registry](reference/features/spawn-registry.md).

> **2026-11-26, live, one copy (9416495).** The matrix rows of [Strandbox's specification](design/strandbox-dream.md)
> SB-PATH-016 (soldiers walk a patrol path of the mod's own, visited 3 nodes or more, no world path lent), SB-PATH-017
> (MULEs switched onto the mod's path, 3 nodes or more) and SB-PATH-018 (after the despawn the world's path count is
> back where it was), with the Higgs rows: 12 of 12, no fault record. Result: passed.

> **2026-11-26, live, one copy (9416495).** Full matrix: 72 of 75. A stalled MULE or soldier on a route never counted
> a visited point (the steered points were not counted), and an alert soldier left its hold loop (no leash). Fixed
> (3437a9f): steered points count as visited; hold keeps a member within the leash radius plus 2 m unless
> `move.engage`; a follow or route member that refuses for 3 s and is over 6 m off is placed there.

> **2026-11-27, live, two PCs, one copy each (3437a9f), matrix rows split between the PCs.** The desktop ran 38 of 38
> rows, passed. The second PC slowed to about 1 frame a second and its game exited at the row with two Higgs then Cliff
> ("cannot read mod config", then the game-thread tick failed; no fault record; the Higgs were released cleanly and
> Cliff was ready in 211 ms). The 10 rows it had not run passed on the desktop (11 of 11). Full matrix: 75 of 75. On
> the second PC alone: MULE route, MULE follow, soldier hold (4.3 and 4.2 m) and soldier route passed; preload failed (17
> of 23 kinds loaded within the wait). Result: passed on the main PC; the second PC is too slow for the heavy rows.

> **2026-11-27, live, one copy.** A following member that stands is started on a walk (the group's own path) before it
> is placed: MULE follow 4 of 4 with 1.1-4.3 m to the porter and 0 placements (`puts`). Route and hold members keep the
> earlier rule. A route member whose game patrol gives no node on the mod's path is steered after 5 s instead of 30 s:
> MULE route passed 5 of 11 before (a member's `visited` unread at the end), 4 of 4 after (visited 2-3); soldier route 4 of
> 4. The full matrix split over two PCs: 71 of 75 in 22 min, the desktop 57 of 57; the four failures were soldier rows
> on the second PC (ready in 2.1-5.6 s), which now run on the main PC. Result: passed.

<a id="tar-structures"></a>
### Boss traps' tar and structures (`tar.structures`, `structstate`)

Design: [boss trap options](design/boss-trap-options.md#difficulty-and-world).

> **2026-11-26, live, one copy (16e0566), titan traps near the save's structures.** Before the option, a jump ramp
> sank and tipped in each titan's tar and stood up again at the instant despawn. `tar.structures=sink`: 5 structures in
> the tar mid-trap, 4 of them moved (one 46.7 m down), all back and unchanged after the despawn. `spare` (the default):
> none in the tar, none moved. Two structures read a tilt of about 90 degrees at every reading, before the trap too.
> 12 of 12 titan and tar checks. Result: passed.

<a id="life-beaten"></a>
### Beaten in a fight (`lifestate`, lab)

> **2026-11-27, live, one copy.** Two MULEs read live with their life state 1 (standing) and 1500 life each, the group
> `lives=read standing=2 by=none`; after `killgroup` the group was gone, beaten, `by=gone`. A member killed or knocked
> out in the game itself was not tried. Result: partly.

<a id="godmode"></a>
### Porter invulnerability for lab showcases (`godmode`)

Contract: `mod/game_offsets.md`, "Porter invulnerability for the lab godmode".

> **2026-11-25, live, one copy (ad9698b).** A whale sent toward the porter: godmode ended 17 catches, then the game's
> Annihilation turned godmode off ("world changed") and the Game Over followed; the registry left the whale releasing
> and placed no titan after it. Result: failed. Fixed: godmode stays on through an Annihilation and a Game Over (off on
> a load or a new porter) and, while on, patches the catcher's eat check (byte-checked, restored); a Game Over or a
> load forgets every group.

> **2026-11-25, live, one copy.** A whale toward the porter for 180 s: 33 catches ended, no Annihilation, blood 1000
> of 1000, godmode stayed on; titans toward the porter for 120 s did no harm; the registry released everything. No
> fault. Result: passed. A ghost placed with godmode on caught the porter, the game let go at once, ended the fight
> and counted it as cleared; with godmode off the ghost grabbed and lifted the porter and its fight cleared 15-30 s
> later. Godmode's patched eat check ends the ghost's fight: the ghost is fought with godmode off.

<a id="unit-census"></a>
### Unit census (`unitcensus`, read only)

Reference: [debug menu](reference/debug-menu.md#unit-census-unitcensus).

> **2026-11-24, live, one copy.** At open ground, a MULE camp and a BT area: units, pools and body Locations read
> (quad pool 4, gazer 256, jellyfish 400, ghost catcher 1, MULE pools 32, 64, 90 and 48, 25 BT areas), no fault. The
> search for the file of each unit found none: units' resources are copies in scenes, so the search now looks in the
> scene collections, then the file collections, then the templates. With it, the census of the Boss Battle replays
> (codes 287-298) named the files: codes 295-298 the octopus, quad, titan and whale arenas, 292 the WW1 area file
> (soldiers, Cliff, fixed guns, shell launchers, planes), 293 the WW2 and 294 the Vietnam area files, and Higgs's unit
> in their scene file. Result: passed after the fix.

<a id="write-watch"></a>
### Write watch (`watch`, `watchreport`, lab)

Reference: [write watch](../research/write-watch.md).

> **2026-11-26, live, one copy.** On a quad: armed on 53 game threads, hits recorded, removed cleanly, no fault. The
> quad entity's `+0xc8` is written by `image+0x2a4cca5` (called from `0x237c5c3`), by a trampoline (called from
> `image+0x22e9894` and `0x22dffbb`) and by the mod's clamp; its actor's `+0x28` only by the mod. Execute watches on the
> faction gate `0x2518030` got 0 hits: unknown whether the code was not reached or such watches do not fire. A fault:
> `watch hit 1 rbx` armed from an earlier hit of slot 1 when the new slot had none (it should refuse). Result: partly.

> **2026-11-27, live, one copy on the second PC (c422222).** `watch selftest`: an execute watch on `image+0x263d2ae` fired
> 83 times, so execute watches work. `watch hit` on a slot with no hit refused ("slot 1 has no hit yet"). `aitarget
> last` showed 2 MULEs called (0 refused) while execute watches on the faction gate at `0x2518065`, `0x2518076` and
> `0x251808f` got 0 hits: the queued target message never reaches `0x2518030`. A gazer watch found 3 resting gazers
> and no hunter: the BT area placed was not active. No fault. Result: passed for the watch itself; the targeting path
> and the gazer writer are open.

<a id="hot-reload"></a>
### Hot reload of feature code (`reload`, the feature module, lab)

Design: [hot reload](design/hot-reload.md).

> **2026-11-26, live, one copy (8b2c82a).** 13 reloads of the feature module, 61-65 ms each in the game; changed code
> took effect without a restart; a MULE stayed alive across them; no fault. Result: passed.

> **2026-11-26, live, one copy (95401a3), the spawn registry and the Director in the module.** The registry (3
> groups) and the Director (1 boss) handed across 11 reloads, about 100 ms each in the game: a titan (the same entity),
> 3 soldiers on hold and 2 MULEs alive throughout, no fault. A text in the registry's code edited, built and reloaded:
> the running game logged the new text; from edit to running about 20 s (build 12.9 s, reload 7.3 s), against about
> 5 min for a restart and a save load. On 9416495, a reload from the test harness took 21.7 s with the build (13.8 s
> build, 7.4 s reload) and 7.9 s without; the module's load in the game took 106-108 ms of it. Result: passed.

<a id="open-checks"></a>
### Open checks (moved from STATUS.md "Not done", 2026-11-23)

- A seated pose for a rider in their own game seen in a running game (built behind `rider_pose`, not run live: "Works"); wheel animation on the partner's vehicle and collision for things other than this porter (the truck and the bike keep them out of their boxes, and other players' vehicles keep them and, with `vehicle_push`, their vehicle out, "Works";
  both depend on the vehicle physics the display vehicle skips); driving at speed between two copies (a drive up
  the garage ramp and a 140 m drive at up to 43 km/h ran live); the partner's carried cargo is drawn as cases at the game's own places on back, hips and arms ("Works"; not in the hands or on carriers), no cutscene sharing.
- BTs: where they drift and whom they notice is per game; a real grenade kill and a real boss kill were not played (a real capture, its fight, its voidout and a real hematic handgun kill were, 2026-11-14) (kills, the fight, its health and the cleared area are shared, "Works"); MULE fights and where a MULE wants to go (who is down and camp alarms are shared, and the host's MULE positions reach the guest, "Works"; a walking MULE the two games send different ways is walked back with `enemy_position_goal`, a standing or running one is still put back, which shows); the partner's death shown as the game's collapse on the ground and their capture as the game's BT drag ("Works", `partner_poses`), a death pose for the partner (their body is laid down stiffly) and their capture shown on the body,
  likes and grade for a shared order paid the same to both (a shared order completed by cases that changed hands ran live, "Works": one load per order, order states, handed-in units and connection points are shared; each game pays its own porter), the story moving on by itself for the guest (the catch-up key works, "Works"; `auto` mode and the host's story orders are not run live), the partner's own controller input; likes and porter grade for a delivery the partner handed in (read for the log, not shared; connection points and levels are, "Works").
- Structures: custom settings, the safe house (materials and levels are shared, "Works"; dismantling through the game's own
  structure menu, "Works"; upgrading through it, "Works": live 2026-11-14, metals claimed at a
  terminal and added to a new post from its Upgrade menu took it to level 2, and the partner's copy counted the metals at
  once and reached level 2 a little later, through the game's own level-up queue).
- Players in different homes. Two PCs have played together over a VPN and, on 2026-11-18, through a rented server
  over the internet (the first row of this file), but both were in one home, so other routers and firewalls between
  players have not been tried. Launcher invite links (`deathstranding-coop://`) have not been opened on a real PC.

<a id="full-live-suites"></a>
### Full live suites and game-free suites

Full live suite (2026-11-13), 24 regressions with two real copies or one copy and the stand-in, all passing on one
build: input, move2, rejoin, reload, launcher, notice, ride, solo, peer, drive, weather, stack, online, shared, world,
exchange, lan, link, build, share, bt (with the shared crater), road (with structure materials and the cargo places),
terminal (an order taken at the real terminal with the partner connected: the scenario that crashed the game one run
in six before the fixes) and passenger (riding along and the keep-out box). Two mixed 20-minute soaks of two copies
(walking, menus, orders, jumps to the partner, the terminal) ran clean with no guarded fault.

With the animation mirror (2026-11-14): a 25th regression, mirror (two copies; one porter rests and stands up; a
read-back of both games finds every control set on the porter equal on the partner's body: 17 of 17 resting, 15 of
15 standing), passes, as do peer, drive, passenger, notice, link and ride on the mirror build.

Full live suite (2026-11-15), 31 regressions, all passing on one build with the real saves unchanged: the 25 above
and handoff (the guest starts from the host's save), story (the guest's catch-up key, two copies), rewards
(connection points between two copies), orderload (one load per order, two copies), extramod (the player's
`extra-modules.txt`, one copy) and enemypos (MULE positions from the host, two copies). The game-free suite
(`make test`) passes on the same build with every mutant killed.

Two more since (2026-11-16): enemygoal (two copies near a MULE camp with `enemy_position_goal`: the guest must send
MULEs walking; riders are left out of the comparison) ran with the 31 above in one full pass, and orderput (two
copies: a case of a shared order put down by the taker, made in the partner's game, picked up there, handed in at the
Engineer's; then the taker hands in the rest: the order a success in both, the facility's connection points equal,
no cargo of the order left) passes with input, solo, peer, share, terminal and orderload on the current build.

Live regressions (2026-11-10), all driven without the window focus: both porters walking at the same time in two
copies (each copy's partner followed the other's own track with a median error of 5 mm and at most 9 cm over 15 to
18 m, and stood within 6 mm of the other porter at rest); the partner quitting and starting again (the body and name
went when they quit, both saw each other again 3 mm apart after the restart, no fault in any of the three processes).
`make test` runs its mutants side by side and takes under six minutes for everything.

Automated live matrix (2026-11-26), one copy, each row a spawn, option, hold, despawn or tar check read back with
`mstate` and the world reset with `mreset` between rows. On 794e80d: 48 passed, 3 failed (MULE and Demens ready in
about 1050 ms against 500 ms; a roaming Demens and a friendly MULE 26 m out) and a Higgs respawn crashed the game; the
rest, run in two more launches, passed but for a Cliff respawn crash ([records](#human-bosses-streamed)). After the
fixes, on 38ef031: 66 of 71 passed, no crash, no fault record; the 5 failures were distances, because a titan's tar,
catches and MULEs had moved the porter 37.9 m off the anchor (the porter is now taken back before every row). On
16e0566: 73 of 73 passed in one launch, no fault; the game-free suite on that build passed with 960 mutants killed.

Game-free: simulator, fuzzer and mutants for the core and every proxy protection (`make test`), plus seeded fuzzers
for the shared world: one runs the cargo and structure logic through random worlds and checks its invariants, one
runs two simulated worlds against each other and checks that they hold the same cargo after every quiet period.
They found two cargo races (fixed): a quick put-down and pick-up left a stray copy, and identical items close
together could be matched wrongly; the same race was then fixed for dismantled structures. With restarts added, the two-world fuzz
showed shared cargo falling out of step after either mod restarted (the shared ids live in memory); a pick-up now
also names the item and its place, so the partner finds its copy without the id. Dismantled structures got the same treatment: a dismantle
(its own event type) carries the structure's type and place, and structures built in an earlier session are
reported too. Live: two-copy runs
with state read from the processes, and an unattended one-copy regression with `coop-partner` that needs no input or
focus (2026-11-07, about 3 minutes): the copy continues its last save by itself, the double stands within 0.3 m of the
partner (read from the game's memory; 0.032 m measured), cargo goes both ways and each side's pick-up removes the
other's copy, a ladder is built and dismantled in both directions, and the real saves are unchanged. A partner built without the wire identity fails it.

<a id="guarded-callback"></a>
#### Guarded callback and failed Sam clone (2026-11-02)

The versioned game-thread callback ran live on the reviewed main-loop stack in
menu and loaded gameplay. The first supervised Sam-resource creator call then
crashed during component activation with a null DSPlayerController; the actor
never returned. No transform setter or removal ran. This establishes callback
delivery but leaves the world-mutation contract unverified. The native resource
is now quarantined before creation, with a tested refusal gate and no config
override. The next actor experiment needs a standalone resource or the supported
player-controller construction context. Full details are in `mod/game_offsets.md`.

The test process was stopped by identity, normal read-only configs restored, and
original saves remained unchanged immediately and after a 30-second settle check.

Static follow-up traced the missing setup: the context-driven creation path calls
the player owner's entity assignment before activation; that assignment constructs
and attaches DSPlayerController. It also changes player ownership, so it cannot
be used on the local player to make an independent puppet. Read-only resource
discovery now catalogs the separate HumanoidResource class and can search loaded
private memory for candidate instances. No new native creation attempt has run.

A later read-only live inventory found no loaded HumanoidResource in early
Episode 1: NPC humans (MULEs) use DSControlledEntityResource, whose component
list has no player-controller dependency but includes hostile AI. Details in
`mod/game_offsets.md`. No creation attempt has run since the quarantine.
Static follow-up: the crash came from DSPlayerState, a Humanoid sub-state. The
MULE resource creates a non-humanoid DSControlledEntity, so that path should not
run for it (untested). Component-removal, sleep, faction and invulnerability
exports are resolved as candidates for keeping such an NPC inert.

<a id="resident-double"></a>
### The partner's body: the game's resident Sam double (2026-11-03)

The game keeps a second Sam in memory: `DSPlayerAKukanEntity`, the private-room body. It is parked asleep and
hidden at the world origin as a child of the porter's camera entity, and has no AI, controller or player state.
`mod/double.cpp` borrows it as the partner's body. It only takes the double while the game has it parked, and
it never creates or removes entities. All calls run on the game thread:
- the game's own SetSleeping, SetVisible and SetWorldTransform;
- its FixedPositionMover target (the double's only movement source while awake);
- the animation-variable exports;
- the manager's network-rebuild method.

Working live, unattended, in disposable copies with networking enforced:
- Two copies started from the same save each show the other player as their double. The two-copy regression
  measured the double within 1 cm of the real partner.
- The double walks, runs, crouches and jumps with the partner. It gets an instance of the porter's animation
  network while borrowed, because its own private-room network has almost no clips. Speed comes from the
  partner's movement and is smoothed. Sprint, crouch, jump, fall and landing travel in the presence flags and
  `action` bits and are set on the double's animation variables.
- Hand-back on release, on yield and when the game takes the double restores everything borrowed: the mover's
  resting target, the original animation network instance (the borrowed one is reused on the next borrow),
  the private-room floor effects (hidden and asleep while borrowed) and the parked flags and transform.
- A player in their private room (the game is using their own double) or in a game event or cutscene marks
  their presence accordingly, and the partner hides them. Locally, the double goes back to the game for the
  duration of an event.
- An unreadable pose for one tick never makes the mod forget a borrowed double; only a new or missing porter
  entity does.

The partner's backpack and cuff are copied onto the own body (opt-in, `partner_gear`); the hood is an art part and follows the dressing. A real
private-room entry is untested, because the test save carries a corpse bag and the game refuses entry with one.
Shared cargo works in a first version: cargo one porter places appears in the partner's world at the same spot. It
travels as reliable CARGO events, at most once even across reconnects; the core's fuzz tests run them through loss,
duplicates and an outage. The partner's mod creates the item with the game's own `CreateBaggage`.
Picking up (2026-11-07): a shared item has one id in both worlds. When a porter picks it up (the cargo record's
location byte goes from world to porter) or it vanishes near them, their mod sends "taken" and the partner's mod deletes
its copy with the game's `DeleteBaggage` (which takes the record's index). Putting it down again is a new placement.
Live with `coop-partner`: the partner picking up the game's crate removed it from the game, and the partner's own
crate, created in the game, was removed when the partner picked it up (`mod/game_offsets.md`, "Cargo").

Unattended testing: live tests drive a copy with scripted keyboard and mouse input that the proxy feeds to the
game as raw input on its own game thread (`COOP_VIRTUAL_PAD=1`, the mod's `virtual_pad`, a stamp-guarded
`pad.script`; [Scripted keyboard and mouse](reference/proxy.md#scripted-keyboard-and-mouse-virtual_kbmh)), so the copy needs neither the window focus nor
the desktop's keyboard and mouse, and background copies are captured with PrintWindow. Live (2026-11-10): with
another window in the foreground the whole time, a scripted key walked the porter, a scripted mouse move turned the
camera, and they stood still when the script ended. The script's gamepad steps work on Windows without the game, but
the game never polls XInput: a connected controller holds pad slot 0 through Windows.Gaming.Input, and the game
only checks XInput for unassigned slots.

<a id="shared-structures"></a>
### Shared cargo and structures (2026-11-07)

A structure one porter builds appears in the partner's world as the game's own "Net" structure, the variant the
game uses for other players' structures. The mod reads the construction manager's table (one record per structure:
id, type, state, world transform; `mod/game_offsets.md`, "Structures"), sends each structure its porter builds, and
the partner's mod builds the Net variant at the same transform with the game's `CreateConstruction`. Net structures
have their own id range, so they are never sent back. Live with `coop-partner`, early Episode 1: a ladder built in
the game reached the partner, and the partner's ladder was built in the game as a Net ladder (read back from the
table, state "built"). Posts, shelters, watchtowers, bridges and ziplines requested the same way stayed pending
during that run and were standing after the next load; syncing them is untested. Dismantling is shared too: when a porter's structure disappears, the partner's mod removes its Net copy with the
game's `RemoveConstructionsInArea`, limited to Net structures in a 3 m box; both directions ran live. A partner's
structure that already stands here (saved from an earlier session) is not built twice. Not done: upgrades, and
structures dismantled through the game's own menus (since 2026-11-14 they are: live, two copies, a post built with the
construction device and dismantled from its structure menu, hold Tab, went from the partner's game too; part of the build
regression). Fixed on the way: only opening a structure's menu used to make the partner's copy go (the game leaves a
pointer in the record afterwards, and the mod's reader required zero there, so the structure looked dismantled). Building through them works since 2026-11-12 ("Works": heavy
structures stand at once, only the session's builds are sent).

Cargo driven live with keyboard input (2026-11-07, one copy and `coop-partner`): the porter carried the partner's
crate on their back (E), grabbed it by hand, put it down from the cargo menu and from their hand; each pick-up removed the
partner's copy and each put-down reached the partner at the porter's feet. Two bugs found and fixed that way: an
item put down from the menu keeps a carry-frame position for over a second (it was announced there), and story cargo
(the president's corpse, after a reload) was shared; only ordinary cargo is shared now. A return to the title screen
and continue while connected: the crate put down after the last save vanished with the reload and the partner was
told to remove it. A third: the cargo menu stages the items next to the porter exactly like a pick-up, so opening it
next to shared cargo made the partner's copies vanish and come back; a pick-up is now reported once the porter walks
on, and opening and closing the menu sends nothing (live). Then two real copies with the mod in both (no stand-in): the
porter of one carried a crate off, put it down from the menu (the other game created it at the same place to the
centimetre) and picked it up again (the other game removed it by its shared id). The other copy's idle porter sat
down and put the corpse down meanwhile; it stayed local. While a porter's cargo menu is open the game uses the
double for its preview, so the partner is hidden there and comes back when the menu closes.

Shared cargo that moves on its own (slides down a slope, floats down a river) is followed: once it settles more than
1 m from where the partner has it, the partner's copy goes and comes back at the new place. Walking into a crate
moved it about 1 cm live, so this is for physics, not for porters. Found by the world fuzz once items could slide: a
pick-up named the item's current place instead of the one the partner knows, and the search by item and place (used
after a restart, when ids are unknown) could take another shared item lying at the same spot. A pick-up without an id
now carries the sender's run tag, so the receiver prefers items from before that run. Known limit: identical items
stacked on one spot around a restart can still be matched the wrong way round (6 in 2000 fuzzed sessions with
restarts and sliding; none without restarts).

<a id="partner-map-pins"></a>
### The partner on the map, and pings (built and run live 2026-11-08)

Off by default (`mod/marker.h`, armed with the `puppet.marker` command). The partner is shown as one of the game's own
map pins, moved at most once a second and removed when they disconnect or either porter is in an event or private room;
a ping (B; V is the game's Melee) puts a pin at the porter's position in both worlds through a reliable CARGO event of type 5, shown once per
ping. The pins are the game's user markers, found statically (`mod/game_offsets.md`, "Map markers"); they are saved with
the game, so the mod uses two groups of its own, never touches the player's pins and removes its own leftovers after a
reload. Tested game-free with a fake marker table and four mutants, and live with one copy and the stand-in partner
(pin follows the partner, a ping reaches both worlds, the pin goes when the partner leaves). Player-placed pins were
not part of that run. The game deletes a user pin the player walks onto, so no partner pin is shown within 20 m of them.

<a id="testing-aids"></a>
### Testing aids (built 2026-11-03, first run live 2026-11-07)

Live 2026-11-07, one copy, unattended: `auto_continue` reached gameplay from the title with no input (62 s cold,
8 s warm); `coop-partner` connected once it spoke the mod's wire identity, and the game drew it with the double.
Not yet measured live: the background frame cap with two copies (it held a lone background copy at its 2 fps, as
designed, so one-copy runs now turn it off). A driver installed since 2026-11-03 loads its main DLL through a
`\\?\` path; the proxy now checks such a request in its plain form.


- `COOP_BACKGROUND_FPS` (proxy): with two copies on one GPU, the copy that is not in front is held to a few frames
  per second so the one being played keeps its full frame rate. Measured before the cap existed: suspending the
  second copy roughly doubled the first copy's frame rate.
- The partner's double now stays borrowed, hidden and asleep through short gaps in the partner's packets instead of
  being handed back and taken again each time (`Hidden` stage in `mod/double.cpp`).
- `coop-partner` (removed 2026-12-07; `coop-swarm` is the stand-in now): a stand-in partner process that speaks the real protocol, follows the porter or replays a
  recorded walk, and can place cargo, so one copy can be tested at full speed. Tested game-free on Linux, including
  two partners against each other.
- `auto_continue` (mod): from the title screen, asks the game to continue the last save, with no menu input.

<a id="shared-environment"></a>
### Shared environment (static and game-free)

The pinned build's time-of-day getter/setter and weather map reader have been
traced statically. A read-only provider and opt-in `share_environment:"host"`
time synchronization are implemented; default is off. Live 2026-11-09 (one copy as guest, the stand-in as host
sending 21.25 h): the hour was applied and read back (from 12), in Episode 1 and outdoors in Episode 3, with no visible
change in the light; the game reports no running cycle there, so sharing the hour has no visible effect yet. The guest uses the native
time export only on the verified game callback, with instruction fingerprints,
fresh host samples and a 30 s call limit.
The native setter can advance its day counter for backwards corrections; effects
on quests/saves are unknown. Rain is shared differently (see "Works", 2026-11-09): not by copying the forecast,
whose state is not deterministic from a seed, but by placing the game's own local rain or clear influence around the
host. See `mod/README.md` for the one-copy experiments.

## Friends join through Steam (2026-12-28)

Design: [steam-link.md](design/steam-link.md). Test without Steam: `make -C launcher steamlink-test` (connections and datagrams through the tunnel, twenty at once, a reader that does not read, a stranger's invite, no server).

Live on two PCs in one home, each with its own Steam account, with test copies of the game. The invite held no address, only the way through Steam:

- The friend's launcher was connected 3.8 seconds after it began to look, took the host's save through it, and the game started from it. A second join found the running link and took 1.3 seconds.
- Both games were connected and showed the other player for as long as they ran (some minutes); round trip 12 to 20 ms, about 5 KB a second each way.
- The link on the friend's PC was ended by force while both played. Once it was open again, the game was connected again by itself.
- An invite with another group's key was turned away, and nothing of it reached the server.

The same day with a real start by Steam on both sides (an installed copy on one of the PCs, set up with the installer and used through the launcher's window):

- The friend's launcher was connected after 3.2 seconds, showed the server's rules, took the host's save, let go of Steam, and Steam started the game six seconds later. The link was back beside the game; round trip 19 to 25 ms.
- With the roles changed, the host's launcher said "1 friend is connected through Steam", and its link was back once Steam had started the host's game.
- The link was ended by force while the game ran: a new one was open within 14 seconds.

Not seen yet: two homes on different internet connections, more than one friend, a long session, and what friends who are already playing notice while the host's game starts.

## One hand-in for everyone (2026-12-28)

Two games on one PC in one group, Episode 3 with orders 19 to 21 under way, `story_finish` = `one`:

- The host handed in order 20 at the Elder the normal way. After the last page the friend's game, 700 m away with Sam asleep, finished the order: the package left the back, the message named the host, and the Elder went from not connected to Bridges and from bandwidth level 0 to 1. The network table of
  the two games was the same afterwards.
- Orders 19 to 21 finished this way, saved and loaded again: the terminals can be used, order 22 is offered at the Craftsman, and likes, load, materials and the four new blueprints are those of a save in which the three orders were handed in normally.

Not yet run: three players, a player who comes back later, orders with several packages, the Xbox app's version.

## A ruined package of a main order (2026-12-28)

Design: [ruined-cargo.md](reference/features/ruined-cargo.md). Test without the game: `make -C mod ruinedcargo-test`.

Live, two copies on one PC in a group, Episode 3 save with main orders 19 to 21 taken:

- A fall ruined the package on the back (contents 0). The game showed its lines about the ruined cargo and the mod's "The order goes on"; no Game Over. The ruined package was still there after saving and loading, and the order was under way.
- Opening a terminal made it new (0 of 900 to 900 of 900, contents and case), and the line about the new package came as the terminal closed. A ruined package left behind at another place lay next to the porter, new.
- That package was handed in to the Craftsman: "Delivery Completed!" for order 21, with his words for cargo in good shape.
- A package of order 20 was given up by the game's own routine for cargo out of the world, 677 m below the porter: no Game Over, and the next terminal brought it back, new.
- With `replace_ruined_cargo` off the same call ended in "Order failed" and Game Over, as without the mod.

- **In a friend's game** (three main orders shared, both with their packages on the back): the friend's package of order 21 was ruined in a fall and lay on the ground. No Game Over in either game, and the host's own package stayed as it was. At the next
  terminal, 25 m away, the friend had a new one beside them (900 of 900).

Not seen yet: the Xbox app's version, and a package that sinks into tar by itself.

## The colour of Sam's suit (2026-12-28)

Design: [suit-color.md](reference/features/suit-color.md). Test without the game: `make -C mod suitcolor-test`.

Live, two copies on one PC in a group, both as Sam:

- All 17 values written into the porter showed at once, gold and silver too.
- **Gold** chosen in the group menu: Sam wore it at once, in the cargo menu too, and the friend's game drew him in gold.
- Without the setting at the next start the save's own colour (0) was back within seconds. With `suit_color` 2 Sam was red from the first picture.

Not seen yet: a colour picked in the private room while the setting is on.

## Signing in to a group's server without a Steam ticket (2026-12-28)

Test without the game: `make -C mod build/online-test`. Research: `mod/game_offsets.md`, "What the mod does (`mod/online.h`)".

On a day when Steam gave no session ticket to the game (its own answer: handle 0), every start of two copies showed "You are not logged in to Steam. Network features cannot be used. Launching in Offline Mode... Error code: 10000", up to
five times in a session, and neither game was signed in to the group's server. With the change, the same day and with Steam still refusing, both copies were signed in at the first try (one by the Steam id, one by a name in the address), without the message; the
terminal showed "Online".

<a id="own-keys"></a>
## Chosen co-op keys (2026-12-28)

Reference: [configuration.md](reference/configuration.md) (`own_keys`). Tests without the game: `make -C common ownkeys-test tongue-test`, `make -C mod promptlab-test handprompt-test help-test`.

Live, two copies on one PC in a group, Episode 3 save; the host with the usual keys, the friend's launcher in German with `ping=U,quick_chat=G,group=F6,build=F4,help=Insert,hand_over=6`:

- **U** marked a place and **B** did nothing; **G** held opened the quick chat, whose line names G; **F6** opened the menu, held it showed the panel, and **F4** did neither; **Insert** held showed the page of keys.
- The game's own prompt for handing over drew the key **6**; **6** offered the package and took it back, **H** did nothing.
- It found four faults, fixed the same day: the prompt could draw only H; the lines of the page of keys whose key had changed stayed English; "(6 put aside)" in a question became "(H put aside)", because 6 and H had changed places; and
  long German lines of the page ran past the edge of the screen. All four were seen right in a second run.

Not seen yet: the launcher's list of keys used by somebody new to it, a keyboard that is not American, the Xbox app's version.

<a id="first-start"></a>
## Updating from inside the launcher (2026-12-28)

Live on a second PC against the project's real release page, with the public v0.11.0 freshly installed:

- The launcher offered v0.11.1 by itself soon after its start, with a question; after **Yes** it downloaded the Setup, checked it, started it and closed. Setup offered **Update**, and afterwards v0.11.1 was installed and started.
- A newer test build's Setup over that install said "Your co-op saves and settings stay"; the player's name and settings were kept.

Not seen live: a download that does not match its checksum and a line that breaks off (both covered by tests), and **What is new** after an update.

## The first start of a new player (2026-12-28)

Guide: [first-time.md](players/first-time.md). Live on a second PC that had neither the mod nor a save of the game, with its own Steam account:

- Setup, the launcher's first page, **Host a game**, New Game, the opening film and the first steps in the world, only with what the pages say. The card **Welcome** came in the world, **F4** opened and closed the menu, and after the game was closed the
  launcher said that the server has the newest save.
- A friend joined that group from another PC with the invite, through Steam, 3.3 seconds after the launcher began to look. The host's Windows had blocked the server's incoming connections; it made no difference.
- It found that the button of the page **Host a game** lay below extras, that the title card spoke of Continue where there was no save, that the Welcome card covered the order's lines, and that the first order's packages were called "Cargo" in the menu; all fixed, the last not seen in the game since.

- Repeated the same day with a later build, the host on the second PC: the menu named the first order's packages (Smart Drugs, with the order, the weight and how far away each lies). The friend came in through Steam from the first PC, with no co-op save, and stood next to the host in the new story.
- The host's game was closed: the friend stayed connected and played on, because server and Steam link belong to the launcher. When the host started the game again the friend's line was gone for some 15 seconds and came back by itself; both saw each other again.
- It found that a host who had copied the invite was asked to join it, that the friend was asked what to do with "another player's cargo" that was the spare boots, and that the friend read "Another game is already signed in" while the line came back. All three are fixed and covered by tests. The new question was seen in the game the same day (in German): two buttons, **Put it aside** put three things of the copy on the server, the menu showed them as waiting, and **F9** gave them back.

Not seen yet: somebody who has never used a mod doing it, and a host and a friend in two homes.

## The mod's own cards and pages (2026-12-28)

Design: [overlay.md](reference/features/overlay.md). Tests without the game: `make -C mod groupmenu-test askbox-test hudcards-test storycards-test chatfeed-test help-test`.

Two games on one PC in one group, Episode 3, order 24 (three cases, all needed):

- **Questions:** the question about cargo from a friend's save and the question to finish an order early came as cards, were answered with the controller and did not come back.
- **Story strip:** who has which case, a case on the ground ("Still to pick up: 1 case"), two cases delivered, and "Pick up at the destination", each in both games within a second or two.
- **Hand-in card:** the cases on the back and the missing one. With two of three cases the terminal takes a part: the card says so and nobody is asked.
- **Finishing early:** order 24 cannot be finished without its third case, so the test made the terminal of one game offer it. The first confirm handed in nothing and asked; the other game showed the question with its 60 seconds, the asking one the count. After the yes the card said "Confirm again within 90 s", and the second confirm finished the order. The friend was told who had handed it in.
- **Group menu:** opened with F4, P, O and F5 on their pages: the story, players and deliveries under way by the order's name, the status of the mod's parts.
- **Chat, F1 and watching:** the typing box, lines from both players, the page of keys, and the line with **Stop watching**.
- **Cutscene vote:** both games accepted the order at the same moment and saw the same scene; the card "SKIP? 0 of 2 voted" stood at the top right in both and went with the scene.
- **Without the story cards** F4 still opens the menu. **Without Drawing over the game** the keys page, the status pages of F5 and the typing line came as the game's own text.
- It found that a player's own cases were written on a friend of the same name, that the card promised a question the terminal never asks, that "While you were away" came for something that happened during play, and that an answered question came back for a second. All four are fixed.

Three games, two on one PC and one on a laptop that joined through Steam and draws about 10 frames a second:

- **Keyboard and mouse:** on the laptop, with the window in front, the menu's pages, rows and buttons were clicked and chosen with the arrows, Enter and Esc; a question was answered with a click and one with the keys; a line was typed, sent with Enter, and another left with Esc. Esc never opened the game's own menu.
- **Three players:** the order taken by all three, one case on the ground: the same strip in each. A player who has not taken the order finds it in the menu under "What the others are on". The question to finish early reached both friends ("0 of 2 agreed") and passed once both had agreed.
- **It found** that on a computer below 20 frames a second everything that moves between the mod's main steps stood still, because every frame had such a step: the pointer, flying, moving platforms, ropes and jets. These now go on in every frame. The question about a friend's cargo also named all of it (16 items) where only 4 were asked about.

Not seen yet: a question while the job editor is open, and 1440p.
