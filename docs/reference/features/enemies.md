# The world's enemies in group play

MULEs, BTs, roads, footpaths and structure levels shared through the server, and MULEs kept in the same place.
Engineering reference. Paths are relative to the repository root; a file name without a folder is in `mod/`. The
server side: [What happens to the world's enemies](../server-api.md#world-events),
[MULEs in the same place](../server-api.md#mule-steering), [Roads paved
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
down in the others' games with the game's own defeat; a camp he alarms is put on alert in theirs; a gazer he destroys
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
porters' walks near him ([Footpaths walked together](../server-api.md#footpaths-walked-together)), but only once after it signs in or loads and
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

Configuration: `group_enemy_positions` (off by default).

`group_enemies` shares who is down and which camp is alarmed; each game still walks its own MULEs, so two players raiding
one camp saw its MULEs in different places. With `group_enemy_positions` (needs `group_enemies` and `others`) the MULEs of a camp stand in the same places for the players near it, through the
relay (`groupmules.h`):

- **Enemy groups.** The MULEs are grouped by the cell of a 128 m grid they stand in (the game's flat axes). Every 200 ms
  the mod samples its standing MULEs within 80 m of its porter (100 m for one already sampled; at most 12, the nearest;
  `enemy_poses.h` Sampler, so riders and fast MULEs are flagged).
- **One authority per group: the nearest porter.** Only the game that holds a group says it: about twice a second a
  STEER ([MULEs in the same place](../wire-protocol.md#mules-in-the-same-place), types 106 and 107) with each group it holds, its porter's distance
  to the cell's centre and its MULEs there (locator UUID key, position, heading, flags), which the server passes to the
  players near who are shown it. A game takes a group with MULEs near its porter when nobody holds it, or when its porter
  is 15 m nearer the centre than the holder's (the hand-off's hysteresis). Two holders settle it at the next STEER: the
  nearer keeps it, the lower player id on a tie. A holder lets a group go when none of its MULEs is near any more, and
  holds nothing once silent for 1.5 s. Nobody near: nothing is sent.
- **One MULE, one voice.** Live, the edge of two cells (x = 1408) ran through the camp and each of two porters 8 m apart
  held one side; a MULE that patrols across the edge stood on one side in one game and on the other side in the other,
  so both holders said it (and neither followed) or neither did (and nobody corrected it: 17 to 22 m apart for a
  quarter of a minute). Now a holder also says the MULEs near it that stand in a group held elsewhere here when no
  holder says them from the group they stand in there (in its own nearest group: the wire's poses need not stand in
  their group's cell), and a MULE that two holders say is the better claim's (one said from the group it stands in
  first, then the distance of the group it is said in, then the lower id): the other game follows it like any other.
- **The others follow.** For each group held elsewhere, the MULEs with the same key walk to the holder's places with the
  game's own forced destination (`mule_goal.h` steer), and are teleported with the
  MULE actor's own teleport from 6 m off while they take the walk (`groupmules::SteerSnapM`; 10 m in an earlier live run left the
  followers 4 to 6.6 m off in median, so accuracy was put before fewer jumps) and from 4 m off when
  they do not (`groupmules::SnapM`: a MULE that stands in a wait step refuses the forced destination; live, one stood
  4.5 to 13 m from the holder's for half a minute with 77 refusals under the earlier 15 m for both), after 0.3 s and at
  most every 2 s; a MULE without a body here is simply put there. Live, a walking copy trailed the holder's 5 to 9 m
  once the camp was alarmed (the forced walk is slower than an alarmed MULE), so a lag of 6 m is put right by a
  teleport. Below 0.75 m nothing is done; a MULE within 3 m of this porter, one down, one that rides or runs like a
  vehicle is left alone (enemy_poses.h Corrector, the same rules). A game never moves a MULE it says itself. A holder's
  poses older than a second move nothing.
- **Aimed ahead** (after the live run of 2026-11-22: a copy given the holder's newest place every STEER, under a metre
  on each time, hardly moved while the holder's MULE walked 2 to 3 m). Each holder's MULE has a velocity from the last
  two places heard (0.25 to 2 s apart; none above 9 m/s, a jump). The place followed is moved on by it for the pose's
  age (at most 3 m: where it is now, for the error and a teleport), and the walk goes to where it will be 2 s later (at
  most 6 m beyond). A copy walking to its last destination gets a new one only when that is 1 m from the last or 1 s
  old (each new destination makes the walk claim it again; 2 m and 2 s in an earlier live run gave too few while the holder's
  MULE turned). A MULE slower than 0.3 m/s is aimed at where it stands.
- **Running.** With the destination the copy is asked to run (the game's own move speed request, `mule_goal.h`;
  `game_offsets.md`, "The walk's gait") when the holder's MULE goes faster than 2.2 m/s or the copy is 2 m behind one
  that moves; otherwise no gait is written. Whether the game keeps a run asked from outside while its walk task writes
  its own is not known: the summary counts it.
- **Out of view.** While it follows, the mod reads the camera the HUD draws with (the aimed ping's read, `hudmarkers.h`;
  only when the HUD markers are on); its view direction is the rotation row that points most nearly at the porter. A
  copy whose place here and whose holder's place are both outside 70 degrees of it (and over 3 m from the camera) is
  teleported from 1.5 m; in view the distances above stay. Without a camera read everything counts as in view.
- **Bytes.** A STEER is 24 bytes, 12 a group and 22 a MULE: a camp of 12 MULEs costs its holder about 600 bytes a
  second up and each other player near the same down; nobody else sends anything for it (`groupmules_test.cpp` budget,
  `world/broadcast_test.cpp` steerBudget; 10 players at one camp: one sender).

Log lines `MULEPOS` (holds, gives up, lets go, follows, sent walking, teleported, a summary every 10 s with the bytes
(`teleports T (out of view H) kept K runs R (taken N) camera C/L`: teleports, those out of view, new destinations
not given because the last still stood, runs asked and how often the game's reader showed one taken, looks with a
camera read of looks that followed) and, while it follows, `error median M m max X m (N samples)`: at each look, how far each followed MULE with a body is
from the holder's newest pose, riders and the ones within 3 m left out; this is the number to judge a live run by, as
it does not depend on reading two games at the same moment); status `group_mules`. Tests: `groupmules_test.cpp`
(holders, hand-off, ties, silence, cells, the edge through a camp, a late holder, the budget, teleports, a standing copy, a copy
behind a running MULE, aiming ahead, running, out of view, the fake herd; mutants TIE, STALE, RELEASE, KEEP, HANDOFF,
OWN, ORPHAN, REGULAR, STANDSNAP, STEERSNAP, LEAD, AGE, RETARGET, RUN, VIEW; `mule_goal_test.cpp` the gait write, mutant
MULEGOAL_SPEED),
`test_mules_group.py` (three copies of the real mod in the
fake world through the real `openstrand-server`: Bob's copies walk to Ann's places and the one 30 m off is teleported, Ann's
and a far player's never move, the hand-off when Bob comes nearer, the bytes; mutant build `fake-groupmules-keep.so`);
config mutant CONFIG_GROUP_ENEMY_POSITIONS. Not in the launcher's group config. Not done: truck patrols (riders are left
to each game), a MULE that stands in a wait step cannot be made to walk (it is teleported from 4 m instead), what the
MULEs do when they arrive, a MULE that runs at this porter in this game is put back every 2 s like a standing one,
fights hand to hand (each game's own), whether the run request holds against the walk task's own, and whether a copy
that walks to a far destination keeps its walk (the model the numbers come from assumes a new destination costs half
a second of standing).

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
  Nothing is followed while no other player is known within 250 m (280 m once something is followed): alone, every MULE is native and awake, in every game. A player counts at his last known place for 12 s after the last sign of him (the relay's nearby roster, or connected and fresh): his state goes stale for seconds while he stands still. He is gone at once when he left the roster or the relay is offline. The same grace holds for every player's place in the authority rules.
- **A MULE another game runs.** Camp MULEs patrol differently in each game, so a MULE fighting the other Sam 30 m away may be 200 m from this one on its own patrol. A MULE whose authority is another game and whose said place (the STEER pose, kept for 5 s, 64 poses at most, for keys not followed yet) is within 110 m of this porter (140 m once followed) is followed as well, whatever its own copy's place or LOD here (standing, not riding): its copy is put to sleep (when it has a body; one without is only placed, so that its body streams in there) and put at that place. A MULE
  without a body is left alone (its AI is not there to sleep and it has no joints to read).
- **Its key.** Bit 50 set, bit 51 clear, the low 40 bits a hash of the 16 bytes of its UUID, bits 40 to 47 the epoch. The key
  travels through the same STEER and ACT as a trap member's ([wire-protocol.md](../wire-protocol.md#mules-in-the-same-place)); a pose
  with such a key goes to the table (or, for a MULE not followed yet, to the heard-poses store) and never to `group_enemy_positions`' holders.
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
  by the MULE actor's teleport without samples. A move of more than 15 m that this porter could see (either end in the camera's view, the HUD's camera read as in `group_enemy_positions`' hidden snaps) slides at 12 m/s; one he cannot see is put there at once; without a camera read the old rule holds (put there beyond 40 m). Hits on it are forwarded natively to the authority, which applies them to its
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
  they are. With `group_enemy_positions` also on, the MULEs some game runs by authority are not walked to the holder's places.
- **Saves.** Nothing save-backed is written: a puppet is asleep and placed with the MULE actor's teleport, as the positions option does.
  What the game's MULE manager saves of a MULE is unknown to change; `research/world-mule-authority.md` section 4 lists the question.
- **Lab.** `worldmules STAMP` prints a `WORLDMULE key K uuid U actor A player P epoch E mine yes|no puppet yes|no asleep yes|no cond C
  engaged E porter_m M heard_ms N` line per MULE and a summary; the log has `WORLDMULE` lines for each claim, and for a MULE followed for another game's place, sleep and wake and a
  summary every 10 s (`followed N mine N puppets N claims sleeps wakes forgotten looks`), `AUTHORITY world MULE` for each hand-over.
  The `ENEMYANIM` and `ENEMYHIT` lines count them with the trap members. With `puppet_probe` the `ENEMYPOSE`, `ENEMYREC`, `ENEMYLOOK` and `ENEMYWPN` dumps cover the two copies nearest this porter; `enemyanim dump all|off STAMP` (lab) switches all copies on or off.
- **Tests.** `worldmules_test.cpp` (keys, which MULEs, the release, three games running a camp's MULEs one each, a hand-over by a hit,
  a lone game, the option off, a MULE that leaves; mutants ALONE, NO_BODY, RIDERS, NO_KEEP, NO_OTHER_KEEP, NO_CAP, RELEASE_TRACKED, FORGET_SLEPT,
  WAKE_ANY; on Linux and as a Windows exe), `trapsteer_test.cpp` (the world keys through the owner, the mirror and the split; mutant
  WORLD_LEAK), `test_mules_world.py` (three copies of the real mod in the fake world through the real `openstrand-server`: each MULE of a
  camp has one authority, awake there and asleep in the other game and put at its authority's place, a far player follows nothing, a
  hand-over, a game that ends wakes every MULE; mutant build `fake-worldmules-forget.so`), config mutant CONFIG_GROUP_ENEMY_AUTHORITY.
- **Not done, unknown.** Trucks and their riders (left native in every game). A MULE's stolen cargo and its postbox delivery (per game).
  The corpses (each game puts the MULE down and keeps its own corpse). Whether sleeping a camp's members leaves the camp's own
  bookkeeping alone is static evidence only. Whether a realized copy keeps the camp phase the authority has (the actor's phase is
  not copied). What the MULE manager saves of a teleported copy. Everything in the game: no run yet.

## Gazers that notice every Sam (group_gazer_authority)

Configuration: `group_gazer_authority` (off by default; needs `group_enemy_authority`; not in the launcher). Status: In development,
following and sleeping run live with two copies on one PC, a hunt or grab with two Sams not run
([STATUS.md](../../../STATUS.md#group-enemy-authority-gazers)).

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
  in the same STEER and ACT as the MULEs' keys and goes to the table, never to `group_enemy_positions`' holders.
- **Its authority.** The same table (hysteresis, hold, epoch, stale) with the interest `bt_authority.h` computes: a Sam is audible to a
  gazer within 12 m (6 m crouched, none with the breath held), 20 m per m/s of speed (half when crouched), 80 m in a vehicle; the nearest
  audible Sam wins; when none is audible the authority stays. A Sam that is down or caught is never chosen; a Sam a gazer holds keeps it
  (no hand-over in a grab) until the grab ends. The numbers are policy, not game constants.
- **What a game knows of each Sam.** Speed (from his positions, 0 after a jump of 40 m, at most 30 m/s), crouching, riding in a vehicle,
  caught and able (his presence flags and `able`). **Unknown:** holding the breath and scanning with the Odradek: no validated reader
  exists in this build, both are read as false, so a Sam is never taken to be hiding by them (a crouched, still Sam is heard within 6 m).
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
  Whether the actor update's detection phase of a puppet has a visible or audible effect. Breath and scan as noise. Everything in the game:
  no run yet.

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
