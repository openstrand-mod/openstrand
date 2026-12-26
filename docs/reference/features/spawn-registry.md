# Spawn registry

One front door to place every boss and enemy the mod can make, at will, for Strandbox, the jobs and the lab.
Engineering reference. Paths are relative to the repository root; a file name without a folder is in `mod/`. Status:
Experimental; [STATUS.md](../../../STATUS.md), live records in [VERIFICATION.md](../../VERIFICATION.md#spawn-registry). The job action is in
[jobs.md](jobs.md#interfaces-as-built); the lab lines in [debug-menu.md](../debug-menu.md).

- [Kinds](#kinds)
- [What a placement does](#what-a-placement-does)
- [Lab lines](#lab-lines)
- [Jobs and Strandbox](#jobs-and-strandbox)
- [Tests](#tests)

## Kinds

`spawnkinds.h` is the table (header-only, read by the job format, Strandbox and the registry). Each kind names its
spawner (family), how its unit gets into the world, the behaviours it takes, its default spread and its ceiling alive
at once. A kind refused in this build carries its reason; a job may name it and is refused when it would run.

| Kind | Family (spawner) | Unit | Behaviours | Status |
|---|---|---|---|---|
| `titan` | boss (`bossapi.h`) | arena streamed on demand | hold, roam, toward; a trap's `move.mode` route (its drawn route) or follow (the porter) | Ready; live 2026-11-24 |
| `whale` | boss | arena streamed on demand | hold, roam, toward (hold: its own OverridePosition at the point, the whale mover clamp and the entity clamps; in a live run held whales left their points in their attack with the mover clamp alone) | Ready; live 2026-11-24, held live 2026-11-25 |
| `octopus` | boss | arena streamed on demand (`scn_00130_bt107_boss_octopus_objects`) | hold, roam (hold: placed at its point once, its entity and catcher actor clamped to the hold radius, put back when beyond it) | Ready; live 2026-11-24, held live 2026-11-25 |
| `quad` | boss | arena streamed on demand (`scn_00430_bt213_boss_quad_objects`) | hold, roam (hold as the octopus; its territory kept at 400 m while held, since its fight ends when the porter leaves it) | Ready; live 2026-11-24, held live 2026-11-25 |
| `ghost` | boss (`bossapi.h`, `ghostkeep`) | resident in the area files (pool 1); fought on a territory of the mod's copied from the octopus's | hold (as the octopus), roam, one at a time | Ready; live 2026-11-25: its encounter is the grab (the porter grabbed, lifted, released); it ends (cleared) once the porter is free; with godmode on the grab ends at once |
| `gazer` | BT (`btareas.h`) | resident (pool 256) | roam | Ready; live 2026-11-24 |
| `jellyfish` | BT | resident (pool 400) | roam | Ready; live 2026-11-24 |
| `btarea` | BT | resident; the game's rain at the point, spread is its radius (10..500 m), count gazers in it | roam | Ready; live 2026-11-25 at a real BT area (74 gazers made active) |
| `hands` | BT (`btareas.h` `handsByHunter`) | the game's own hands: inside a registered BT area, the nearest gazer already hunting (state `+0x24` 2, within 300 m) is put 2 m from the point and the game's chain sends its hands. Outside a registered area: refused ("hands need a BT area"). None hunting yet: waits up to 60 s (`PlaceMs`), then refused ("needs a hunting gazer: the area's gazers start hunting once the porter is noticed in an active BT area"). Alive while that gazer hunts or a crowd is attached; release takes nothing back (the gazer and the hands are the game's) | roam, one at a time | Ready; live 2026-11-25 (`huntnear`: caught, freed; `spawn hands` in a BT area brought a hunting gazer to the point) |
| `mule`, `demens` | MULE (`muleat.h`) | streamed on demand | roam | Ready; live 2026-11-24 |
| `mule_friendly` | mule | muleat clones area02's own friendly MULE unit while the porter is in that region | roam | Ready; live 2026-11-24 |
| `soldier` | human (`humanload.h`) | WW1 area file streamed on demand | roam | Ready; live 2026-11-24 (humanload, warriorat) |
| `soldier_ww2`, `soldier_vn` | human | the WW2 / Vietnam area file streamed on demand, the unit chosen by its body (`warriors_ww2`, `warriors_vw`) | roam | Ready; live 2026-11-24 |
| `soldier_afg` | human | the WW2 area file streamed on demand, the `warriors_afg` unit | roam | Ready; live 2026-11-24 |
| `higgs` | human | his scene file streamed on demand; each Higgs his own private unit (a clone of the file's, pool 1) and a locator-set id of his own ([research](../../../research/multi-higgs.md)); up to 64 at once, more than one only for the lab's `spawn` (owner `lab`) | roam | Ready; live 2026-11-25; two and three at once live 2026-11-26 (lab only) |
| `cliff` | human | the WW1 area file streamed on demand (pool N), his locator from it, `cliffat` per point | roam | Ready; live 2026-11-24 (humanload cliff, cliffat) |
| `cliff_ww2`, `cliff_vn` | human | the WW2 / Vietnam area file, the same route; refused at the load, logged, when no locator of his is in it | roam | Ready; live 2026-11-26 |
| `gun_ww1`, `launcher`, `tank` | human | WW1 area file streamed on demand, with the launcher's and the tank's scene objects files (a gun gets a locator of its own) | roam | Ready; live 2026-11-24 |
| `launcher_b`, `plane_ww1`, `plane_ww2`, `plane_vn`, `launcher_vn`, `launcher_ww2` | human | their area files with the scenes' objects files whose locators they place (chosen by name from the area files' scene lists) | roam | Ready; live 2026-11-25 (launcher_ww2 not yet) |
| `gun_demens`, `gun_rubber` | human | the open world's own fixed gun units, taken as they are | roam | Ready; `gun_demens` live 2026-11-24, `gun_rubber` not run live |

A streamed kind is loaded with room to grow: twice what is wanted, at least 8, at most its ceiling (`poolFor`), so a
second group fits beside the first without giving the load back; one too large waits until none of the kind is alive.
Releasing a group releases its own actor ids only (`releaseOnly`: the spawner's owned list narrowed to the group for the
release call). A group counts as alive only what is in the world now: a boss whose fight has its entity, a human actor whose live byte and id still read; bosses queued behind their arena load are `coming`, and a group with none alive and none coming is gone. A boss arena loads with a pool for at least 8 of its kind, so bosses placed one at a time join the first one's load.

**The ground under the point.** Every spawn (the lab's `spawn`, the Strandbox's, a job's) is put on the ground under its
point before it is placed: `groundz.h` casts a vertical ray with the game's physics query (what the MULE actor's own
ground projection does) and takes the highest surface at most 60 m above the given height. The height may be left out
(`spawn KIND N X Y ...`); a spawn with no height and nothing hit is refused, one with a height keeps it and says so. Higgs
and each point of his battle ring stand 0.5 m above the ground under them (4 m above the given height only when the
ground could not be read). Every member of a group is put on the ground under its own point, not the centre's height:
each boss of a group, each MULE and Demens, each gun, launcher and plane, each Cliff and each BT body (soldiers are put
on the navigation mesh by their own teleport).

**The spawn mode.** While the Strandbox is open (shown, or a draft open), a job is under way or the lab's `spawnmode on` holds it (config `spawn_preload`, on by default), every
spawnable kind's files are loaded at its start and held until it ends: the human kinds' units made with a pool of
`spawn_pool` (32; at most each kind's limit), the catcher arenas with `spawn_boss_pool` (16; at most 64). The log says
`SPAWNMODE on`, then `SPAWNMODE preloaded N of M kinds in T ms; memory A -> B MB`; at its end or a world change every
idle load is given back at once (`SPAWNMODE off`). MULEs, Demens and BTs are resident or stream with their group; the
ghost is not held (its arena is the octopus's). `spawned` shows each loaded kind's room (its pool less what is out). A world change does not take what is loaded away: the registry stands still until the world is there again.
While it is made the game waits for every unit of actors to be ready, and Higgs's says so only once he has a body, which he has not until he is placed;
for the unit the mod listed itself `mod/higgsready.h` answers yes (live 2026-12-24: without it the game stayed in its set-up for good). A
spawn line is placed in the frame it arrives when its files are in, and a despawn releases its groups in that frame
(`SPAWNREG group K KIND despawned in N ms`).

**Speed.** Every kind loads on its own (one load or placement call per game tick, the kinds side by side), a load is
polled every 250 ms and a group is placed the tick its files are in. A kind's load (an arena, a humanload area file) is
kept two minutes after its last group goes, so the next group of the kind is placed without a new load;
`spawnpreload KIND[,KIND...]` loads kinds ahead of their groups (kept ten minutes; MULEs, Demens and BTs stream with
their own group or are resident). Each group logs `SPAWNREG group K KIND ready in N ms` (from the first tick that saw it
to its first member in the world) or `refused after N ms`.

**Walking kinds: movement and awareness.** Soldiers of every era, MULEs, Demens and friendly
MULEs own a registered `DSPatrolPath` on the game heap (`patrolpath.h`; lab-only, refused in
release builds; live 2026-11-26 and 2026-11-27) for `move.mode=route` (`route.points=` / `route.mode=`, loop, pingpong or once), for `hold` (a 4-node
loop of `move.radius`, default 3 m), and for soldiers on any movement mode so `warriorat` creates directly on the
group's own path without borrowing a loaded world path. MULEs and soldiers are switched onto their path with
`MsgDSSetPatrolPath` (`0x3dba040` via `0x22fb870`), and the path is torn down in the documented order (detach actors ->
unclaim -> remove from world registry -> clear `DSPatrolPathManager` cache -> release final reference) when the group
ends (`despawn`, `until.*`, beaten, job end, `mreset`); on a world change or Game Over, handles are discarded without
native calls. When registration is refused, the mod logs the reason and falls back to the game's forced destination
(`mule_goal.h`, `!ds_force_destination`) and, for `warriorat`, to borrowing the nearest loaded world path's first two
nodes. A member left to the game's patrol on its group's path that reaches no node in 30 s, or whose patrol gives no node
at all in 5 s (whether a MULE or soldier without a camp enters the game's patrol at all is not known; spawned MULEs on a
route read no node and wandered toward the porter meanwhile), walks by the forced destination from then on; the mod log
says so once per member, with which of the two; the stall check counts only nodes the game's patrol reached. `visited` counts the nodes a
member reached either way (the game's patrol or the forced destination, on the path's own node indices, each node once;
the forced destination goes on from the native node). `hold` is a leash (`patrolpath::drive`): a held member farther
than `move.radius` + 2 m from the group's point is steered back by the forced destination and left to the game's patrol
again once within `move.radius` (`patrol=leashed` meanwhile), whatever its awareness: an alerted member is held too;
only `move.engage` frees a member on hold, route or follow (`patrol=engaged`) while the porter is inside it. `steer` reads the
forced destination's node exactly while it drives the member. `move.mode=follow` walks a 4 m ring round the porter via
forced destination. The forced destination only redirects a walk: a member standing still refuses it. In the lab
(live 2026-11-27) a member of a group with no patrol path of its own (follow; route and hold keep the
rule below) more than 6 m from its target is first started on a walk
(`spawnreg::unstick`): after 1 s of refusals on end, and again every 3 s, it is switched onto its group's own patrol
path (a follow group's is made on the first need, a 3 m loop round the member's target then), so the game starts a
walk the next forced destination redirects; a follow member given the path that way is detached from it again
within 2 m of its target or beside the porter. It is teleported to its target only beyond 60 m, or after 15 s of
refusals on end. Without the patrol path functions (outside the lab, or registration refused), or after
`walkstart off`, the earlier rule applies: teleported when 25 m off, or when more than 6 m off after 3 s of refusals
on end. The refusal "nearer than 6 m to the porter" never counts. `walks`, `forced` and `puts` in `mstate` and
`spawnmembers` count per member the walks started, the forced destinations written and the teleports. `aware=alert` alerts each member for the porter once
(`AlertForEntity` with perfect threat info); `aware=calm` puts its AI to sleep, woken when the porter comes inside
`move.engage` (never without it).

**Enemy options** (live 2026-11-25; [research](../../../research/enemy-options-research.md), its fields checked in the executable).
`weapon=ID` for soldiers, MULEs, Demens and friendly MULEs (warriorat / muleat check the id is registered and complete);
`speed=%` for them (the velocity multiplier `+0x28c` of the entity's DSGroundMovementComponent); `life=%` for them (a
scaled copy of their DSMuleUnitConfig at `actor+0xc0`, life and stamina set to the new maxima), for gazers (their ten
lives at `+0x180`) and for Higgs (his three phase lives and his life); Higgs's `kind.ring` and `kind.phase`. Each logs a
line when applied. Still refused with the unknown named: `damage`, the hands' `kind.radius`, `detect`; cargo theft, gazer density and soldier reinforcements have no option yet.

**More enemy options** (all live 2026-11-25 except `mercy`, which acts only on a catch and was not checked). `steal=false` (MULEs): the group's private unit resource takes
MuleType 2, the Demens branch of their AI, which has no cargo theft; they keep their body and weapons and fight as
Demens do. `kind.reinforce=false` (quad): its parameter's AppeaingCount 1 and every difficulty's
QuadAdditionalAppearingCount 0 while the group fights (`0x2a299b5..0x2a29a4b`), put back after. `mercy=true` (catchers):
the eat event sent to its holds-nobody branch, godmode's patch, while the group fights. `target=none` (walking kinds):
asleep as `aware=calm`, never woken by distance.

What is left, and what settles it:

| Option | Static finding | Needs |
|---|---|---|
| `damage` | The porter's intake `0x271c150(inner, DamageInfo*)`: life, stamina and consciousness at `+0x88/+0x8c/+0x90`; the attacker at `+0x68` is `*(source+0x68) - 0x20` (`0x245eaf0`), the damage source's own weak entity | A read-only hook on `0x271c150` logging `+0x68` and the three values for a soldier's rifle hit, a grenade and a MULE's spear: is `+0x68` the firing body's entity (a registry member's) or the projectile's? Then a scaling hook |
| `kind.radius` (hands) | Our hands come from a hunting gazer (the game's own `0x29b8b50` call with 45 m); the puddle radius is `DSHunterAreaComponentResource+0x30` times the notify's scale (`0x29c6c20`) | `handswatch` logging that resource's `+0x30` and the crowd's members' `+0x1d0` while the hands come |
| `detect` | Not researched: the walking kinds' perception range | Static research of their sensor parameters first |
| `target=point` | The forced destination keeps them at their point, but their ranged attacks on a porter in sight cannot be held back | A way to hold the AI's attack (not found) |
| gazer density | Placed gazers raise the gazer resource's entity cap by one each, so all are realized; a native area's thinning would lower `R+0x24` / `R+0x70` | No option name yet; frame time with many realized gazers, live |
| soldier reinforcements | `R+0x78` caps every reinforcement request, warriorat's own included (humanload raises it to the pool) | Whether camp-less soldiers ever request reinforcements themselves: log `unit+0x250` over a fight |
| MULE vehicles | Camp-less MULEs return early in `0x2ea4900` (`0x2ea4dad`, no camp actor) | A MULE truck spawner (not researched) |

**Hold for walking kinds.** Soldiers of every era, MULEs, Demens and friendly MULEs take `hold`: each member keeps a home
on a 3 m ring around the group's point and is moved back there with the MULE actor's own teleport (onto the navigation
mesh) when it walks more than 6 m off, or the trap's `move.radius` (checked twice a second). A held octopus, quad or whale
stays within 10 m of its point, or the trap's `move.radius` ([Trap options](#trap-options)); a titan holds on its own 2 m
route. Higgs and Cliff roam only: `hold` is refused for them (live: a Higgs with a 4-8 m battle ring still walked
28-30 m to the porter; his approach is his own AI and no hold is built for him). `kind.ring` still sets his battle ring. They still see and fight the porter. Human kinds load side by side: every soldier era, Higgs, each Cliff, the guns, launchers and planes each
have their own unit; a unit two kinds name (the WW1 tank and `plane_ww1`) is shared, its pool set by the first load
(`humanload.h`, game_offsets.md "Several units at once").

Limits are the game's own: one placement asks for at most 8192 (`CountMax`, the id range of one unit class:
`humanload::PoolCeiling` and `MaxAt`, warriorat's `MaxWarriors`), and a kind's ceiling alive at once is its pool's
(gazers 256, jellyfish 400, the open world's guns 48, the keyed boss fights 64, a streamed human or MULE kind the id range 8192: its unit is
made only when the class's other units leave room for its pool below 0x2000, which `humanloaded` checks first). Units of the MULE class in the WW2, Vietnam
and area02 files are chosen by the Location of their body data, not by MuleType (MuleType 4 first, then the smallest
pool, when several share a body); the MuleType is logged once the unit is loaded. A kind whose file is an open-world
area file (`mule_friendly`) takes the unit already in the world when there is exactly one, with nothing streamed. Pools grow on demand. `spawnreg_test` checks that
a boss kind is ready exactly when its `arenakinds.cpp` row has a verified file, and that a human kind whose
`humanload.cpp` file is unknown is refused.

## What a placement does

`Registry::place(kind, point, count, spread, behaviour, yaw, owner)` queues one group under one key, or refuses at once
(the kind's refusal, a behaviour the kind does not take, a count or spread out of range, the ceiling). Then, on the game
thread (`tickSpawnReg`):

1. Streamed families (human; MULEs stream per group): the unit is loaded with a pool of every one of the kind alive or
   queued (`humanload KIND pool N`, then `humanloaded`). A pool too small is raised by giving the load back
   (`humanunload`) and loading again once none of the kind is alive: a unit reads its pool once, when it is made.
   The boss family's arenas are loaded by bossapi's Director (`arenaload KIND template pool N`).
2. One group is placed per tick: bosses as keyed far fights (`catcherfar ... K`), soldiers by `warriorat`, Higgs by
   `higgsat` at each point of the group's ring, guns, launchers and planes by `humanat`, MULEs by `muleat` (one State
   per group), gazers and jellyfish by `btat` and BT areas by `btarea` (one Holder per group). A placement that waits
   for something a few frames finish (a MULE group's stream, a body the game has not given back to a human unit) is
   asked again on the next tick without taking that tick's turn; any other wait is asked again a second later. Higgs,
   Cliff and the WW1 machines never take a body another actor of their unit had: such bodies are destroyed first
   ([research](../../../mod/game_offsets.md#a-units-pool-of-bodies-bodypool)), and each Cliff has a locator of his own
   whose battle point is his point.
3. A group whose members are all gone (beaten, their fight ended) is gone. A group whose members are still held by
   their spawner but none stands by its own life is **beaten in a fight** (live 2026-11-27 for MULEs after `killgroup`; a member killed or knocked out in the game is not tried):
   the registry asks the family (`Backend::standing`, every 250 ms) for MULEs, Demens, friendly MULEs, soldiers and
   gazers. A MULE-class member stands while its life state (`+0xea0`) reads 1 or 2; 3 (dead), 5 (removed) or no longer
   live (its live byte and id, the registry's guard against a freed actor) is beaten, and 4 (down: knocked out, fainted,
   asleep) too unless the trap says `beaten=dead`. A gazer is beaten at life 0 (`+0x180`) or with its dead flag (`+0x1b4`
   bit 3). A read that fails, or a member not yet seen in the world, keeps the group. The group is then `Gone`,
   `beaten`, with why `beaten in a fight (...)`; its bodies stay 20 s before the spawner gives them back. Soldiers' life
   state and a tied-up member's state are not verified ([research](../../../mod/game_offsets.md#enemies-the-game-actor-manager)).
4. `release(key)`, `releaseOwner(owner)` (a job trap's tag) or `releaseAll()`: each family's release for that group's
   members only, tried again every second until done; once nothing of a streamed kind is wanted, its load is given back.
5. A Game Over or an Annihilation (its flag, the Game Over menu, PlayerDied: even while the world still stands) or a
   load: every group is forgotten at once (`gone: world changed`), the boss API's bosses too; groups placed meanwhile
   wait for the next world. A release that never succeeds ends after 60 s, with why.
6. Another world (a load, a Game Over: another porter entity or actor manager): every group is forgotten without a call
   (its handles name other actors there); loads are given back once the world settled (5 s). **A job's groups come
   back:** those of its traps not beaten yet are queued again and placed whole at their place, under the same key, once
   the world settled, waves and respawns still to come included; the members seen beaten stay counted. So whoever was
   knocked out or swallowed can still finish the job (build `MOD_MUTANT_SPAWNREG_NO_COMEBACK`). A titan fight in a Game
   Over is ended before the load by the lab titans' watch (`bosstrap.h` `GameOverWatch`).

## Lab lines

`puppet.cargo`, stamped; all need `puppet_probe`.

| Line | Does |
|---|---|
| `spawn KIND N X Y Z [hold\|roam\|toward] [spread M] [yaw DEG] [tag K] [NAME=VALUE...]` | Queues N of KIND at the point (the game's axes, z up); `tag K` makes the group a job trap's; `NAME=VALUE` are [trap options](#trap-options) (a bad one fails the line) |
| `spawned` | Each load and group: state, alive, place, owner; then the boss API's census |
| `despawn KEY\|all` | Gives one group or every group back |
| `despawn tag K` | Gives back every group of a job trap |
| `traplife K MEMBER PERCENT` | A convoy trap's shared life: boss member MEMBER (0..7, the trap's boss members in placement order) of trap K lowered to PERCENT (never raised, never zero; `TRAPSYNC` rows) |
| `mstate [all\|KEY]` | The groups as machine-readable rows (`mod/mstate.h` has the format): one `MSTATE row=world` line (including `patrol_paths`, `mod_paths`, `paths_made`, `paths_torn`, `paths_delta` and `paths_borrowed`), per group a `row=group` line and a `row=member` line per member (place, distances, life, awareness, `patrol` (ours, stalled, leashed, engaged, refused), `path` (the patrol path read back: ours, game, none), `node`, `visited`, the options read back, ready and despawn times; `-` for a value not read), then `row=end`. `all`: the groups placed since the last `mreset` |
| `mreset [SECONDS]` | Every group given back and the cleared spheres at their points taken out; `MRESET row=done state=clean` once nothing of them is left (or `state=timeout` with what is left, after 60 s by default). For a test matrix: rows run back to back in one launch |
| `spawnmembers [all\|KEY\|tag K]` | The same members as one `SPAWNMEMBERS {json}` line (id, position, distances, life, AI, speed, MuleType, patrol nodes reached; `null` for a value not read): a job trap's members by its tag |
| `walkstart on\|off` | Lab: a walking member that stands is started on a walk before it is teleported (`on`, the default), or teleported by the earlier rule (`off`); `WALKSTART` line |
| `porterstate` | The porter as one `PORTER {json}` line: position, blood, down, caught, a catch seen since the last read, Game Overs counted |
| `structstate X Y R [mark]` | The structures within R m of X, Y (`mod/tarstructs.h`): `STRUCTSTATE row=ask` (the spare hook on/off/failed, tar answers spared, circles), one `row=struct` each (id, type, owner, level, shown place, up row, tilt, `sink_m`, `in_tar`, durability; after a `mark`, `moved_m`, `tilt_change`, `changed`), `row=end structures in_tar changed` |
| `killgroup KEY\|tag K\|trap ID` | Every member of a group (of a tag; of the loaded job's open spawn trap fired by trigger ID) taken away as a beating ends a group: given back by its family's own release (what a despawn runs), outside the registry, so its next step finds the group empty and counts it **beaten** (`Gone`, `beaten=1`, its respawn timed, its trap cleared once all its groups are), as after a fight. The game's death path is not called (a death in the game is seen by the members' life, step 3): the group reads `by=gone` in `lifestate`, not `by=life`. `KILLGROUP row=group key kind owner state members result why` per group (result `released`, `waits`, or `skipped` when the group is not alive), then `KILLGROUP row=end ask groups killed method=released_as_beaten death=not_native`. Refused in a release build |
| `lifestate KEY\|tag K\|trap ID` | Read only: each member's life as the registry reads it for a beating in a fight. `LIFESTATE row=member key id actor body live read state flags hp yaw life fallen` per member (`body` mule, gazer or other; `life` standing, down, dead, removed or unknown), `LIFESTATE row=group key kind owner state lives standing fallen down beaten by why` (`lives=none`: the kind has no life read; `by` life, gone or none), then `LIFESTATE row=end ask groups`. Refused in a release build |
| `memstate [mark]` | The process memory as one `MEMSTATE {json}` line: `working_set_mb`, `private_mb` (the mod's own measure, as the spawn mode logs it), `peak_mb`, `mark_mb`, `since_mark_mb` (private now less at the last `memstate mark`), `mark_ago_ms`, `spawn_mode_mb` (private at the spawn mode's start, while it is on); `null` for a value not read. Refused in a release build |

The older per-spawner lines (`bossplace`, `humanload`, `warriorat`, `muleat`, `btat`, ...) stay for the lab; the
registry uses the same code underneath.

## Trap options

`trapopts.h` is the table of every option a spawn may carry beyond its kind, count, place, behaviour and spread
(placement, movement, targeting, awareness, difficulty, kind options, lifetime, respawn, which games make it, spawn style).
The job format (an object's `options`), the lab line (`NAME=VALUE`), Strandbox (`spawnopt`) and `Registry::place` read the
same table. Every option parses and is stored; `place()` refuses an option of another kind (`kind.dive is not an option
of quad`), a hold radius without `hold`, and any option whose effect is not built for the kind, by name:
`not built yet: NAME=VALUE` (for KIND).

For `games=player`, `player` is 1 to 24 bytes of printable UTF-8. Empty names, control characters, invalid UTF-8,
and leading or trailing spaces are refused. Interior spaces, quotes, backslashes, `=` and Unicode are preserved.
Command values use JSON double quotes and escapes: `games=player player="Porter D"`,
`player="Porter \"D\""` or `player="A=B"`. Existing unquoted single-word names still parse. The canonical command
form quotes player names; job documents store them as ordinary escaped JSON strings, unchanged by server storage.
In Strandbox, use `spawnopt N player "Porter D"` to change a named player's option; quoted `"-"` and `"-1"` are literal
names, while unquoted `-` and `-1` retain their default-reset meaning.

Built in this build:

| Option | Kinds | Effect |
|---|---|---|
| `move.radius` 1..500 | octopus, quad, ghost, whale (`hold`); MULEs, Demens, friendly MULEs, soldiers (`hold`) | The hold radius: the bosses' clamps; the walking kinds' leash |
| `ground=keep` | gazer, jellyfish, BT area, Cliff | The given height kept: no ground cast for the point or its members (needs a height) |
| `weather=off` | titan, whale, octopus, quad, ghost | The placed fights' own rain and fog kept off while the group lives (as `scenefog off`) |
| `weather=on` | whale, octopus, quad, ghost | The fight's own rain kept while another trap of the kind has it off (its private parameter) |
| `life` 10..1000 | titan, whale, octopus, quad, ghost; MULEs, Demens, soldiers, gazers, Higgs | The boss's life: its private parameter's `MaxLife` (the titan: its damage scale); the others as described above |
| `tar.encounter` 10..2000 | whale, octopus, quad, ghost | How far the porter may go from the fight before the boss gives it up (its private parameter's `ActiveAreaDistance`) |
| `aware=calm`, `move.engage` 1..1000 | titan, whale, octopus, quad, ghost | Its AI asleep from 2 s after it appears, woken by a hit or the porter within `move.engage` m |
| `kind.dive=false`, `kind.fly=false` | whale | Kept surfaced, kept out of flight (its own notifies, every second) |
| `yaw` 0..359 | guns, launchers, tanks, planes, MULEs, Demens, soldiers | Their facing, from +y (north on the map) round to +x; whoever walks takes it until the game sends them somewhere |
| `beaten` `down`\|`dead` | MULEs, Demens, soldiers | Whether a member down (knocked out, fainted, asleep) counts as beaten in a fight (`down`, the default) or only a dead one |
| `until.seconds` 1..43200, `until.far` 10..5000 | any | Given back that long after its first member is in the world, or once this game's porter is farther than R m from its point (a release: never counted as beaten) |
| `until.after` `run` | any | The job keeps the trap to the run's end, not only its stage's |
| `respawn.times` 1..1000, `respawn.seconds` 1..3600 | any | Placed again so long after it is beaten (1 time, 10 s when only one is given), as a new group of the same trap |
| `wave.count` 2..100, `wave.every` 1..3600 | any | The group again every so many seconds (30 when not given), each wave a group of the same trap |
| `games` `all`\|`trigger`\|`nearest`\|`host`\|`player`, `player` NAME, `range` 10..5000 | any | Which games of a convoy make it, one shared boss life, cleared once ([jobs.md](jobs.md#spawn-traps-in-a-convoy-trapsync)) |
| `owner` `trigger`\|`host` | with `games` `all` | Whose game says where the members are; the other copies follow ([jobs.md](jobs.md#trap-members-in-the-same-place)) |
| `sync` `owner`\|`authority` | with `games` `all` | `owner`: the owner's game says every member's place; `authority`: the game of the Sam a member engages owns it, the other copies are puppets ([jobs.md](jobs.md#authority-the-engaged-sams-game-owns-a-member)). Absent: `authority` for MULEs, Demens and soldiers, else `owner` |

A trap's state (`Registry::trapState(owner)`): **cleared** once every group of it, its waves and respawns included, is
gone by being beaten (its members gone, or beaten in a fight: `TrapState::byLife` counts those); a group given back (a
despawn, its lifetime, a world change) or refused keeps it from clearing. The jobs read it for the `cleared` condition
and a spawn trap's `defeat`. **gone**: none left and some given back by their lifetime; **despawned** (`despawnedAll`):
none left and some given back by a release asked of the registry (`despawn`, the Strandbox's despawn now; a load or a
Game Over never counts). A convoy sends them as TrapGone and TrapDespawned
([jobs.md](jobs.md#spawn-traps-in-a-convoy-trapsync)).

The defaults (`ground=snap`, `weather=on`, `target=porter`, `aware=normal`, `life=100`, ...) are today's behaviour.
A placement names an asset (`assets.h`): bosses and enemies are its one family today. Each option names the family it
belongs to: placement, lifetime, respawn, games, style and preload options take any asset; movement, targeting,
awareness, difficulty and kind options only bosses and enemies, so structures and props can join as another family
([design](../../design/boss-trap-options.md#future-structures-and-props)).

## Jobs and Strandbox

The job action `spawn` (formats 2 and 3, [jobs.md](jobs.md#interfaces-as-built)) is posted as
`spawn KIND N X Y Z BEHAVIOUR spread S tag K` and its options as `NAME=VALUE`; its cleanup when the stage it fired in or the run ends (finished, failed,
abandoned, unloaded) is `despawn tag K`. A boss kind is the `boss` tier and needs `job_arena_bosses`; the others are
`enemies`. In a convoy a member's non-boss spawn is made in each game within 300 m of its place, cleaned up by each game
with its own key; a boss spawned is the member's own fight only.

Strandbox's Traps page has **Spawn here** and **Spawn at a checkpoint**: kind (the registry's list, a refused kind
shown with "not available" and its reason), count 1 to the kind's ceiling (`spawnkinds.h` `limit`: one ghost, 256
gazers, 8192 soldiers), behaviour, spread (0: the kind's own) and the trigger's condition; **Spawn option of trigger N**
sets one option. Each spawn is an object of the job ([the document](jobs.md#interfaces-as-built)).

## Tests

Game-free: `make -C mod spawnreg-test` (the registry against fake spawners, its lines, the kinds table against the
spawners' tables; six mutants), `jobs-test` (the action's format, line, gates and the glue's cleanup; four mutants),
`jobeditor-test` (the Spawn rows; two mutants), `bossapi-test` (octopus and quad; one mutant), `debugmenu-test`,
`mstate-test` (the `mstate`, `mreset`, `spawnmembers` and `porterstate` rows, timings and reset bookkeeping against the registry; 16 mutants), `tarstructs-test` (`tar.structures`: which traps spare, the circles and their linger, the hook's answer, the `structstate` rows; six mutants), `labreads-test` (`killgroup` against the registry: beaten, respawned, cleared, a key and a tag, a group not alive skipped; `lifestate`'s rows; `memstate`'s mark; the release-build refusal; mutants `KILLGROUP_DESPAWN`, `LABREADS_RELEASE`), and
`make -C world jobs-test` (the server takes a spawn job, its tier and `traps`).
