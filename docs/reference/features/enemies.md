# The world's enemies in group play

MULEs, BTs, roads, footpaths and structure levels shared through the server, and MULEs kept in the same place.
Engineering reference. Paths are relative to the repository root; a file name without a folder is in `mod/`. The
server side: [What happens to the world's enemies](../../../world/README.md#what-happens-to-the-worlds-enemies),
[MULEs in the same place](../../../world/README.md#mules-in-the-same-place), [Roads paved
together](../../../world/README.md#roads-paved-together), [Footpaths walked
together](../../../world/README.md#footpaths-walked-together) in `world/README.md`. Configuration keys:
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

- [The world's enemies in group play](#the-worlds-enemies-in-group-play)
- [MULEs in the same place in group play](#mules-in-the-same-place-in-group-play)

## The world's enemies in group play

Configuration: `group_enemies`; the server's rule `enemies`.

What two-player play shares about MULEs and BTs goes through the server in group play (`world/README.md`, "What
happens to the world's enemies"): a MULE one player puts down (by its locator UUID, the same in every game) is put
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

**Footpaths walked together** (`group_footpaths`, opt-in; needs `online_server`, `strand_token` and `game_thread`, no
peer): the game itself uploads the path its porter walked between two of its locations and asks the server for other
porters' walks near him (`world/README.md`, "Footpaths walked together"), but only once after it signs in or loads and
then as its porter moves between places, at most every five minutes. The mod reads the server's `…/coop/footpaths` (a
thread of its own, every 10 s) and, when other players walked new paths since its last read, sets the road manager's
own ask-again byte (`[[image+0x7bfa148]+0x628]+0x3611`, the byte the game's reset sets) while the manager is idle
(state `+0x3038` 0), at most once a minute; the game's next idle tick then asks for the walks of the porter's area and
fetches the new ones. Before the first write the game's code that reads, clears and sets that byte and reads the state
is checked byte for byte (`groupfootpaths.h`, `Checked`); nothing is called. Log lines `FOOTPATH`. Tests
`groupfootpaths_test.cpp` (mutants CODE, STATE, BUSY, FULL, COOLDOWN), `test_footpaths.py` (fake world through the real
`coop-world`); config mutant CONFIG_GROUP_FOOTPATHS. Built and tested without a game (2026-11-20); not run live. Not in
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
one camp saw its MULEs in different places. With `group_enemy_positions` (needs `group_enemies`, `relay_mode`
`broadcast` and `others`) the two-player experiment "MULEs in the same place" (`share_enemy_positions` with
`enemy_position_goal`, below) is carried over to group play through the relay (`groupmules.h`):

- **Enemy groups.** The MULEs are grouped by the cell of a 128 m grid they stand in (the game's flat axes). Every 200 ms
  the mod samples its standing MULEs within 80 m of its porter (100 m for one already sampled; at most 12, the nearest;
  `enemy_poses.h` Sampler, so riders and fast MULEs are flagged as in two-player play).
- **One authority per group: the nearest porter.** Only the game that holds a group says it: about twice a second a
  STEER (`core/CORE.md`, "MULEs in the same place", types 106 and 107) with each group it holds, its porter's distance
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
  game's own forced destination (`mule_goal.h` steer, the write `enemy_position_goal` makes), and are teleported with the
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
fake world through the real `coop-world`: Bob's copies walk to Ann's places and the one 30 m off is teleported, Ann's
and a far player's never move, the hand-off when Bob comes nearer, the bytes; mutant build `fake-groupmules-keep.so`);
config mutant CONFIG_GROUP_ENEMY_POSITIONS. Not in the launcher's group config. Not done: truck patrols (riders are left
to each game), a MULE that stands in a wait step cannot be made to walk (it is teleported from 4 m instead), what the
MULEs do when they arrive, a MULE that runs at this porter in this game is put back every 2 s like a standing one,
fights hand to hand (each game's own), whether the run request holds against the walk task's own, and whether a copy
that walks to a far destination keeps its walk (the model the numbers come from assumes a new destination costs half
a second of standing).
