# Story bosses together

Story bosses and Boss Battle replays fought together. Engineering reference. Paths are relative to the repository
root; a file name without a folder is in `mod/`. The server side: [The fight channel
(`--fight-visitors`)](../server-api.md#fight-channel). Configuration
keys: [configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

- [Story bosses together](#story-bosses-together)
- [Boss Battle replays together](#boss-battle-replays-together)

## Story bosses together

Configuration: `group_bosses`.

With `"group_bosses": true` (needs `relay_mode` `"broadcast"`, `others`, `game_thread`, `puppet_probe` and no `peer`;
off by default), players near each other on the broadcast relay who are in the same campaign story boss fight
(`BossBattle` bit 15 set, not a private-room replay where fact 12 is set) share one authoritative boss health bar while
seeing each other fight through normal presence (`others`). Each player fights the boss in his own save: the mod never
spawns a boss into a bystander's game and never ends a scripted boss with a catcher command.

- **Relay fight kinds (110–114 only).** Uses the broadcast relay's existing fight channel (`core/broadcast.h` types
  11–16) with `FightInfo::kind` 110 (`StoryBossCatcher`: octopus/quad/ghost under `BossBattle`), 111 (`StoryBossWhale`:
  catcher type 2), 112 (`StoryBossTitan`: catcher type 3), 113 (`StoryBossHiggs`), 114 (`StoryBossCliff`). Players in
  different boss kinds never join each other, and `world/relay.cpp` still delivers `Offer`s between two simultaneous
  owners of the same story boss kind so they merge onto one owner.
- **Authoritative owner, nearest player and hand-off.** When multiple players enter the same boss fight, a short
  distance-weighted election delay plus simultaneous-owner tie-breaking elects the player nearest the boss (entity
  position at `entity+0xc8` for BT catchers; lowest player id on ties). If a joined participant stays at least 15 m
  nearer to the boss than the owner for 2 s (after a 5 s cooldown), the owner sends a `HandOff` state naming that
  participant and steps down to visitor while the successor takes over at the current health. If the owner dies, leaves
  or disconnects, the nearest surviving participant takes over at the synced health.
- **Health and damage mirroring.** Other players send cumulative damage (and optional stagger) reports (`ReportFormat`
  111, every 250 ms on change or 1 s keep-alive) to the owner; the owner applies incremental deltas (`>= 0.05 %`, never
  below `Floor = 0.05 %` so BT catchers stay killable). The owner broadcasts authoritative health (`StateFormat` 110,
  every 250 ms on change or 1 s keep-alive); participants mirror it only downward (never healing), clamped to `Floor`,
  with a write rate limit (`MirrorEveryMs = 200 ms`) and threshold (`MirrorThreshold = 0.25 %`), updating their own
  baseline so mirrored drops are never echoed back. States and reports carry the boss phase their percents are of
  (state byte 5, report byte 6: Higgs's phase + 1, 0 for every other boss): a state or report of another phase than
  this game's is not applied (status `phase_mismatch`; the report's damage still raises the watermark).
- **A misread does not drop a fight.** In a fight (owner or visitor), a look that does not see it (`BossBattle` off
  without `AfterBeatBoss`, or a boss that could be read and was not) is waited out for `MisreadGraceMs` (1.5 s, status
  `misreads`) before the fight is left; nothing is sent or written meanwhile. A refusal, death and a real defeat act at
  once.
- **The titan (catcher type 3).** It has no catcher base component (live: "active catcher component not found" in the
  Boss Battle replay 289), so the reader looks for its `DSCatcherTitanDamageComponent` (vtable `0x3dac080`, owner
  entity at `+0x48`) and reads the life from that component's state block: `S = *(component+0x880)`, life `S+0x50`,
  full life `S+0x54`. The writer re-reads the same component and state block, owned by the same entity as at the read
  (the record's), and writes a lower, nonzero life at
  `S+0x50` (the titan dies when its update sees life <= 0, so the floor matters). **Static, not verified live**
  (`game_offsets.md`, "Titan and Higgs health").
- **Human health (experimental, off by default).** `group_boss_higgs` and `group_boss_cliff` independently enable
  the human readers. Each also needs its `group_boss_<kind>_unit_rva` (both measured live and the defaults). The reader uses the actor manager, an exact unit-vtable match, and exactly one
  live LOD-2 actor in that unit, whose class must be the boss's own (`DSHiggsGameActor` `0x3e2b738`,
  `DSCliffGameActor` `0x3e2c958`). Missing, multiple or unreadable candidates refuse; it never picks a nearby NPC.
  Both keep their life on that actor. Higgs: phase `+0x154` (0..2), life `+0x158`, the phase's full life at
  `+0x160 + 4 * phase`; percent is life over the current phase's full life, as the game computes it, and the writer
  refuses when the phase changed since the read. Cliff: life `+0x160` out of `MaxLife` in his config
  (`*(actor+0xb8)+0x20`). The writer stores a lower, nonzero life. With a flag on, a bare `BossBattle` is read as that
  boss when his unit and actor are up. Health is normalized to percent for the existing owner/visitor protocol;
  position uses `entity+0xc8`; no human stagger/guard/poise writes are enabled. **Static, not verified live**
  (`game_offsets.md`, "Titan and Higgs health", "Cliff health").
- **Safe refusal.** With either human flag off, its original unverified-reader refusal remains, even if another caller
  supplies understood parts. Unknown `BossBattle` states and catcher types outside 0–4 also refuse. The mod logs
  `STORYBOSS refused safely: ...` (plus a one-shot actor-unit summary), notifies once and writes nothing.
  The experimental flags do not identify bosses by themselves: without a unit RVA (Cliff) they still refuse. See
  `game_offsets.md`, "Human story boss readers" and "Titan and Higgs health", for the constants and the live checks.

- **A fight still starting is not refused.** The game sets `BossBattle` through the fight's loading screen and opening
  cutscene before the boss is spawned (seen live in a Boss Battle replay of the first catcher: `BossBattle` with
  `Setup`, `SystemPause`, `WaitCloseLoadingScreen`, then with `Cutscene`, then in gameplay before the catcher was up).
  A bare `BossBattle` (no catcher, no known human-boss flag) is waited out (`STORYBOSS BossBattle without a boss yet:
  waiting for the fight to start`, status `start_waits`) and refused only if it is still unrecognised 30 s
  (`BossStartGraceMs`) after the last look with loading, setup, pause or cutscene flags. A human boss whose
  `group_boss_<name>` flag is on but whose actor is not found yet (live: the Boss Battle replay 292 sets `WW1` before
  Cliff spawns) is waited out the same way (`STORYBOSS Cliff not spawned yet: waiting for the fight to start`,
  `start_waits`) and refused only if still not found after the grace. With the flag off, or an invalid unit RVA, a
  human boss is refused at once, as before (test `humanStartGrace`, mutant `HUMAN_START_REFUSES`).

Log lines: `STORYBOSS ready`, `STORYBOSS owning ...`, `STORYBOSS joining ...`, `STORYBOSS player X dealt ...`,
`STORYBOSS handing off ...`, `STORYBOSS received hand-off ...`, `STORYBOSS refused safely: ...`,
`STORYBOSS BossBattle without a boss yet: ...`, `STORYBOSS <boss> not spawned yet: ...`, `STORYBOSS test: ...` (lab command `puppet.cargo storybosshit 100+N`:
N percent off the story boss as this reader sees it, through the same writer; refused during a load, a Game Over or a
cutscene, and the row says whether the life changed; the titan and Higgs have no other lab hit). `mod_status` has
`"group_bosses"` (including `higgs`, `cliff` and both unit RVAs; `"fake_boss"` in the fake build). Tests:
`storyboss_test.cpp` (38 mutants: `UNKNOWN_ALLOW`,
`KIND_MIX`, `NO_BOSS_JOINS`, `REPLAY_HOSTS`, `REPLAY_OFF`, `REPLAY_READ`, `HEAL`, `KILL_ZERO`, `ECHO`, `DOUBLE`, `MIRROR_RATE`, `MIRROR_THRESHOLD`,
`NO_HANDOFF`, `HANDOFF_FLAP`, `NO_MERGE`, `HIGGS_OFF`, `CLIFF_OFF`, `HUMAN_UNIT`, `HUMAN_BOUNDS`, `HUMAN_LIVE`,
`HUMAN_AMBIGUOUS`, `HUMAN_HEALTH`, `HUMAN_STALE`, `HUMAN_WRITE_SAFE`, `HUMAN_CONFIG`, `HUMAN_RVA`, `START_REFUSES`, `HUMAN_START_REFUSES`, `HUMAN_ACTOR`, `HIGGS_PHASE`, `HIGGS_PHASE_CHANGE`,
`TITAN_VTABLE`, `TITAN_OWNER`, `TITAN_STALE`, `TITAN_WRITE_SAFE`, `PHASE_MIX`, `MISREAD_DROPS`, `TITAN_ENTITY`).
The human cases use native-layout fake memory through real relay clients: join, damage both ways, mirrored health,
no echo, floor and disabled-kind refusal. Run just this family with `MUTANT_JOBS=3 make -j3 storyboss-test`.
`test_storyboss_group.py` (seven real mod copies in the fake world against
the real `openstrand-server`, with mutant builds `fake-storyboss-settings.so`, `fake-storyboss-unknown.so`,
`fake-storyboss-echo.so`), `unit.cpp` (`CONFIG_GROUP_BOSSES`), and `world/fight_test.cpp` (`RELAY_STORYBOSS_MERGE`).
Current live evidence, including the co-op replay regression:
[Story bosses in group play](../../VERIFICATION.md#story-bosses-in-group-play).

### Boss Battle replays as story bosses

Configuration: `group_boss_replays`.

A campaign BT boss is reached only from a save at that point of the story. To fight one on demand (for tests, and later
for players), `"group_boss_replays": true` (needs `group_bosses`; off by default) lets the replay of the private room's
Boss Battle menu count as a story boss: each player starts the same replay in his own game (the game loads the arena and
spawns the boss itself), and the players near each other in it share one boss as above (kinds 111 whale, 112 titan,
110 the other catchers; owner, visitors, hand-off, one life). `game_offsets.md`, "A story BT boss on demand", has why
this route and not spawning a whale in the open world.

- A replay is read as a boss fight when `BossBattle` is set, its catchers are up, or a known human arena flag is set
  (human sharing still needs the per-kind opt-in and measured unit RVA; whether a replay sets
  `BossBattle` has not been seen live). Without the option nothing changes: replays stay `group_replays`' alone.
- With `group_replays` on too, a replay one player starts still starts in the private rooms of the others (that
  feature's start), but `group_replays` neither says nor writes the boss's life: `group_bosses` owns it
  (`REPLAY the boss's life is left to group_bosses`), so one game never has two writers.
- Each player's replay is his own game's: a menu row can mean another boss in another player's game, and the fight
  is only shared when the kinds match. A player in a replay near a player in the campaign fight of the same kind (same
  arena) would share it too; nothing marks the two apart.

Status `group_bosses.replays`; log `STORYBOSS ready (...; Boss Battle replays shared as story bosses)`. Tests:
`storyboss_test.cpp` (two replays share a whale, a third player without the option is left alone; the reader with and
without the option; mutants `REPLAY_OFF`, `REPLAY_READ`, and `REPLAY_HOSTS` still holds the default), `groupreplay_test.cpp`
(`LIVES_TWICE`), `unit.cpp` (`CONFIG_GROUP_BOSS_REPLAYS`). Not run with a game.

## Boss Battle replays together

Configuration: `group_replays`, with `group_enemies`.

The Director's Cut replays story bosses from the private room's Boss Battle menu (`game_offsets.md`, "Boss replays").
With `"group_replays": true` each player still fights in his own game, and the mod shares two things through the
server's world events (`world/README.md`, kinds `replay` and `bosslife`, kept five minutes):

- **The start.** When a player starts a replay himself (fact 12 rises and the start the game checked last was one of
  the 17 replay missions), the mission, a fight number his game picks and the menu code are said once. Another player
  with the option on is told (the info log); when he is in his own private room and fights nothing, the mod writes the
  same code to the room's blackboard, as the room's own logic does after the menu, and the room's script starts the
  replay. Once per heard start, within five minutes, not within 10 s after a fight of his own; a start that has not
  begun after 30 s is given up. A replay the mod started is never said again.
- **The boss's life,** for a fight shared that way: each game says its boss's life per part in permille, when it
  changes and every 4 s, and takes its own parts down to the lowest life heard for the same fight: never up, never
  below 0.05 % (the game lets a boss die only on its own hit), never from another fight. Built for BT bosses (whale,
  titans: their catchers, `bts.h`); a human boss's life is not read yet.

If the game started another mission than the group's (a menu row can mean another boss in another player's game), the
fight is fought alone. The mod learns the started mission and the accepted code from four call sites it goes through
(`replayhooks.h`; every byte checked first). `groupreplay.h`; tests `groupreplay_test.cpp` (three players and a server
without a game; mutants JOIN_ANYWHERE, JOIN_IN_FIGHT, REJOIN, STALE, UP, ZERO, OTHER_FIGHT, SAY_JOINED, WRONG_MISSION);
config mutant CONFIG_GROUP_REPLAYS. Log lines `REPLAY ...`. Not run with a game.

Test commands in `puppet.cargo` (lab only, each `VERB N <stamp>`): `replay ID` (the game's mission start with that id;
also starts the watcher, which logs fact 12, BossBattle, AfterBeatBoss, GameOver and the private room when they
change), `replaylog 1` (installs the four hooks and logs each record: `REPLAYLOG Boss Battle accepted: code ..., row
...`, `private room hands on code ...` with the object the game passes and whether it is the porter's entity, `room
script asks a mission start ...`, `mission start ID passed the check`), `privateroom 1` / `privateroom 0` (asks the
game-flow manager to enter or leave the private room, `0x3411950`), `replaycode CODE` (in the private room only: the
code to the blackboard, `GF+0x80` and `+0x8c`; CODE+256 first makes the game's own call `0x273fe10(porter, 0x1a, 1,
0)`), `bosslife 1` (read-only, every 2 s: the porter's destructibility floats, the catchers' lives, and the actor
manager's units when they change).
