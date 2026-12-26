# The world's enemies in group play

MULEs, BTs, roads, footpaths and structure levels shared through the server, and MULEs run by one game for everyone.
Engineering reference. Paths are relative to the repository root; a file name without a folder is in `mod/`. The
server side: [What happens to the world's enemies](../server-api.md#world-events),
[MULE steering](../server-api.md#mule-steering), [Roads paved
together](../server-api.md#roads-paved-together), [Footpaths walked
together](../server-api.md#footpaths-walked-together). Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

- [The world's enemies in group play](#the-worlds-enemies-in-group-play)
- [MULEs in the same place in group play](#mules-in-the-same-place-in-group-play)

## The world's enemies in group play

Configuration: `group_enemies`; the server's rule `enemies`.

What a group shares about MULEs and BTs goes through the server ([What
happens to the world's enemies](../server-api.md#world-events)): a MULE one player puts down (by its locator UUID, the same in every game) is put
down in the others' games with the game's own defeat; a camp they alarm is put on alert in theirs; a gazer they destroy
is destroyed in theirs. After a load, once it has settled, what is down in this world is told once. `groupevents.h`
(the server's answer, a courier thread); tests `groupevents_test.cpp`; config mutant CONFIG_GROUP_ENEMIES; launcher
mutant GROUP_NO_ENEMIES. Live once (2026-11-20): camps alarmed and a MULE down reached the other game; gazers not yet seen live.

**Roads paved together** (`group_roads`, on in the launcher's group play): the game takes only a share of what the server
says the others put into a paver, counting this player's own deliveries, and nothing for some pavers (`roadshare.h`).
Every 10 s the mod reads the server's totals the game keeps (the highway ledger's map), and gives each paver still
without its road the rest with the game's own routine (`roads.h` give): less what the game took, less what the mod gave
before (kept per server in `roads-given-<hash>.txt` beside the config), never past what the paver misses. Log lines
`ROADSRV`. Tests `roadshare_test.cpp` (mutants BUILT, TWICE, PAST_NEED); config mutant CONFIG_GROUP_ROADS. Live once
(2026-11-20): the game asks the server once, as the world loads; five pavers were given the stand-in's materials and
one reached its road.

**Footpaths walked together** (`group_footpaths`, opt-in; needs `online_server`, `strand_token` and `game_thread`): the game itself uploads the path its porter walked between two of its locations and asks the server for other
porters' walks near them ([Footpaths walked together](../server-api.md#footpaths-walked-together)), but only once after it signs in or loads and
then as its porter moves between places, at most every five minutes. The mod reads the server's `…/coop/footpaths` (a
thread of its own, every 10 s) and, when other players walked new paths since its last read, sets the road manager's
own ask-again byte (`[[image+0x7bfa148]+0x628]+0x3611`, the byte the game's reset sets) while the manager is idle
(state `+0x3038` 0), at most once a minute; the game's next idle tick then asks for the walks of the porter's area and
fetches the new ones. Before the first write the game's code that reads, clears and sets that byte and reads the state
is checked byte for byte (`groupfootpaths.h`, `Checked`); nothing is called. Log lines `FOOTPATH`. Tests
`groupfootpaths_test.cpp` (mutants CODE, STATE, BUSY, FULL, COOLDOWN), `test_footpaths.py` (fake world through the real
`openstrand-server`); config mutant CONFIG_GROUP_FOOTPATHS. Built and tested without a game (2026-11-20); not run live. Not in
the launcher's group config yet: whether the game draws a received walk is unknown (`game_offsets.md`, "Footpaths: the
roads porters walk").

**Structure levels** (with `group_enemies`, the same events, kind `level`, kept a month on the server): the game tells its
server nothing when its porter upgrades another player's structure (probe 2026-11-20), so every 2 s the mod compares
the levels of the structures that have an online id; a rise here is said under the hash of that id, and another
player's rise raises the structure with the same id here with the game's own routine (`roads.h` raise: the missing
materials given, the level-up queued). What was raised for another player is not said back; a structure first seen at
some level is not said. Live once (2026-11-20). Materials short of a level, and repairs: `group_materials` ("Materials and
repairs on shared structures" below). (The probe went through the lab's delivery, which skips the game's own report; the
structure's menu does send `setConstructionMaterials`, which the server does not keep: `game_offsets.md`, "Materials and
repairs of a structure".)

**Story bosses:** `fights.h` leaves `BossBattle` fights and private-room replays alone because a visitor's copy would be
an ordinary catcher (`MUTANT_FIGHT_BOSS_OFFERED`). Replays from the private room are shared with `group_replays` (next
section), and campaign story bosses with `group_bosses` ([Story bosses together](story-bosses.md#story-bosses-together)).

## MULEs in the same place in group play

Retired after v0.3.7. `group_enemy_positions` walked a camp's MULEs to the places of one holder per 128 m cell. It is
superseded by [MULEs that react to every Sam](#mules-that-react-to-every-sam-group_enemy_authority), which runs the same
camp MULEs and Homo Demens with one game per MULE and an asleep copy in the others. The key in an old `launcher.ini` or
mod config is accepted and ignored: the mod logs `CONFIG group_enemy_positions: a retired feature's key, ignored`.
What changed for a player with the default settings: nothing for the MULEs authority follows (the nearest 24 within
110 m of a porter with another player within 250 m), for trap members (Homo Demens, MULEs, soldiers; [their own
authority](jobs.md#authority-the-engaged-sams-game-owns-a-member)) or for riders (left to each game before and now). A
25th MULE in reach, and the moment before a MULE's first claim, are no longer walked to another game's place; each game
runs its own copy. Its live results stay in [VERIFICATION.md](../../VERIFICATION.md#mules-in-the-same-place-in-group-play).

## MULEs that react to every Sam (group_enemy_authority)

Configuration: `group_enemy_authority` (needs `group_enemies` and `others`). The mod's own default is off; the
launcher writes it in group play unless **MULEs react to every Sam** is switched off. Status: Experimental, run live with two copies on one PC
([STATUS.md](../../../STATUS.md#group-enemy-authority)).

Every game has the same camp MULEs and Homo Demens with the same locator UUID, and each game's copy chases its own game's
porter only (`research/multi-sam-targeting.md`). The trap members made by the spawner already have an authority and puppets
([Authority: the engaged Sam's game owns a member](jobs.md#authority-the-engaged-sams-game-owns-a-member)); this option uses the
same machinery for the world's own MULEs, per member and not per camp, so the MULEs of one camp split over the Sams that fight
them (`mod/worldmules.h`, the engineering reference is `research/world-mule-authority.md`).

- **Which MULEs a game follows.** Every 200 ms, each MULE of the game's actor list that has a body (LOD 2), does not ride (a
  truck has no authority), is not removed and stands within 110 m of this porter (140 m once followed), the nearest 24 at most.
  Nothing is followed while no other player is known within 250 m (280 m once something is followed): alone, every MULE is native and awake, in every game. A player counts at their last known place for 12 s after the last sign of them (the relay's nearby roster, or connected and fresh): their state goes stale for seconds while they stand still. They are gone at once when they left the roster or the relay is offline. The same grace holds for every player's place in the authority rules.
- **A MULE another game runs.** Camp MULEs patrol differently in each game, so a MULE fighting the other Sam 30 m away may be 200 m from this one on its own patrol. A MULE whose authority is another game and whose said place (the STEER pose, kept for 5 s, 64 poses at most, for keys not followed yet) is within 110 m of this porter (140 m once followed) is followed as well, whatever its own copy's place or LOD here (standing, not riding): its copy is put to sleep (when it has a body; one without is only placed, so that its body streams in there) and put at that place. A MULE
  without a body is left alone (its AI is not there to sleep and it has no joints to read).
- **Its key.** Bit 50 set, bit 51 clear, the low 40 bits a hash of the 16 bytes of its UUID, bits 40 to 47 the epoch. The key
  travels through the same STEER and ACT as a trap member's ([wire-protocol.md](../wire-protocol.md#mules-in-the-same-place)); a pose
  with such a key goes to the table (or, for a MULE not followed yet, to the heard-poses store); any other key that is not a trap member's is dropped.
- **Its authority.** The same table and rules as a trap member's: the game of the nearest able Sam within 80 m (a hit counts for
  10 m a point, a Sam that cannot be fought is never chosen, 8 m of hysteresis, 1.5 s hold, the epoch settles two claims, a
  silent authority is replaced after 3 s). A MULE nobody is within 120 m of has no authority: it stays native and awake in every
  game and nothing of it is shared. The MULEs of one 128 m cell spread over the Sams (3 m per member a Sam already holds, at most 9 m).
  The first claim of a MULE nobody holds is at once by the nearest able Sam within 120 m (`Why::First`; 80 m for a trap member); a game whose authority is silent judges by its own copy's place.
- **The authority's copy** is awake and native: it perceives its own porter by the game's own rules, the camp keeps its own
  phases and alarms, so no sight rule is added (`muleengage.h` runs for it with its sight rule off: a hit by this Sam, and the
  hand-over wake of a member that was suspicious or fighting, still give it the notice; a member that was calm keeps what its camp
  made of it, no reset).
- **Every other game's copy** has its AI asleep (`MsgSleepAIIndividual`) and shows the authority's copy exactly as a trap member's
  puppet does: the animation records and joint poses through ACT, placed between the samples' places, or put toward the STEER place
  by the MULE actor's teleport without samples. A move of more than 15 m that this porter could see (either end in the camera's view, the HUD's camera read: the view is the rotation row that points most nearly at the porter, 70 degrees either side, beyond 3 m; `authority::view`) slides at 12 m/s; one they cannot see is put there at once; without a camera read the old rule holds (put there beyond 40 m). Hits on it are forwarded natively to the authority, which applies them to its
  awake copy; its condition is said back and followed (`enemyhit.h`, `mulehit.h`). A hand-over wakes the new authority's copy and
  puts the old one to sleep. A sleeping copy's AI that comes back awake (its body was made again, the camp woke it) is put to sleep again.
- **When a game stops following a MULE** (out of reach, no body, it rides, the option off, the other players gone, a load) a copy it
  put to sleep is woken (`worldmules::release`): only when its actor is in the look just read (address, id and UUID all match) and its AI
  is still asleep; the pose handlers it wrapped are put back. A copy that is not in the list any more is forgotten without a
  call (the world freed it). While the game is loading, over, in a private room or has no porter, nothing is read or written and what
  was slept stays recorded: it is woken once the same world is back, forgotten when it is another (another porter entity).
  If the list cannot be read, a slept copy is kept to try again.
- **With `group_enemies`.** A down heard for a MULE that some game runs this way (it has an authority) is ignored: the authority's
  condition decides, and the copy that follows it is put down by the game's own defeat with `enemySync` told, so it is not echoed as a
  new down. A MULE nobody runs, or that this game does not follow, is put down by UUID as before. The camp alarm events stay as
  they are.
- **Saves.** Nothing save-backed is written: a puppet is asleep and placed with the MULE actor's teleport, as the retired positions option did.
  What the game's MULE manager saves of a MULE is unknown to change; `research/world-mule-authority.md` section 4 lists the question.
- **Lab.** `worldmules STAMP` prints a `WORLDMULE key K uuid U actor A player P epoch E mine yes|no puppet yes|no asleep yes|no
  frozen yes|no cond C engaged E porter_m M heard_ms N` line per MULE and a summary (`frozen`: the game's own Occupied message holds
  that copy, `enemypuppet.h`; the same word ends each `AUTHORITY` member row); the log has `WORLDMULE` lines for each claim, and for a MULE followed for another game's place, sleep and wake and a
  summary every 10 s (`followed N mine N puppets N claims sleeps wakes forgotten looks`), `AUTHORITY world MULE` for each hand-over.
  The `ENEMYANIM` and `ENEMYHIT` lines count them with the trap members. With `puppet_probe` the `ENEMYPOSE`, `ENEMYREC`, `ENEMYLOOK` and `ENEMYWPN` dumps cover the two copies nearest this porter; `enemyanim dump all|off STAMP` (lab) switches all copies on or off.
- **Tests.** `worldmules_test.cpp` (the fake herd, keys, which MULEs, the release, three games running a camp's MULEs one each, a hand-over by a hit,
  a lone game, the option off, a MULE that leaves; mutants ALONE, NO_BODY, RIDERS, NO_KEEP, NO_OTHER_KEEP, NO_CAP, RELEASE_TRACKED, FORGET_SLEPT,
  WAKE_ANY; on Linux and as a Windows exe), `trapsteer_test.cpp` (the world keys through the owner, the mirror and the split; mutant
  WORLD_DROPPED), `authority_test.cpp` (the camera view; mutant VIEW_NARROW), `test_mules_world.py` (three copies of the real mod in the fake world through the real `openstrand-server`: each MULE of a
  camp has one authority, awake there and asleep in the other game and put at its authority's place, a far player follows nothing, a
  hand-over, a game that ends wakes every MULE; mutant build `fake-worldmules-forget.so`), config mutant CONFIG_GROUP_ENEMY_AUTHORITY.
- **Not done, unknown.** Trucks and their riders (left native in every game). A MULE's stolen cargo and its postbox delivery (per game).
  The corpses (each game puts the MULE down and keeps its own corpse). Whether sleeping a camp's members leaves the camp's own
  bookkeeping alone is static evidence only. Whether a realized copy keeps the camp phase the authority has (the actor's phase is
  not copied). What the MULE manager saves of a teleported copy. Everything in the game: no run yet.

## Puppets and camps (group_enemy_puppets, group_enemy_camp_gate, group_enemy_restrain)

Status: **Experimental, static only.** The pure rules and engines are tested with mutants and the mod links, but nothing has run in a game. The rules
are ported from Stranded Together (TrollTaylor, commit 937adbe; see the credits).

- **Puppets** (`group_enemy_puppets`, on; acts only with `group_enemy_authority`). A MULE copy this game does not hold used to have its AI asleep and
  slid toward its authority's place. It is now also frozen with the game's own Occupied message (the sequence hold; the weapon switches off), placed
  by the authority's place (a transform set within 2 m, the actor teleport beyond it, at most twice a second) and its joints written from the
  authority's pose stream as before. It is never frozen when a game sequence already holds it, or when it is dead, hidden or asleep. It is given back
  (Occupied{0}, then shown and woken again, as that message hides it) when the authority's frames stop (1.5 s near, 3 s far), the copy leaves
  range, this game takes the member, or a cutscene ends (held while it plays and 2 s after). A copy that does not hold where it is put is left alone
  for 5 s. At most 12 nearest copies within 120 m are followed.
- **Camps** (`group_enemy_camp_gate`, on). A camp changes hands as a whole: how near a Sam must be scales with the camp's spread, a camp with a
  member in caution or alert is not handed to a Sam that is merely nearer, a camp is held 15 s after a hand-over and holds still when it changed hands
  twice in a minute. A camp this game runs no member of is decided by distance alone. The pause keep and the down-hold have rules but no input yet.
- **Hits.** A hit on a puppet is captured in the damage component (`mulehit.h`, not the shared OnHit stub; bola and strand attacks carry `FlagTied`).
  On the authority's awake copy, `Runtime::applyHit` checks live ownership, stale hit age (3 s) and target/component identity before applying:
  first through `mulehit::replay` (the normalized record queue), and when that is unavailable, refused or does not cover an admissible attack,
  through the game's own `DamageInfo` -> `entity+0x38` `OnHit` path (`enemyhit_apply.h`, `damageapply.h`) with the MULE serial prefix `0x5C`
  (guarded by `group_enemy_native_damage`, on by default where it can run: it needs `group_enemy_authority` and `game_thread`; per-member 300 ms serial
  dedupe, hit-point proximity snap within 25 m, never `0x180`, vehicle, bola or strand attacks; the joint is used only against a counted
  skeleton, and only life damage becomes the DamageInfo amount, so a conscious-only knockout takes the pool path). The native path has its
  own key (run live 2026-12-16, [VERIFICATION.md](../../VERIFICATION.md#mule-camp-authority-and-copies)); with it off, the record queue and the pools apply the hit as before, and
  `group_enemy_puppets` no longer gates it. A relayed hit is attributed by value, not to the local porter: the sender's body here is the
  context owner and its credit the game's own "no actor" id (`0x1fffff`), never the local porter's: a copy of another player's Sam has no
  `GameActor` id in this game (live 2026-12-13 every relayed hit was skipped for that), and the game's own knowledge route ignores the none id.
  A hit with no body for its sender here goes in with no owner and the same none credit.
  Echo suppression is exact: `damageapply::Ops::noteSynthetic` records the serial of each injected hit before its `OnHit`, and
  `mulehit::Gate` drops only a captured event id equal to one of those recent serials, so a genuine native id that happens to share the
  `0x5A..0x5D` prefix is kept. A zero-amount rope/bola record still passes the local send gate (`FlagTied`), so its tie gauge may be filled.
  `ENEMYHIT` and `mulehit stats` report the apply, echo, dedupe, guard, unattributed and restrain counters. The lab verb
  `mulehit replay off|on` makes the authority refuse the native record queue, so the D2 path can be proved deterministically; the
  `damageapply` line then carries the credited attacker id and the local porter's id, and the mulesam `relay` stage checks that
  the client's hit is credited to its body and never to the host's porter (with `MULESAM_NATIVE=off` as the host-only mutant).
  Game-free tests: `enemyhit-apply-test` (10 mutants), `enemyrelay-rules-test` (5 mutants), `damageapply-test` (4 mutants), `mulehit-test` (19 mutants).
- **Restrain** (`group_enemy_restrain`, on in the launcher's group play). A relayed rope or bola hit (`FlagTied`) fills the authority's verified tie gauge (`+0x1f8` set to
  `+0x1e8`, the game's own fill at `0x2b26584`) and, when `+0x6d4` says a full gauge decays, holds it full across ticks for up to 15 s while
  this game stays authority and the MULE stays live (`enemyhit_apply.h`, `enemyrelay_rules.h`). With the key off, no gauge write runs and
  `restrain_guarded` counts the skipped hits. The mulesam `relay` stage sends a lab bola hit (`attack 0x1e`, which the lab turns into a
  native, tied record) at the pinned authority and checks `ENEMYHIT restrain ... tie gauge X -> Y` plus a rising `restrain_applied`
  counter; `MULESAM_RESTRAIN=off` is the host-only mutant and must fail that check. The offsets are read from the code only.

## Keeping a copy off your own body (enemy_separate)

A copy this game follows has no physics capsule, and the push of the local Sam's body on it is dropped, so a melee step can go into the copy's
body (Stranded Together's issue #30). `enemysep.h` (game-free; `enemysep_test.cpp`, 6 mutants, `make -C mod enemysep-test`) has two parts.

- **The measurement, always on** (`tickEnemySep`, `mod_runtime_world.cpp`). Every 200 ms each copy of another game's member (trap members and world
  MULEs this game does not hold) is looked at, whatever the puppets do: no glue, slot or leash call is needed. The horizontal distance to the local
  Sam is kept for copies on the Sam's level (within 1.2 m in height) and, apart, at any height. The log line
  `ENEMYSEP closest 0.31 m (copy N) on the Sam's level; nearest at any height 0.31 m (copy N, +0.1 m up); M looks, L on the level, K inside 0.6 m;
  separation pushed P times, largest X m` is written at the first look, when either closest distance improves by 5 cm, and at most every 30 s
  while looks go on (`closest none on the Sam's level` when every look was at another height). Copies inside 0.6 m with `enemy_separate` off
  mean the key is needed; none, with the closest well over 0.6 m, means it is not.
  Two more lines say why nothing is measured: `ENEMYSEP tick running` once when the tick first runs, and, while no copy can be measured, one line naming
  the reason (`no porter pose yet`, or the counts of groups, walkers, authority entries and world walkers that were left out, or members known but run by
  this game or without a place), repeated when the reason changes and every minute while it holds.
- **The separation, off by default.** With `enemy_separate` the place a copy is about to be put at (the frozen puppet's place, the slide of
  `placePuppet`, the pose stream's place) is moved away from the Sam along the line between them to 0.6 m, its height kept, for a standing,
  conscious copy only: never one that is down, asleep, hidden or dead, or held by a game sequence (a tie-up, a carry, a grab). The copy's
  own actor is not touched, and an authority's place is not changed on its own game.
- **Not proven.** Nothing ran in a game. The pose stream's place is moved the same way, so a copy that animates in place may drift at most 0.6 m
  from its authority's place near the Sam.

## Gazers that notice every Sam (group_gazer_authority)

Configuration: `group_gazer_authority` (off by default; needs `group_enemy_authority`; not in the launcher). Status: In development,
following, sleeping and a whole hunt of one Sam beside another run live with two copies on one PC
([STATUS.md](../../../STATUS.md#group-enemy-authority-gazers)).

**What keeps this off by default (2026-12-22 audit; the default is unchanged).** Nothing game-free is wrong; what is missing is a live run: (1) both
Sams near one gazer (the puppet's actor update runs detection phase `+0x1a8`, whose effect on a puppet is unknown); a hunt and a grab of one Sam with the other
30 m away passed 2026-12-26; (2) the hand-over with three players and release/wake when the owner leaves; (3) whose a gazer is while its Sam holds his breath
(the breath itself is read right, 2026-12-26); (4) `dskit smoke gazerhp` with and
without the option; (5) Order 15's BT-area catcher fight with `host_fights` and `join_fights` while it runs. The launcher test asserts the key is never written,
so the launcher needs a checkbox as well once those pass. A gazer hunt starts through `HuntStart` `0x29b8d60` (pinned in `huntertar.cpp`; Stranded Together's `bt_sense` calls
the same function when the guest is found).

Every game has the same gazers (the floating BTs) with the same locator UUID, and each game's copy notices its own game's porter
only. With the option on, each gazer near this porter is a member of the same authority table as the MULEs: the game of the Sam it
notices runs it awake and native, every other game's copy has its AI asleep and is placed and posed from the authority's
(`mod/btworld.h`, glue in `mod/mod_runtime_bts.cpp`, research in `research/bt-multi-sam.md`).

- **Which gazers a game follows.** Every 200 ms, while a BT area is active here (the gazer manager's active-area count), each gazer that
  is alive, realized (LOD 2 with an entity) and within 60 m of this porter (80 m once followed), the nearest 12 at most. Nothing is
  followed while no other player is known within 250 m (280 m once followed; the same presence rule and 12 s grace as the MULEs). A
  gazer another game runs whose said place is within 60 m of this porter (80 m) is followed too, whatever its own copy's place or LOD
  here (it must be alive). A gazer without a locator (made for the moment by the game) is never followed.
- **Its key.** Bit 49 set (`bt_identity::memberKey`), the low 40 bits a hash of the locator UUID, bits 40 to 47 the epoch. It travels
  in the same STEER and ACT as the MULEs' keys and goes to the table.
- **Its authority.** The same table (hysteresis, hold, epoch, stale) with the interest `bt_authority.h` computes: a Sam is audible to a
  gazer within 12 m (6 m crouched, none with the breath held), 20 m per m/s of speed (half when crouched), 80 m in a vehicle; the nearest
  audible Sam wins; when none is audible the authority stays. A Sam that is down or caught is never chosen; a Sam a gazer holds keeps it
  (no hand-over in a grab) until the grab ends. The numbers are policy, not game constants.
- **What a game knows of each Sam.** Speed (from his positions, 0 after a jump of 40 m, at most 30 m/s), crouching, riding in a vehicle,
  caught and able (his presence flags and `able`), and holding his breath (the presence flag `Quiet`: bit 2 of `+0x168` of the game's own life
  component, `game_offsets.md` "Blood, stamina and battery"). **Unknown:** whether a gazer notices a scan with the Odradek: no validated reader
  exists in this build, it is read as false. A crouched, still Sam who breathes is heard within 6 m.
- **The authority's copy** is awake and native. It says its place and heading as an animation sample without records (a gazer has no
  animation manager the mod copies) and its joints through the pose stream.
- **Every other game's copy** has its AI asleep (`MsgSleepAIIndividual` on its DSAIIndividual, only when the chain validates:
  `btprobe.h`), is placed every frame, entity then actor, between the last two samples, and its joints are written from the pose
  stream (`poseShape` of its own skeleton, wrapped pose handlers). A gazer that cannot be put to sleep with its detection suppressed
  is left native.
- **What the puppet cannot do, and what it still can.** Its AI is asleep (no hunting, no grab action) and the update of its knowledge
  component (`0x29a84c0`, the detection rate, last-known facts, noise and breath notices) is skipped for it by a wrap of that vtable
  slot, byte-pinned, per component, undone on release. The actor bit `+0x88` bit 1 (skips the whole actor update) is NOT used: whatever
  else reads that bit is unknown, and it would also stop the life poll. Still possible: the actor update `0x2995210` still runs its
  own detection phase and distance to this game's Sam (the feedback phase byte `+0x1a8`, the timer, the id `+0x1b0`), and the entity's
  other components (damage, floating, cord, background music) run; whether that phase byte alone can start the detection sound or HUD
  is unknown. The skip set holds 16 components (btprobe's lab pause shares it); the wrap stays installed after release with an empty set,
  so every knowledge component runs the original.
- **Hits.** A puppet's life lost between two polls (actor `+0x180`, only this porter's blows can lower it: its own AI is asleep) goes to the
  authority as a hit without a native record and counts as threat; the authority lowers its awake copy's life by that amount and at zero
  uses the game's own destroy (`bts::nativeDestroy`). The existing `group_enemies` gazer-dead events still spread a destroyed gazer by its
  UUID to every game, so a gazer killed on the authority is destroyed in the others. The puppet keeps the life it lost.
  That event carries the killer's damage cause (hematic or another), written to each game's copy with its own player as
  the killer before its life, so the game's own damage and death notifies carry them and a mission that counts the kill
  (order 15's hematic kill) counts it in every game (`game_offsets.md`, "A gazer's defeat cause"; the cause seen live
  2026-12-07, the killer not yet).
- **Puppets only once asleep.** A copy whose AI cannot be read or put to sleep stays this game's native copy and is
  asked again every second (the log says why once, until it sleeps); it is never recorded as a puppet while awake.
- **Epochs survive forgetting.** A game that stops following a gazer (its porter caught, out of reach) keeps the
  gazer's last epoch, so its next claim is later than the one the other games hold. An authority not heard for 3 s
  loses to any other game's claim, whatever its epoch. Live, without these, re-claims restarted at epoch 1, every
  other game refused them, and their puppets stood still.
- **Hand-over and release.** As the MULEs': the new authority's copy is woken with its place kept, the old one put to sleep; a copy this
  game stops following is woken only when its actor is in the look just read and its AI still reads asleep (address, UUID), its knowledge
  skip is lifted and its pose wraps are put back; a copy that is not in the list any more, or a world change, drops the records without
  a call; with no readable list a slept copy is kept to try again.
- **Lab.** `worldbts STAMP` prints one `WORLDBT key K uuid U actor A player P epoch E mine yes|no puppet yes|no asleep yes|no wrapped
  yes|no life L interest_self I porter_m M at X Y Z` line per followed gazer and a summary; the log has `WORLDBT` lines for each claim,
  sleep, wake and hit and a summary every 10 s, `AUTHORITY world gazer` for each hand-over.
- **Tests.** `btworld_test.cpp` (keys, which gazers, the remote picks, speeds and observations, the release, the hits, two games on one
  gazer through the shared table; mutants ALONE, DEAD, NO_BODY, NO_KEEP, REMOTE_SELF, NO_CAP, TELEPORT, SPEED_STALE, CAUGHT), the
  bit-49 keys in `trapsteer_test.cpp`. The fake world has no gazers: there is no fake-world test.
- **Not done, unknown.** The catchers and the hunters' hands (not followed). Pitch and roll of a puppet (placed upright by heading).
  Whether the actor update's detection phase of a puppet has a visible or audible effect. A scan as noise.

## Another player's hunt (group_bt_hunts)

Configuration: `group_bt_hunts` (off by default; needs `group_enemy_authority`; not in the launcher). Status: In development, a whole
hunt seen from the other game live on 2026-12-26 ([evidence](../../VERIFICATION.md#jobs)).

When gazers find a porter the game makes a *hunter area* round him: the hands, the tar and the rain. It makes one for its own player
only, so a friend two steps away saw a Sam who struggles with nothing. With the option on, the game of whoever is hunted says so with the
enemies' message (section 8 of the ACT payload, `mod/enemyhit.h`; the relay passes it on unread and older games skip it): hunted or
dragged, the kind, and the place. Every game within 150 m then makes an area there with the game's own builder (`mod/hunts.h`).

- **The builder** `0x29b9180` makes an area of any place and target. With nobody as the target (`0x1FFFFF`) it has no music and no hold on
  this game's Sam. The tar and the hands are the game's own.
- **While it is up** its place is written (component `+0x90`), and whether the hands look for somebody or drag (`+0x108`). Two bits of
  `+0x8b8` are cleared: that it ends when no gazer of this world hunts, and that it speaks to the player.
- **Its end** is the game's own message to the area, `0x7b6ce2af`, once the other game has said nothing of it for 1.5 s, or he is more
  than 180 m away. After a load nothing is given back: the area went with the old world.
- **Six at most** at a time, the nearest: the game has ten places for tar in all, its own among them.

Only an area this mod made is ever written to: it is found in the game's list by its entity, with nobody as its target. Code of another
game build is refused by its first bytes, and then nothing is shown.

Tests: `mod/hunts_test.cpp`. Lab: `puppet.cargo huntshow at X Y Z`, `tar 1|0`, `move X Y Z`, `off` shows one at a place of one's choice.

## Cleared areas (group_cleared)

Configuration: `group_cleared` (on by default; acts with `group_enemies` and `story_shared`, so only in a group's one shared story). Status: In development,
built and tested without a game ([STATUS.md](../../../STATUS.md#group-cleared)).

When a catcher is defeated the game leaves a cleared sphere (centre, radius, five minutes): `BringCatcher` refuses inside it and the weather there reads clear.
A player who was near the fight but whose game had no copy of the catcher showed (a game's copy of it exists only near it) did not get the sphere. Now
every game that sees a new sphere appear (`DSCatcherManager` `+0xa8` count, `+0xb0` list, entry {x, y, radius, seconds left}) says it once as a server `cleared` world
event (rule `enemies`, kept 300 s in memory, [server-api.md](../server-api.md)); every other game of the story that does not have a sphere within 3 m
of it adds one with the time that remains (what was said minus the age, minus the time since it was heard; nothing under 5 s, up to 8 tries).

- **Late joiners.** The server holds the event for 300 s, so a player who joins within five minutes of the fight gets the sphere; one who joins later has nothing
  to get (the sphere has ended).
- **Quiet.** A sphere that is already in a save when the world loads is not news. Nothing is said or written while the fight's own shown copy (`host_fights`, `join_fights`)
  or its 60 s clear-away window is on: that path adds and removes the sphere itself.
- **The write.** The mod appends one 16-byte entry to the manager's list when there is room; with none it calls the game's own array grow `0x1907990` (code pinned) and
  reads the new pointer and capacity back. It writes the entry before the count, at most 256 entries, and does not set the manager's flag `+0x204` that the game's own append
  sets (nothing reads it: unknown). The Xbox build has no pinned grow; there it only writes in place and says when there is no room.
- **Stranded Together.** Checked (`bt_mirror`, `bt_void`, `bt_sense`, `bt_markers`, `bt_catcher`, v1.0.15): no cleared-sphere sharing there; nothing taken.
- **Not run in a game.** Whether the sphere keeps the BTs and the catcher away from the player who got it, and the count, are unproven live.

## A gazer another player hurt (group_gazer_health)

Configuration: `group_gazer_health` (on by default; acts with `group_enemies`, needs no `group_enemy_authority`). Status: In development ([STATUS.md](../../../STATUS.md#group-gazer-health)).
Reference for contributors. The design is Stranded Together's BTHP (TrollTaylor, with their permission).

Kills were shared already (`gazer` world events). Lost life was shared only under `group_gazer_authority`, off by default. `bts.h` `GazerHp` shares it for
every gazer a player's game has, whatever the number of players:

- **Said.** A game that sees one of its gazers lose 2 % or more of the most life seen for it says its share of life in permille, at most every 500 ms per
  gazer, as a server `bosslife` event whose key is the gazer's key with bit 52 set. The server keeps one entry per key (the next say replaces it, 300 s);
  a server or mod that knows no gazer life ignores a key it has no boss for, so older ones work unchanged and need no new event kind. Nothing is said while no
  other player is near (the relay's roster); the baseline still follows, so a player who arrives is told at once, and a gazer that stays hurt is said again every 5 s.
- **Several at once.** With the share goes `dealt`: how much of the gazer's life this game's player took altogether, in permille of the full life, never what was
  written here from others. The server adds up what each player took and answers with what is left, `min(said, 1000 - sum)`, at least 1, to everyone and also to who said it
  (`world/api.cpp`). So two blows at the same moment both count (Stranded Together v1.0.16 fixed the same). A say repeated counts once; a `dealt` below the last one is a game begun
  anew and adds to what was there; a blow another's share was written over before it was said is said at the next look. The gazer's death (`gazer`) ends the sum. A say without `dealt`
  replaces the share as before.
- **Written.** A game that has the gazer (a living one, not one the game made for the moment, with one locator in this game) lowers its copy to the same
  share of its own full life: never raised, never to 0 (a death is the `gazer` event's), a difference under 0.5 % of full left alone. A say for a gazer not streamed in
  is held for 30 s. The write moves the baseline, so it is not said back.
- **With the authority.** Under `group_gazer_authority` the scheme carries blows one way only: a puppet's lost life goes to the authority as a hit
  (additive), and nothing sends the authority's life back to the puppets, so they showed full life. `GazerHp` closes that without counting a blow
  twice: the authority's game says its gazer's share like any other; a puppet says no share (it learns the full life and takes the authority's
  share, lowered only), and the authority's game takes no share from anyone (the hit already lowered it). A life written to a puppet is entered as
  seen, so the hit path does not say it back as a blow. A game that does not run `group_gazer_authority` says and takes shares as before; its blows
  do not reach an authority's game.
- **Unknown.** The share is of the most life this game saw for the gazer; a game that first saw it already hurt takes that as full.
- **Lab.** `gazerhp read STAMP` prints a `GAZERHP row key K life L full F permille P lod D m M` line per living gazer within 150 m and `GAZERHP row=end`;
  `gazerhp hurt PERCENT STAMP` lowers the nearest gazer with a body by that share (a test blow, then said as any drop); `worldbts` ends with `GAZERHP said N heard N written N pending N held N`.
  The log has `BTHP a gazer was hurt here` and `BTHP another player hurt a gazer`.
- **Tests.** `bts_test.cpp` (three games, the gap, the step, not raised, not to 0, held, nearby, skipped, a puppet that learns and says nothing; mutants BT_HP_DYNAMIC, SKIP, MUTE, NOISE, GAP, NEAR, HOLD, ZERO, RAISE, ECHO). No run in a game yet.

## Enemies that perceive every Sam (group_enemy_perceive)

Configuration: `group_enemy_perceive` (on by default, inert without `group_enemy_authority`), `group_enemy_perceive_apply` and
`group_enemy_perceive_pick_apply` (they write to the game; both on in the launcher's group play). Status: Experimental, the stimulus and
its record in the player channel run live ([STATUS.md](../../../STATUS.md#group-enemy-perceive)). Reference for contributors.
Stage 1 of taking the partner mod's enemy targeting: the mechanism is Stranded Together's (TrollTaylor, with their permission), see the addresses in game_offsets.md.

**What the game does today, and what main already does.** An enemy sees a Sam through a visual stimulus in the AI manager's pool; a
stimulus whose id has the player type counts as a player, and the sensor turns only the FIRST record of the player channel into a
notice. The bodies this game draws for the other players have no stimulus, so no enemy in this game ever perceives them. Main
therefore runs each camp or trap member in the game of the Sam it engages (`group_enemy_authority`: nearest able Sam with hysteresis
and threat, `authority.h`), shows every other game an asleep copy, and gives a member without a camp its own game's porter by the
mod's sight rule and a notice (`muleengage.h`). The lab routes that tried to make an awake member target a body by redirecting the
actor lookups were refuted live and removed (research/multi-sam-authority.md).

**What this adds, inside one game.**

- **A stimulus per body** (`perceive_stim.h`). For each other player whose body this game draws, is able, not in a cutscene or a
  safe zone, has a fresh pose and has a realized awake enemy within 300 m (340 m kept), at most 8 at once, the mod makes a node in
  the visual pool with the game's own create call, this game's porter's resource, their id and the body's agent, and writes the
  body's place (+ the resource's height offset), velocity (finite difference, zero after a jump over 2 m, at most 12 m/s) and
  visibility (0.6 crouched) every tick. The rules are `perceive.h` (`Tracker`): a body that may not be seen is released at once, one
  that is only far or stale after 2 s.
- **A two-step release.** The node names the body's agent, which goes away with the body. Step 1 makes it invisible (multiplier 0, id
  "no actor", off byte, agent cleared by a compare-exchange; its thread-safe copies too); step 2, two ticks later and only while the
  node is still the invisible one the mod made, resets the off byte and calls the game's remove under the pool lock. A detour of
  `World::RemoveEntityNow` does step 1 for a body the game is about to free, on any thread, with atomic stores only.
- **A pick** (`Picker`, `Sensor`). For each enemy that reaches the sensor result with more than one player's record in the player
  channel, the pick chooses the player it attends to, among this game's porter and every body it perceives: only the one seen; the
  one that hit it (after the pick was held 1 s); else the nearest by `authority.h`'s measure (a threat point is worth 10 m, at most 4),
  changing only when another is better by 8 m and the pick was held 2.5 s; a pick not seen for 1.5 s is dropped. A player who is
  down, caught, in a private room or cutscene, in a safe zone, or whose body is not shown is never picked and their record is never first.
  `Sensor::process`, in a detour of `ProcessSensorResults`, swaps the picked player's record to the front (or empties the bucket for that
  call while the pick is hidden for a moment). A player's blows feed the pick from the authority table (the highest threat and the latest time any awake member this game runs has on them, `Table::threatOf`: one figure per player, not per enemy, because the sensor does not know which member an AI is).

**Where it runs.** `Runtime::tickPerceive` (`mod_runtime_perceive.cpp`, row "tickPerceive" of the tick table, every 100 ms) builds each other player from `othersShown` (shown, able as the authority scheme reads it, the body's entity from the body pool, the pose's age), the awake members this game runs (`eachAuthMember`, not puppets, not asleep) for the distance to the nearest enemy, and `perceive::Tracker` orders the stimuli. A player is in a cutscene or event when the core hides their body without a private room; this game's loading, event or a game event on gates every body. **Safe zone: no reader exists** for another player's job zones, so that input is always false and a player in a start or finish zone is not yet kept out. Without `group_enemy_perceive_apply` the tick only plans and counts (a line `PERCEIVE` every 10 s); the fake world has no game calls, so it never writes. With the detour on, that line ends with the player channel the last sensor call read (bounded to four records: whose record it was taken for, its metres, the stimulus's raw GameActorID), so a live run can tell an empty channel from a channel holding only this game's porter: the stage 1 notice check (`kit/perceive_live.py`, `far_body_in_player_channel`, and the apply-off control `off_no_player_channel_record`).

**What it does not do.** The enemy's aim (`CanShoot`), turn, range check and walk, and the MULE's cargo and carrier tasks, still resolve
"the player" to this game's porter, so an enemy that perceives a body does not yet shoot at, turn to or walk to it. That is stage 2, with
the hit relay. Whether the first stage's notice makes an enemy react at all is not known (record below).

**Safety.** Nothing is written to the game unless `group_enemy_perceive_apply` is on; the sensor detour needs
`group_enemy_perceive_pick_apply` too. Every call checks the pinned prologues first (`perceive_stim.h`); a node is only touched while it is
in the live list with the mod's agent and resource. The game's remove takes a node only when its resource lasts for ever, so a
porter whose resource does not is never given a node.

**Tests.** `perceive_test.cpp` (29 mutants, `make -C mod perceive-test`): eligibility and tracking, the motion, the pick, the bucket plan,
the driver on a fake pool (the release order, the guard, a guard still writing while a remove is due, refusals) and the bucket on fake
memory. Addresses and verdicts: [game_offsets.md](../../../mod/game_offsets.md#enemy-perception-of-another-players-body-stranded-together-d3-stage-1-static).

## The same MULE health on every screen (group_enemy_vitals)

Configuration: `group_enemy_vitals` (on by default; it acts on the members the authority scheme runs: a job trap with `sync=authority`, and with `group_enemy_authority` the world's camp MULEs). Status: In development ([STATUS.md](../../../STATUS.md#group-enemy-vitals)).
Reference for contributors. The design is Stranded Together's VITALS (TrollTaylor, with their permission); the transport is the condition the authority already says.

- **Who sends.** Only a member's authority. Its game says each member's condition, life and stamina (permille of full) in the ACT payload
  (`enemyhit.h` Say, a change at once, every 500 ms otherwise), to the games that follow a copy. No new message.
- **What a follower does.** `enemyhit::follow` turns the latest word (not older than 3 s) into the pools of a copy it does not run: life and
  conscious pool of the MULE damage component (`+0x1EC`, `+0x1F0`) and the actor's, clamped to [1, full], a pool within 0.5 of the word left
  alone, the value raised as well as lowered (regeneration). Nothing is written to a copy that is down, asleep or dead, when the authority says
  it is down or a pool of it is at the floor (that is the condition's), while a hit of this game's player on the copy is not yet acked, or to a
  soldier (its warrior damage component has another vtable: read only). The write moves `hitSeen`, so this game's player is not credited with a
  hit; `localHit`'s restore puts back the same word. The sleep gauge (`+0x1F4`) is not sent.
- **Hand-over.** A new authority starts from the old one's last word (`Conditions::lastWord`, kept up to 60 s until the next authority speaks,
  the member is forgotten or reset), not the word the 3 s age limit has just dropped.
- **Failure.** A write that does not read back in the component three times in a row turns `group_enemy_vitals` off (`ENEMYHIT vitals off: ...`); the rest of the enemy sync goes on.
- **Lab.** `authority mute SECONDS STAMP` makes this game send nothing to the relay (STEER, ACT) for that long: its members' authority goes silent for the
  others (`authority.h` StaleMs); 0 ends it. `ENEMYHIT followed key K from P life a -> b of F stamina c -> d of G` per write (first 8, then every 200th);
  the `AUTHORITY` rows carry each copy's `life`/`stamina` now/full.
- **Tests.** `enemyhit_test.cpp` (follow, FollowPin, lastWord; mutants FOLLOW_DOWN, FOLLOW_FLOOR, FOLLOW_CLAMP, FOLLOW_TOLERANCE, FOLLOW_PIN, LAST_WORD_GATED,
  LAST_WORD_FOREVER, CARRY_RAISE), `authority_test.cpp` (the mute verb; mutant MUTE_RANGE). No run in a game yet.

## Corpses (group_corpses, group_corpse_apply)

Configuration: `group_corpses` (on by default, acts with `group_enemies`), `group_corpse_apply` (on by default). Status: Experimental: the hide,
the show and the final hide run live in two copies on one PC 2026-12-16 ([VERIFICATION.md](../../VERIFICATION.md#a-dead-mules-corpse-shared-group_corpses-group_corpse_apply));
a real carry to an incinerator and a second PC are not run yet ([STATUS.md](../../../STATUS.md#group-corpses)).

A MULE's down is shared by its locator UUID (above). What happens to the corpse afterwards is shared the same way: it lies, a porter carries it, or it
is gone (incinerated, voided out or removed). Before, each game kept its own corpse: one player carried it to the incinerator and the other games
still had it lying, to be carried again or to void out where nobody expected it. The states ride the existing `mule` world event, whose value is the
defeat kind 0..2 for a live down, 3 for a corpse that lies, 4 for one a porter carries and 5 for one that is gone. A game that does not know 4 and 5
ignores them, so older builds are safe. The server needs nothing new.

- **Saying it.** Every look at this game's MULEs, a dead one picked up (a parent entity appears) says 4, one put down says 3, one missing or removed for
  three looks in a row says 5 (the census loses an unloaded corpse for a moment; an unloaded corpse is not missing). A corpse the news says another
  game carries or has disposed of is not said again from here. The first look only learns, and a world change forgets.
- **Hearing it.** The newest server revision of each MULE wins; gone is final, so an old lying or carried event heard late never brings it back.
- **Acting on it.** A copy that still stands when the news says carried or gone is put down by the game's own defeat first (a corpse that lies is the down event above; a MULE some game runs keeps its authority's condition). A dead copy another game carries or has disposed of is
  hidden (the actor's own hide, vtable `+0x48`), unless a porter of this game carries it (never taken from their hands); a copy this game hid is shown
  again when the news says it lies. Hiding is a native call: without `group_corpse_apply` the log says what would be hidden and nothing is called.
  Two porters carrying one corpse is only logged.
- **Voidout risk.** A corpse left lying is a voidout risk in every game that has it; disposing of it in one game now disposes of it in all, so the risk
  ends everywhere. Whether hiding the copy stops the game's own necrosis timer on it is not known (the corpse list at `+0x1760` of the AI manager
  is read, the timer is not).
- **Not covered.** Homo Demens and other human enemies: the MULE census does not list them. The rules are keyed by UUID and carry over when it does.
- **Tests.** `corpse_test.cpp` (the edges, the table, the acts; mutants CORPSE_VALUES, UNLOADED, ECHO, GONE_HASTY, STALE, GONE_FINAL, CARRIED_HERE),
  `unit.cpp` (the keys). Design from Stranded Together's corpse states (`docs/enemy-sync.md` section 35), rewritten for N players.

## The baggage gate (group_baggage_gate, group_baggage_gate_apply)

Configuration: `group_baggage_gate` (on by default, acts with `group_enemies`), `group_baggage_gate_apply` (on by default). Status: Experimental:
run live in two copies on one PC 2026-12-16 ([VERIFICATION.md](../../VERIFICATION.md#the-baggage-gate-group_baggage_gate-group_baggage_gate_apply));
the cargo menu's move into a MULE post and a second PC are not run yet ([STATUS.md](../../../STATUS.md#group-baggage-gate)).

Every move of cargo into a slot asks the game's can-move check (`0x2cd2390`) first: the cargo menu, a MULE's grab and the baggage manager's queued
requests all do. A move into the pack of a MULE this game follows for another game (a puppet here) is refused with the game's own reason 3, so a piece
never lands in a body that is not the one deciding (it would be lost when the other game reloads); which MULE is known by the destination's carrier
component (`+0x28`, the pointer a MULE holds at `actor+0xe58`). A move into a MULE post is refused only while this game follows MULEs and runs none
itself. A MULE this game runs takes and delivers as usual, also in a camp split between two games (the first rule, refuse while any puppet is held,
stopped every MULE of a split camp in both games, live 2026-12-16). Who may take cargo another player holds is not this gate: the case ledger vetoes the pick-up record. The detour is a native
write: it is installed only with `group_baggage_gate_apply`. Tests: `baggagegate_test.cpp` (the rule, the pins and the detour's bytes over a fake code
space; mutants BAGGAGEGATE_POST, OFF, AUTHORITY, BACK, SPLIT_POST). The log says `BAGGAGE checks N refused N unread N puppets yes|no (carriers N, runs yes|no, own MULE moves N)`.

## Thrown items and war shells

Status: In development (2026-12-12; war shells drawn on the other screens, run live 2026-12-16; the launcher freeze, run live 2026-12-17). Game-free coverage includes the
war shell producer, the war shell receiver, the player throw sender for grenades and the multi-rod, the bounded receiver
lifecycle, opt-in visual placement for five cinematic props, and the launcher freeze (each war shell shows once).

The channel is wired (`Runtime::tickThrows`, row "tickThrows" of the tick table, with `shot_sync`; `tickShots` hands every SHOTTED payload with the magic `TH`
to `throwrules::Channel`, which decodes it strictly into the per-source table, and the samples a game queues go out as SHOT 118 in turn with the shots, one
shared rate: a shot goes first unless a throw is waiting and the last payload sent was a shot). The war sections' launcher fire is the channel's first
producer (config `war_shells`, on by default where it can run; run live 2026-12-16 in a war area): a detour on `0x2df9460` observes a valid launcher fire and calls the original (unless the freeze holds that launcher, below), reads the newest shell
from the launcher unit's shell list after it, checks the DSShell (or known derived shell) vtable and tracks its root once a tick; `Runtime::tickWarShells` queues the flight as `TH`
samples and `tickThrows` sends them. A game that is not the launcher's authority stops sending. The authority's sender ends a shell with a burst flag once the shell's own burst state (`shell+0x434`) turns on, and
tags each sample with its launcher (the launcher locator's UUID folded to 16 bits). The receiver draws the other games' war shells (config
`war_shells_draw`, on with `war_shells`): no film prop of a shell exists, so `throwprops::Manager` moves a stand-in carrier (the grenade cinematic prop)
along the sent arc and puts the shell's own effects on it with the game's add-effect call `0x2421f50`: the trail and the drop whistle in flight, the
explosion effect at the burst, where the carrier is held for the effect's life (1.5 to 6 s). The effects are those of the shell resource this game's own
launcher with the same tag uses (each fire teaches it; the newest learned when the tag is unknown), each resource checked against its known vtable before
use. No shell, explosion or damage entity is made, so nothing in the receiving game is hurt. The launcher freeze (config `war_shells_freeze`, on with
`war_shells_draw`) stops the same shell showing twice: every game loads the same launchers, so a receiver also fired its own. A game that hears another
player's shells of a launcher tag (from the received throws: the tag, the sender and where its shells start) holds its own launcher with that tag while
its own authority rule (`throwrules::launcherAuthority` over every place, the sender as the current authority) names that sender, the sender stands within
400 m of the launcher (the range it sends in), every player's place was read, and a shell of it was heard within the last minute. The detour then reads the
actor's locator before the fire (its tag and shell resource) and returns without calling the fire. The launcher's update has already counted the shell
off and restarted its interval before that call, and the fire only makes and launches the shell, so a held launcher keeps its rhythm and makes nothing;
the held fire still teaches the shell's look. A game alone hears no shells and holds nothing; the authority never hears its own; two games that both
think themselves the authority both fire (as before), never neither. A receiver's held launchers make no shells in its own game, so their shells cannot
hurt its Sam there. The player throw sender is the channel's second producer (config
`throw_send`, on in the launcher's group play): a detour on `0x291a750`, the one function in the pinned game that writes `DSThrowable+0x430`, always calls the original, checks the
returned entity's `DSThrowable`/`DSJavelin` vtable and reads its weapon, ammo, thrower and root; `Runtime::tickThrowsSend` tracks the entity once a tick and queues
only this game's own Sam's throws as `TH` samples. `tickThrows` also runs the receiver's bounded lifecycle every game tick, online or not, on the game-thread clock,
and when `throw_props_apply` is enabled drives `throwprops::Manager` to place and clean up exact safe visual props. The other throwable
sources (enemy and puppet throws, airplanes and fixed guns) are not built. The logs say `THROWS sent .. heard ..`, `THROWPROPS ... | war drawn N flights N bursts N ...`
(when `throw_props_apply` or `war_shells_draw` is on), `WARSHELLS draw: tag T resource R (its launcher's|the newest learned) flight effects N impact effects N`,
`WARSHELLS fires .. sent .. launchers N held N doubled N holding N heard N` (held: fires the freeze held; doubled: own fires of a launcher another game was
sending at the time, a shell shown twice), `WARSHELLS hold: N launcher(s) held here ...` when the held set changes, and `THROWSEND ejects .. sent ..` every
30 s once anything is heard or sent. `mod/throwrules.h` holds the pure rules, tested
without a game (`throwrules_test.cpp`, 18 mutants, the channel's four and the lifecycle's four among them); `mod/throwprops.h` holds the receiver-only visual placement and cleanup rules, bounded manager and code pin (`throwprops_test.cpp`, 14 mutants); `mod/warshell.h` holds the fire's authoritative
chain, the authority gate, the flight tracker, the freeze (heard launchers, its verdict, the held set, the detour's question) and the detour
(`warshell_test.cpp`, 23 mutants); `mod/throwsend.h` holds the native ejector's chain, the
own-authoritative gate, the flight tracker and the observation detour (`throwsend_test.cpp`, 14 mutants).

- **Thrown items on the other screens.** Grenades, blood, electric, smoke and EX grenades, launcher shells, a MULE's spear and war shells are entities of
  their own, not bullets, so the shot replay does not carry them. The thrower's game streams the flight as samples inside the shot channel's
  payload (magic `TH`, no new wire type); the others draw a collision-off prop along the arc and never create a throwable, so a receiver cannot be hurt.
  One table per source, 16 throws a source, a stale throw ends after 1.5 s, a far one is not drawn.
- **Player throw capture (`throw_send`, on in the launcher's group play).** `mod/throwsend.h` observes the native ejector `0x291a750` (the one writer of
  `DSThrowable+0x430`) with an `R11_13` detour that always calls the original and never writes: after it returns, the hook reads the entity (vtable must be
  `DSThrowable` `0x3d9c520` or `DSJavelin` `0x3e026c8`), `+0x430` weapon, `+0x431` ammo, `+0x358` thrower (`[+0x358]-0x20`) and the root at `+0xC8`.
  `Runtime::tickThrowsSend` sends a valid eject only when it is this game's own Sam's (`thrower == local porter`), online, settled, a weapon kind with an exact
  receiver prop (`Lethal`, `Hematic`, `Electric`, `Smoke`, `Spear`), within `SendRangeM` (200 m) and under the live cap. Enemy, AI and puppet throws fail closed
  (`NotOurs`), as do unknown classes/weapons and every non-exact kind. The flight is bounded (`Tracker::Max` 16, `MaxLifeMs` 15 s, one sample per 100 ms of
  movement or 500 ms at rest); a throw ends with `FlagGone` when its vtable or root becomes unreadable, or without it after the lifespan. It creates no prop and
  writes no game object (no damage, ownership or attach).
- **Bounded receiver lifecycle.** Even with `throw_props_apply` off, the table retires its own rows: an ended throw keeps its final sample for
  `RetainMs` (1 s) for a downstream drawer and then frees its slot; an ended id is remembered `TombstoneMs` (60 s), so a frame after an impact is a duplicate
  and a frame after the throw went stale is refused as stale instead of restarting the retired throw; owner id 0 is not a player and is refused; an owner
  with no rows left is forgotten `SourceIdleMs` (60 s) after its last frame, freeing one of `SourcesMax` for a new player. The windows are bounds: a frame
  older than `TombstoneMs` may start a new throw rather than be remembered forever. The duplicate-sequence rule is unchanged.
- **Receiver visual placement (`throw_props_apply`, on in the launcher's group play).** `mod/throwprops.h` reuses the pinned cinematic prop spawner in `mod/held.h`
  (`CreateSpawner`, `StartSpawner`, `RealizeSpawner`, `CancelSpawner`, `RemoveEntity`, `SetVisible`, entity vtable+`ResourceRef` identity check and
  `teardownPlan`) plus pinned `Entity_ExportedSetWorldTransform` (`0x2361ea0`) to place and update free (unattached) `DSControlledEntity` film props along the
  predicted arc (`throwrules::predict`). Only the five exact pre-existing safe descriptors in `held.cpp` are accepted: `Kind::Lethal` (`w_grenade`,
  `demo_grfl_main_def`), `Kind::Hematic` (`w_blood_grenade`, `demo_grbl_main_def`), `Kind::Electric` (`w_electric_grenade`, `demo_grdc_main_def`),
  `Kind::Smoke` (`w_smoke_grenade`, `demo_grsm_main_def`), and `Kind::Spear` (`w_multi_rod`, `demo_mrod_main_def`). Every non-exact or unsupported kind
  (`Kind::WarShell`, `Kind::Ex`, `Kind::Shell`, `Kind::Enemy`, `Kind::Other`, `Kind::None`) fails closed (`Refuse::Unsupported`, nothing spawned). Guards:
  receiver-only identity (keyed by `{source, id}`; `source == 0`, unknown local `self == 0` and `source == self` are refused; `alive` identity checked before
  every transform write), range (`DrawM` 250 m), lifespan (`MaxLifeMs` 15 s, `StaleMs` 1.5 s, `LoadTimeoutMs` 5 s, immediate cleanup on `ended`), bounded caps
  (`MaxProps` 8, `PerSourceProps` 4, `BeginsPerTick` 1), world-change forget without native teardown, and no ownership or damage transfer (no `DSThrowable`,
  `DSShell` or `DSWeaponEntity` created, never attached to an actor).
- **Missing proofs before live or broader prop support.** (a) Exact `DSControlledEntityResource` path and GUID for `DSShell`, `DSMortarShell`,
  `DSPoisonGasShell` (and `Ex`, `Shell`, `Enemy`, `Other`): until proved, those kinds stay fail-closed; (b) live verification that an unattached `demo_*`
  cinematic prop moves cleanly under `Entity_ExportedSetWorldTransform` without collision or a mover overriding it, and that `held::parseGuid` byte order
  realizes live; (c) the war shell's transform at `shell+0xE0` read into the sample (currently identity orientation), and a live run of the player throw
  sender, which is static-only so far.
- **Whose hit.** A thrown case (attacks 0x104..0x106) and a throwable's blast name no attacker; the porter within 40 m of the target, or whose throw landed
  within 30 m in the last 15 s, gets the credit; two about equal get none.
- **War shells.** In WW1, WW2 and Vietnam each game runs its own shell launchers. The rule: the porter nearest to a launcher (within 600 m, with a hold
  against flapping) is its authority; every other game's launcher makes no shell and draws the authority's shells. The producer sends only the authority's
  shells, and only when every player's place is known; otherwise it sends nothing and the game runs natively. Airplane bombs and fixed guns have no lever
  yet and their behaviour is not read.

## How the mod reads the world's enemies (actor census, entity registry; entity_listener)

Configuration: `entity_listener` (off by default; developer). Status: the census is in every build; the listener is not yet proven in
a live game.

- **One read per tick.** The game's actor manager lists its units (MULEs, camps, gazers, catchers and the rest) and each unit its actors.
  The mod reads that list at most once per tick (`mod/census.h`, `mod/tickcensus.h`), and every feature of the tick reads the MULEs,
  camps, gazers and floating carts from it. The mod's own changes (a MULE put down, a camp alerted, a gazer destroyed, a cart made or
  moved) read it again. One bound for every reader: 1024 units (the game grows the list without a limit; 18 to 19 units live), a pool's
  ids within 0x2000 (the game's own limit). An actor's id is found as the game finds it: its upper part is the unit class's index
  (MULE 1, camp 2, catcher 7, gazer 8), not the unit's place in the list.
- **Identity** (`mod/entityreg.h`). In this order: an entity UUID of version 3 (placed in the level: equal on every copy); the actor's
  locator UUID (equal on every copy); an id given by whoever made it; none otherwise.
- **The world's listener.** With `entity_listener`, the mod adds one listener to the world's list and hears every entity added and
  removed (adds come from worker threads too, so they are queued and taken on the next tick). Once a minute it logs
  `ENTITYREG <n> entities; adds <a> on the game thread, <b> on others; removals <r>; dropped <d>`. It is taken out of the world before
  the mod unloads, and added again in each new world.
- **Tests.** `make -C mod census-test` (fake actor manager: the bound, bad entries, the readers' forms, one build per tick, by-id lookup,
  the identity rule, adds from four threads, the actor indexes, the listener's place; 12 mutants).
- **Not done, unknown.** The listener in a live game (whether the world calls anything else on a listener, and that removal before
  unload is enough). The registry is not seeded with the entities already in the world when it starts listening.
