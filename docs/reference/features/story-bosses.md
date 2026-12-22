# Story bosses together

Story bosses and Boss Battle replays fought together. Engineering reference. Paths are relative to the repository
root; a file name without a folder is in `mod/`. The server side: [The fight channel
(`--fight-visitors`)](../server-api.md#fight-channel). Configuration
keys: [configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

- [Story bosses together](#story-bosses-together)
- [The shared boss copy](#the-shared-boss-copy)
- [Boss Battle replays together](#boss-battle-replays-together)

## Story bosses together

Configuration: `group_bosses`.

With `group_bosses` (on by default in group play since 2026-12-16, owner's decision: true with the relay, other players
drawn (`others`), `game_thread` and `puppet_probe`; `"group_bosses": false` turns it off), players near each other on the broadcast relay who are in the same campaign story boss fight
(`BossBattle` bit 15 set, not a private-room replay where fact 12 is set) share one authoritative boss health bar while
seeing each other fight through normal presence (`others`). Each player fights the boss in their own save: the mod never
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
  The story catcher (110), the whale (111) and the titan (112) are handed off by distance only while the visitors' copies follow the owner's catcher (below):
  otherwise each game's catcher hunts that game's own Sam and its distance says nothing about the others'. Never while
  the owner's catcher attacks (at the owner's Sam, charging at it, or acting, and 2.5 s after: `enemyattack.h`, as the
  BT-area catchers in `fights.md`). The story catcher's animation set is its own: it acts by gestures held 1 to 2 s
  every 6 to 8 s (its wind-ups, blows and the grab), so a gesture, the grab's target, a held gesture, the capture wait
  and its jump warp are its attack records. The other story bosses keep their fight in the owner's game while they
  attack too, each by its own records (read live from the Boss Battle replays): the whale by the story catcher's
  gestures; the titan by its combos, its grab (`Annihilation`: held from when it goes for a Sam until the grab ends, a
  minute or more, and never cut short: handed over mid-grab, the held Sam read 0 m from it and took the titan straight
  back), its wind-up, and its calls for hunters and jellyfish (not `Tentacle`, held the whole fight until it is down); Higgs by his bursts of fire (`Fire_Primary`, about 4 s, then about 7 s of
  reloading), not the stance around a whole volley; Cliff by his aim (`Posture_Fire`, about 4 s), his gestures (2 to
  8 s) and `Combat`. The whale's and the titan's distance says nothing of an attack: only their records count. An
  attack held longer than 8 s opens the hand-off for 3 s, except the titan's grab. After the
  owner's boss is defeated a game elects and joins nothing for 10 s while its own boss gets the finishing hit, and a
  bare `BossBattle` once its boss was beaten (`AfterBeatBoss`, or those 10 s) is the fight's ending, not refused.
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
  `misreads`) before the fight is left; nothing is sent or written meanwhile. A look with the game's loading, setup, pause or
  cutscene flags and `BossBattle` off is held as a cutscene between phases, not counted as a misread or a leave (test
  `settlingHold`, mutant `SETTLING_DROPS`). A refusal, death and a real defeat act at once.
- **The titan (catcher type 3).** It has no catcher base component (live: "active catcher component not found" in the
  Boss Battle replay 289), so the reader looks for its `DSCatcherTitanDamageComponent` (vtable `0x3dac080`, owner
  entity at `+0x48`) and reads the life from that component's state block: `S = *(component+0x880)`, life `S+0x50`,
  full life `S+0x54`. The writer re-reads the same component and state block, owned by the same entity as at the read
  (the record's), and writes a lower, nonzero life at
  `S+0x50` (the titan dies when its update sees life <= 0, so the floor matters). **Static, not verified live**
  (`game_offsets.md`, "Titan and Higgs health").
- **Human health (on with `group_bosses`).** `group_boss_higgs` and `group_boss_cliff` (default: as `group_bosses`;
  the launcher wrote both with it before 2026-12-16) independently enable the human readers; each can be switched off alone. Each also needs its `group_boss_<kind>_unit_rva` (both measured live and the defaults). The reader uses the actor manager, an exact unit-vtable match, and exactly one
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
cutscene, and the row says whether the life changed). `mod_status` has
`"group_bosses"` (including `higgs`, `cliff` and both unit RVAs; `"fake_boss"` in the fake build). Tests:
`storyboss_test.cpp` (76 mutants, including `UNKNOWN_ALLOW`,
`KIND_MIX`, `NO_BOSS_JOINS`, `REPLAY_HOSTS`, `REPLAY_OFF`, `REPLAY_READ`, `HEAL`, `KILL_ZERO`, `ECHO`, `DOUBLE`, `MIRROR_RATE`, `MIRROR_THRESHOLD`,
`NO_HANDOFF`, `HANDOFF_FLAP`, `NO_MERGE`, `HIGGS_OFF`, `CLIFF_OFF`, `HUMAN_UNIT`, `HUMAN_BOUNDS`, `HUMAN_LIVE`,
`HUMAN_AMBIGUOUS`, `HUMAN_HEALTH`, `HUMAN_STALE`, `HUMAN_WRITE_SAFE`, `HUMAN_CONFIG`, `HUMAN_RVA`, `START_REFUSES`, `HUMAN_START_REFUSES`, `HUMAN_ACTOR`, `HIGGS_PHASE`, `HIGGS_PHASE_CHANGE`,
`TITAN_VTABLE`, `TITAN_OWNER`, `TITAN_STALE`, `TITAN_WRITE_SAFE`, `PHASE_MIX`, `MISREAD_DROPS`, `TITAN_ENTITY`, `HIT_DUP`, `HIT_UNGATED`, `FINISH_OFF`, `LIFE_ECHO`).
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
for players), `"group_boss_replays": true` (needs `group_bosses`; off by default; the launcher writes it with **Boss Battle
replays together** while story bosses together are on) lets the replay of the private room's
Boss Battle menu count as a story boss: each player starts the same replay in their own game (the game loads the arena and
spawns the boss itself), and the players near each other in it share one boss as above (kinds 111 whale, 112 titan,
110 the other catchers; owner, visitors, hand-off, one life). `game_offsets.md`, "A story BT boss on demand", has why
this route and not spawning a whale in the open world.

- A replay is read as a boss fight when `BossBattle` is set, its catchers are up, or a known human arena flag is set
  (human sharing still needs the per-kind opt-in and measured unit RVA; whether a replay sets
  `BossBattle` has not been seen live). Without the option nothing changes: replays stay `group_replays`' alone.
- With `group_replays` on too, a replay one player starts still starts in the private rooms of the others (that
  feature's start), but `group_replays` neither says nor writes the boss's life: `group_bosses` owns it
  (`REPLAY the boss's life is left to group_bosses`), so one game never has two writers.
- Each player's replay is their own game's: a menu row can mean another boss in another player's game, and the fight
  is only shared when the kinds match. A player in a replay near a player in the campaign fight of the same kind (same
  arena) would share it too; nothing marks the two apart.

Status `group_bosses.replays`; log `STORYBOSS ready (...; Boss Battle replays shared as story bosses)`. Tests:
`storyboss_test.cpp` (two replays share a whale, a third player without the option is left alone; the reader with and
without the option; mutants `REPLAY_OFF`, `REPLAY_READ`, and `REPLAY_HOSTS` still holds the default), `groupreplay_test.cpp`
(`LIVES_TWICE`), `unit.cpp` (`CONFIG_GROUP_BOSS_REPLAYS`). Not run with a game.

## The shared boss copy

Configuration: `group_boss_mirror`, `group_boss_hits`, `group_boss_finish`, `group_boss_scale` (all on by default), `group_boss_hits_lethal` (off).
Status: live-proven for the freeze, the placement, the hit relay and a catcher's last hit (Cliff, Higgs and the first catcher in the Boss Battle replays, 2026-12-10; the proven facts are in `mod/game_offsets.md`, "Shared boss copy: the calls"). Open: the real defeat of a visitor's Cliff or Higgs, a real weapon's hit, the Titan and the whale.

One game runs the boss's AI (the owner, chosen as above). Every other game in the fight holds its own copy of the human boss
and the mod makes that copy follow the owner's boss, so the visitors see the one boss fight where it is. The design and the
addresses come from Stranded Together (TrollTaylor, pinned commit `937adbe`, `native/mod/boss_share_rules.hpp`, `boss_share.cpp`,
`enemy_sync.cpp`, `enemy_combat.cpp`, `bt_catlink.cpp`), changed from one partner to the owner of an N-player fight.

- **The frame.** The owner's State (format 110) carries, with flag bit 1, a 26-byte mirror block for Higgs and Cliff: defeated,
  asleep, hidden, immune and pose-known flags, Cliff's state, the flags word (Occupied is a bit of it), the position in whole
  centimetres in core axes, the yaw in 2^16 steps and the velocity. The block is posted with every State; the decoder refuses a short block,
  a stray byte, an unknown flag, a state above 15, a non-finite position, and a block on a catcher's State (an older build
  refuses that State whole, so a catcher's place has its own message).
- **The story catcher's, the whale's and the titan's copy** (`catchercopy.h`, glue in `bossmirror_glue.cpp`; the whale and
  the titan since 2026-12-15: before, each game ran its own, and two Sams standing still were grabbed at once by two titans).
  For a whale or titan the copy follows the boss’s own part,
  and its distance is to its own body, not the nearest hunter (a hunter at a Sam's feet read the titan 0 m away and handed
  it over every few seconds). The owner sends its catcher's place
  (`PlaceFormat` 112: kind, position in centimetres in core axes, yaw, velocity; 22 bytes) every 150 ms while it moves
  (0.25 m or 5 degrees) and every second when it stands; a build that does not know it skips it. In a visitor's game the
  visitor's own catcher is put to sleep (the calls `MsgSleepAIIndividual`'s handler makes on its AI; an awake copy of a
  catcher annihilates the visitor, live, an asleep one was harmless for 120 s at 2 m) and placed at the owner's every look
  (the entity's and the actor's transform setters, led by the velocity for the message's age). It starts only on a fresh
  place (500 ms), within 250 m of its own catcher, on an AI it finds running, and only once that catcher has risen (12 s
  after it was first seen, or once it moved 2 m: a catcher put to sleep before it rises is never drawn); it is woken when the visit ends, when no
  place arrived for 3 s, and before the finishing hit of the owner's defeat. A visitor whose copy does not follow reports
  no distance. Live (order 16, three games): the one catcher at the same place in all three, a hand-off moved its AI to
  the nearer Sam's game, damage on an asleep copy reached the owner, and every game credited the defeat. The asleep copy
  also shows the owner's catcher's own movements through the enemy pose stream, keyed by the owner and the story catcher
  (`catchercopy::poseKey`, `fights.md` "Every game shows the catcher's own movements"). Live (replays 289 and 291, two
  games, 2026-12-15): the visitor's titan and whale asleep at the owner's, posed by it, the visitor's Sam not grabbed; the
  owner's grab ended only the owner's game, and the visitor's then took the fight over.
- **Titan tar and hands (In development, 2026-12-22).** With `group_boss_mirror`, the owner includes the terrain
  pool’s start and target centres, radii, heights, blend and surface level in running titan states. The visitor
  follows a state for up to 1.5 s. The owner also sends up to eight recent catcher hunter requests. Visitors replay
  each sequence once at the owner’s impact point. The local game chooses the target and moves the hands.
  This covers the terrain pool and whale bomb requests only. The titan’s own wave and tentacle grabs stay local.
  Whether its missile uses this impact path is unknown.
- **Titan hits (In development, 2026-12-22).** With `group_boss_hits`, a visitor captures discrete weapon damage
  as the game queues it on the asleep copy. The copy keeps the effects and takes no local life loss for that hit.
  The visitor adds the damage to its cumulative report. Each visitor has a separate total. The owner sends each
  new difference through the owner’s porter as a hematic hit. The game applies its scale, cap and phase rules.
  Continuous damage still uses observed life loss. The guarded writer covers an unavailable hook, attacker or
  body part, a refused hit, a missing queue entry after 1.5 s, damage over 1,000 units or a hit reaching the floor
  with `group_boss_hits_lethal` off. See [Titan damage, tar and tentacles](../../../mod/game_offsets.md#titan-damage-tar-and-tentacles-static-2026-12-22).
- **The copy** (`bossmirror.h`, rules in `bossmirror_rules.h`, layout in `boss_layout.h`). `guestStep` says each tick what to do:
  freeze (`MsgGameActorSequenceOccupied{1}` through `PostToActor`; never on a copy that is hidden or asleep, because the message shows and
  wakes it; never on one the game already holds), place, hold, re-freeze (at most 1 a second and 3 in 10 s), or release
  (`Occupied{0}`). Placing is a band: nothing inside 5 cm, a set (`vt+0x10` and `Entity_ExportedSetWorldTransform`) within 2 m,
  the actor teleport (`vt+0x40`) beyond it at most every 500 ms. A copy 10 m off after 3 teleports in 2 s is released and left alone for 5 s.
  Frames older than 500 ms hold the copy where it is; older than 3 s release it. Higgs's phase 3 (a one-update reset to the script's
  initial phase, and what the reader sees past his last phase; Stranded Together's `docs/enemy-sync.md@05c5d18`) is held and, after 5 s,
  released; Stranded Together's shared Higgs writes neither the copy's phase nor its death, so the follow and the finish are ours. The copy's life is the owner's percent of the phase's full life, never below 1; Cliff's gauge is posted as the game's own life
  function posts it (`0x2fe9c10`). A frozen Higgs copy follows the owner's phase (`phaseToSet`): when the owner's phase (0..2, his state's
  phase + 1) differs from the copy's, the copy is given the owner's phase as the game's own phase setter `0x2fe3320` does (phase `+0x154`,
  the phase's full life from `+0x160 + 4 p`, `+0x172` cleared, `+0x15c` from `+0x16c` in phase 0); phase 3 is never written, and the
  existing phase gate then applies the owner's percent in the same phase (test `higgsPhaseFollow`, mutant `MIRROR_PHASE_FOLLOW`). A frozen copy also shows
  the owner's Higgs's or Cliff's own pose on the same story pose stream as the catcher (live 2026-12-15, replay 290: about
  500 poses heard and every pose given to the copy's model).
- **The defeat.** The owner's defeat (Cliff state 2, or the flag) latches a hold: the copy stays frozen and is placed while frames come, hidden once
  they stop, its gauge shows 0 while its life stays 1, and it is released only on the link's loss, the copy's unload, a 5-minute limit or the
  area change. The owner's game posts the defeat when its human boss is beaten: `AfterBeatBoss` rises in the fight while `BossBattle` stays on
  through the ending and the reader no longer sees him (Cliff's life 0, Higgs past his last phase); before 2026-12-17 the owner closed that
  fight as an unsupported type and the visitors never heard of the defeat. A visitor's game then gives its own copy the real defeat
  (`bossmirror_glue.cpp`): each second, the copy's life goes to the floor (1 point) and one hit of the profile's attack goes through the
  game's own hit path, until the game's own death runs (Cliff's state 2, Higgs past his last phase) or this game's `AfterBeatBoss` rises,
  at most 40 tries. Cliff's copy first gets the owner's section count (his `+0x210`, the last section: his life function puts the next
  section line at `max - max*share*(count+1)`, so a copy whose count never moved would catch every blow at its first line). Higgs's copy
  in phase 2 needs his scripted finish, not damage: his applier floors a normal hit at 1 life, so the defeat hit is sent as his kind-6
  entry (`copyDefeatKind`, marked by the applier detour, mutant `MIRROR_COPY_FINISH`). Meanwhile the visitor's game starts no fight of
  its own (`holdDefeatQuiet`).
- **The hits** (`group_boss_hits`). While the copy is frozen, the two damage appliers (Cliff `0x2fb6fb0`, Higgs `0x2fea2e0`) of
  the visitor's game drop the local damage and capture the hit (attack, life damage, point, and Higgs's entry kind: 6 is his phase-2 scripted
  finish, `MsgDSHiggsTarryDamage` from the player's action `0x2893080`). The hit rides in the visitor's Report (format 111, flag bit 2:
  a count and up to 4 hits of 21 bytes, each with a sequence number and a kind byte: 0, or 6 for Higgs's phase-2 finish) until it is 3 s
  old or pushed out; the owner takes each once. The owner gates it (`hitGate`): the attack must be one a hit carries (1..0x18c, not 0x180;
  Higgs only his own list), the amount at most 500, the point within 8 m of the boss, the boss not dead, asleep, immune or in phase 3,
  at most 10 hits a second from one visitor, and, unless `group_boss_hits_lethal`, not when the boss's life is at 1 or less. A kind-6
  finish is accepted only on Higgs in his phase 2 and skips the lethal guard: it is the ending, not damage (mutant `MIRROR_FINISH`). A hit
  that passes is applied through the game's own path (`damageapply.h`: an attack context, one DamageInfo, the boss's `OnHit`), so the
  game's damage, stagger and credit rules run. The detour matches the target and attack serial before marking a
  relayed phase-2 finish as kind 6. The game then ends Higgs. With the hooks installed, each sent human boss hit has its own receipt.
  After 500 ms without an applier entry the mod cancels that serial before one retry on the same boss,
  phase and side of the same fight. Cliff hits that can merge get no retry. Copy defeat keeps its own
  bounded loop. See [Human boss hit delivery](../../../mod/game_offsets.md#human-boss-hit-delivery-static-2026-12-22).
  With `group_boss_scale`, when n >= 2 players share the boss (`damageScale`: 1/(1+0.5(n-1)), floor 0.1), the owner's applier detours
  (`0x2fb6fb0` Cliff `entry+0x00`, `0x2fea2e0` Higgs `entry+0x40`, leaving Higgs phase-2 special `kind == 6` untouched) scale the
  native life-damage entry for the owner's active Cliff or Higgs actor/entity (both bosses ignore `DamageInfo.amount` and derive damage
  from the attack id). Solo fights, visitors, unrelated actors, disabled `group_boss_scale` and unpinned builds pass untouched. Static
  and game-free fake oracle verified; its live acceptance is the replay smoke's `BOSSES_APPLIER=1|control|solo` stage
  (`1` the two-player scaling, `control` the scale off, `solo` the one-player control in which the applier must stay
  unarmed and the drop must be the raw native damage).
- **The finish** (`group_boss_finish`). A visitor whose damage reaches the end of a catcher's life used to leave it at the 0.05 percent floor
  (the game only lets a catcher die on a hit of its own). Now `storyboss.cpp` and `fights.cpp` call the same game path with one hematic
  attack (`0x168`, amount 100, no owner), which ends the catcher as a player's weapon would. When that does not deliver, the floor is kept.
  The titan uses its own damage component and skips the catcher finisher.
- **Lab.** `puppet.cargo bossstrike AMOUNT [finish]` makes one hit through the game’s hit path. `finish` (Higgs only) makes it
  his phase-2 kind-6 finish: on a visitor's frozen copy it is captured and relayed, on a live Higgs his own game ends him. Cliff and Higgs use
  the attack from their profile. The story catcher, whale, titan and BT-area catcher use the hematic attack
  `0x168`. The titan requires a porter and a live model part. At `0x2a30013` the titan’s notify handler
  dereferences the return from `0x234e200(entity, DamageInfo.part)`. The default part index of −1 returns null.
  `puppet.cargo bossapplier` reads the last non-watched applier entry the detours saw (`BOSSAPPLIER kind attack 0x.. raw .. out .. factor .. target matched|unarmed scaled|unchanged calls N`), so an acceptance can check the pinned attack's native life damage and the detour's write. The kit reads the copy with `tools/dskit/kit/bossmirror_read.py`, and the replay smoke's `BOSSES_APPLIER=1|control|solo` stage compares the owner's drop with `group_boss_scale` on (2 players), off (2 players) and one player alone (the applier unarmed, raw damage).
- **Tests.** `bossmirror_rules_test.cpp` (13 mutants: `MIRROR_COPY_DEFEAT_LIFE`, `MIRROR_HOLD_ANY`, `MIRROR_PHASE_FOLLOW`, `MIRROR_FINISH`, `MIRROR_COPY_FINISH` for Higgs's phases and kind-6 finish), `bossmirror_hook_test.cpp` (Cliff and Higgs native applier scaling and titan hit delivery, 15 mutants, including `APPLIER_FINISH` and `APPLIER_CAPTURE_KIND`: the finish kind captured, relayed and marked on the owner's entry), `bossmirror_test.cpp` (engine over a fake copy, 8 mutants, `MIRROR_PHASE_FOLLOW`: the copy phase follows the owner's), `damageapply_test.cpp`
  (the DamageInfo sequence over a fake memory, 4 mutants), and the hit, mirror, finish and human-defeat cases of `storyboss_test.cpp`
  (`STORYBOSS_HUMAN_DEFEAT_DROPPED`: the beaten human boss's fight closed as a type change; `STORYBOSS_SETTLING_DROPS`: a
  between-phase cutscene dropping the fight; `higgsFinishRelayed`: a relayed kind-6 finish refused outside phase 2 and applied
  with its kind in phase 2) and `fights_test.cpp` (`FIGHT_FINISH_OFF`).
- **Live checks** (1, 2 and 3 run on 2026-12-10, 4 on 2026-12-17 for the Boss Battle replays of Higgs (290, one phase) and Cliff (292); the results are in `mod/game_offsets.md` and `docs/VERIFICATION.md`; 5 and 6 not run; check 2's mapping was disproved: the amount is ignored, the attack decides the damage): (1) a visitor's Cliff freezes on `Occupied{1}`, follows the owner and is released on `Occupied{0}`; (2) a relayed
  applier-level damage through `DamageInfo.amount` takes the same life off the owner's boss as it took in the visitor's game (the mapping
  between the applier's units and the DamageInfo amount is unverified); (3) a hematic `0x168` hit ends a catcher at any life; (4) the
  owner's real defeat ends the visitors' bosses so the story credits them; (5) the yaw convention of the placed copy; (6) the Cliff gauge's HUD id.

## Boss Battle replays together

Configuration: `group_replays`, with `group_enemies`.

The Director's Cut replays story bosses from the private room's Boss Battle menu (`game_offsets.md`, "Boss replays").
With `"group_replays": true` each player still fights in their own game, and the mod shares two things through the
server's world events (`world/README.md`, kinds `replay` and `bosslife`, kept five minutes):

- **The start.** When a player starts a replay themselves (fact 12 rises and the start the game checked last was one of
  the 17 replay missions), the mission, a fight number their game picks and the menu code are said once. Another player
  with the option on is told (the info log); when they are in their own private room and fights nothing, the mod writes the
  same code to the room's blackboard, as the room's own logic does after the menu, and the room's script starts the
  replay. Once per heard start, within five minutes, not within 10 s after a fight of their own; a start that has not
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
