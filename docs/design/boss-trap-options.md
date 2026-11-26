# Boss trap options

Design specification for the options of every boss and enemy that a Strandbox trap or a job places: what each option
means, what the mod and the game already provide for it, what is missing, the order in which to build the rest, and how
the options appear in Strandbox and in the job format. Engineering reference for contributors working on the
[spawn registry](../reference/features/spawn-registry.md), [Strandbox](../players/strandbox.md) and the
[job runner](../reference/features/jobs.md). Status: **Planned** (2026-11-25), apart from gap 1 (the option schema:
**In development**, 2026-11-25, `mod/trapopts.h`). The repository contains no game files.

- [Goal and rules](#goal-and-rules)
- [Labels used here](#labels-used-here)
- [Game research cited](#game-research-cited)
- [The option model](#the-option-model)
- [Targeting, pathing and awareness](#targeting-pathing-and-awareness)
- [Catcher bosses](#catcher-bosses)
- [BTs](#bts)
- [MULEs and Demens](#mules-and-demens)
- [Soldiers, Higgs and Cliff](#soldiers-higgs-and-cliff)
- [Guns, launchers, tanks and planes](#guns-launchers-tanks-and-planes)
- [Gap list in build order](#gap-list-in-build-order)
- [Strandbox menu](#strandbox-menu)
- [Job format](#job-format)
- [Future: structures and props](#future-structures-and-props)
- [Documents corrected](#documents-corrected)

## Goal and rules

Goal: in Strandbox a player places a trap of any boss or enemy kind and sets every option someone would sensibly want
when building a trap or a job: how many, where, when it fires, whom it hunts, how it moves, how alert and how hard it
is, what is special about the kind, how long it lives, whether it comes back, and which players' games it appears in.
Spawn and despawn are instant. Nothing is dropped because it is hard: an option the game can back is built; an option
it cannot back yet is listed as missing with the research it needs, never faked.

Rules for every option:

1. One option model for every kind. A kind that does not take an option refuses it with a reason, as the registry
   refuses a behaviour today (`spawnkinds.h` `allows`, `refused`).
2. Every option is a field of the registry's `Placement`, of the job's `spawn` action and of the lab's `spawn` line;
   Strandbox posts it through its edit lines. One parser checks it in the mod, the server and the launcher.
3. Defaults reproduce today's behaviour, so a format 2 document keeps its meaning and its digest.
4. An option that writes game memory has a mutant that must fail its test (AGENTS.md rule 4), and its writes are
   undone at release and forgotten (never written) at a world change, as the registry does now.
5. Each game makes and owns its own actors. An option never writes another game's memory; co-op options decide which
   games make a trap, not who controls it.

Terms: a **trap** is a trigger with one or more spawn actions; a **group** is one placement (kind, count, place) under
one registry key; a **member** is one actor or one boss fight of a group; a member's **home** is its own point.

## Labels used here

| Label | Meaning |
|---|---|
| Now | Built in the mod; the command or field is named. Built is not verified: STATUS.md has the status of each feature |
| Partly | Built for some kinds, or only as a lab line, or only half of the option |
| Missing | Not built |

Difficulty: **S** wiring of code that exists; **M** new code on game paths already read; **L** static research and a
live probe first; **XL** the game's mechanism is unknown.

## Game research cited

The tables cite sections of [game_offsets.md](../../mod/game_offsets.md) and the research notes by these codes.

| Code | Section |
|---|---|
| A1 | [Enemies: the game actor manager](../../mod/game_offsets.md#enemies-the-game-actor-manager) |
| A2 | [Moving a MULE, and whom its AI notices](../../mod/game_offsets.md#moving-a-mule-and-whom-its-ai-notices) |
| A3 | [What gives a MULE its goal](../../mod/game_offsets.md#what-gives-a-mule-its-goal-and-how-the-goal-could-follow-the-host) |
| A4 | [The walk's gait](../../mod/game_offsets.md#the-walks-gait-the-move-speed-request) |
| B1 | [BTs: what destroys a gazer](../../mod/game_offsets.md#bts-what-destroys-a-gazer-and-the-catcher-command) |
| B2 | [BTs: the gazer and catcher managers](../../mod/game_offsets.md#bts-the-gazer-and-catcher-managers) |
| B3 | [Ordinary BTs in the open world](../../mod/game_offsets.md#ordinary-bts-in-the-open-world) |
| B4 | [Stray gazers](../../mod/game_offsets.md#stray-gazers-live-2026-11-24-sk1) |
| C1 | [Catcher life](../../mod/game_offsets.md#catcher-life) |
| C2 | [A story BT boss on demand](../../mod/game_offsets.md#a-story-bt-boss-on-demand) (`EDSCatcherType`, catcher commands, `ForceDeactivate`) |
| C3 | [Open-world spawners](../../mod/game_offsets.md#open-world-spawners-the-calls-the-lab-commands-make-static-2026-11-23-unverified-live) (cleared spheres, MULE reinforcement lifetime, patrol paths) |
| C4 | [Catcher fights anywhere](../../mod/game_offsets.md#catcher-fights-anywhere-spawn-points-keeping-a-territory-listing-it-again-static-2026-11-23-unverified-live) (territories, spawn points) |
| C5 | [The boss actor's parameter resource](../../mod/game_offsets.md#the-boss-actors-parameter-resource-2026-11-23-static--one-crash-record--fake) (difficulty, `LifeScale`, `TarType`) |
| C6 | [Boss state outside a replay](../../mod/game_offsets.md#boss-state-outside-a-replay) (life, titan parts and phase flags) |
| C7 | [How many catcher bosses at once](../../mod/game_offsets.md#how-many-catcher-bosses-at-once) |
| C8 | [Real captures and the end-of-fight message](../../mod/game_offsets.md#real-captures-and-the-end-of-fight-message) |
| T1 | [How a titan picks where to go](../../mod/game_offsets.md#how-a-titan-picks-where-to-go-2026-11-24-static) |
| T2 | [Each titan's own path](../../mod/game_offsets.md#each-titans-own-path-pathhold-2026-11-24-static) (the move helper's path at `+0x80`) |
| T3 | [A titan must leave before its world is torn down](../../mod/game_offsets.md#a-titan-must-leave-before-its-world-is-torn-down-2026-11-24-static--live-crash) (its child entities) |
| W1 | [Where a whale goes](../../mod/game_offsets.md#where-a-whale-goes-binary) |
| W4 | [A whale held at its point: refused](../../mod/game_offsets.md#a-whale-held-at-its-point-refused-binary-and-live-2026-11-25) (the porter reads) |
| W2 | [A whale held at a point (OverridePosition)](../../mod/game_offsets.md#a-whale-held-at-a-point-overrideposition) |
| W3 | [Holding a whale near an anchor](../../research/whale-hold.md) (AI tasks, dive and flight) |
| Q1 | [Octopus and quad held at a point](../../mod/game_offsets.md#octopus-and-quad-held-at-a-point-the-mover-clamp) |
| G1 | [Titans and whales at will](../../mod/game_offsets.md#titans-and-whales-at-will-bossapi) (ghost far fight, hunter manager) |
| M1 | [MULEs and Demens without a camp](../../mod/game_offsets.md#mules-and-demens-without-a-camp) |
| M2 | [Locator, AI and equipment](../../mod/game_offsets.md#locator-ai-and-equipment) |
| H1 | [Warriors in the open world](../../mod/game_offsets.md#warriors-in-the-open-world) |
| H2 | [Higgs lab creation in the open world](../../mod/game_offsets.md#higgs-lab-creation-in-the-open-world) (battle ring, phases) |
| H3 | [Human bosses streamed by Location](../../mod/game_offsets.md#human-bosses-streamed-by-location-humanload) |
| H4 | [Several Higgs at once](../../mod/game_offsets.md#several-higgs-at-once-binary) |
| P1 | [Porter invulnerability for the lab](../../mod/game_offsets.md#porter-invulnerability-for-the-lab-godmode) |
| R1 | [Several bosses at once](../../research/multiple-bosses.md) (global fight state, realization radius) |
| R2 | [Spawn atlas](../../research/spawn-atlas.md) (limits, placement record) |

## The option model

These options apply to every kind. The per-family sections below add targeting, pathing, awareness, difficulty and
kind options.

### Placement

| Option | Values (default) | Status | Backing, difficulty |
|---|---|---|---|
| `kind` | a row of `spawnkinds.h` | Now: `spawn KIND`, job `spawn.kind` | S |
| `count` | 1..the kind's ceiling (1) | Partly: the registry takes 1..8192; the job format and Strandbox stop at 64 | R2 limits; S |
| `at` | the porter's place, a checkpoint, an area's centre, typed coordinates | Partly: here and checkpoint N (Strandbox `AT`); area centre missing | S |
| `ground` | `snap` (snap), `keep` | Partly: every spawn is put on the ground under its point (`groundz.h`, highest surface at most 60 m above); no way to keep a roof or bridge height that is lower | S |
| `formation` | `ring` (ring), `line`, `grid`, `scatter` in a radius, `points` (a list) | Partly: ring of `spread` m (`spawnreg::points`); the rest missing | Pure geometry; S |
| `spread` | 0..500 m (the kind's own) | Now: job `spawn.spread`, `spawn ... spread M` | S |
| `yaw` | 0..359 degrees (facing the porter) | Partly: lab line `yaw DEG` only; not in the job format | A catcher fight request and every actor setup take a rotation (C2, M1); S |

### Trigger

The trap's trigger is the job's `when` ([format](../reference/features/jobs.md#interfaces-as-built)). A spawn needs no
trigger kinds of its own except `cleared`, which makes waves.

| Option | Values | Status | Difficulty |
|---|---|---|---|
| Immediate | at the run's start, at a stage's start | Partly: `after 0` and `stage start` in the format; Strandbox has "After seconds" only (one managed stage) | S |
| Porter enters a radius | `enter` / `leave` an area (circle 2..500 m, polygon) | Now (Strandbox: circle, enter, leave) | S |
| Timer | `after` N s since start or stage; `every` N s | Partly: `every` in the format, not in Strandbox | S |
| Job stage | `stage` start or end | Partly: format only | S |
| Porter state | `down`, `caught`, `cases_below` | Now (Strandbox: down, caught) | S |
| `cleared` | every member of trap T gone (beaten or despawned) | Missing: the registry already knows a group is `Gone` | S |
| `who` | first, each, team | Partly: format only; Strandbox writes `first` | S |

### Spawn style

| Option | Values (default) | Status | Backing, difficulty |
|---|---|---|---|
| `style` | `instant` (kind's default), `native` | Partly: MULEs, Demens, BTs and Higgs are inserted directly at their point (`0x2dcff20`); soldiers come by the game's reinforcement request and are moved to their point (H1); bosses always come by the game's fight request, with its own appearance and tar; MULEs can also come the native way (`mulereinforce`, from a loaded patrol path's first node) | Boss without its appearance: XL (the `appear` and `appear_wait` tasks are AI data, W3) |
| `preload` | `job` (job), `trigger`, `off` | Partly: `spawnpreload KIND` (lab, kept 10 min) and a 2 min linger after a kind's last group; jobs and Strandbox do not preload | Preload every trap kind within reach when a job loads or a draft opens, with pools sized from the job's counts (`poolFor`); M |
| Instant despawn | always | Partly: humans, MULEs and BTs release with one call; a boss needs the fight's end, its territory dropped and, for a titan, its entity taken out (G1); instant boss despawn is in development | M |

### Lifetime and respawn

| Option | Values (default) | Status | Backing, difficulty |
|---|---|---|---|
| `until` | `stage` (stage), `run`, `seconds` N, `far` R m, `forever` (lab only) | Partly: the stage the trap fired in, or the run; `seconds` and `far` missing | Registry timer and a porter distance check; the game's own reinforcement lifetime (C3: setup `+0x68`) backs `seconds` for MULEs; S |
| `despawn` | `vanish` (vanish), `retreat` | Partly: vanish is the release; the catcher command `ForceOrderToReturn` ends every fight, not one (C2, C8) | One fight's retreat: L |
| `respawn` | off (off), after N s, at most M times, while the trigger's condition holds | Missing (instant despawn makes it cheap) | Placed fights leave no cleared sphere (`PlacedSpheres`), so a boss can come back at the same point; S to M |
| Save | nothing of a trap stays in the save | Now for catcher traps: their cleared spheres are taken out (`catcherat_end 101`, `PlacedSpheres`) | Crater after a voidout in a trap: unknown |
| `defeat` objective | a trap's members all beaten (count N of them) | Partly: `defeat` names a `boss_trap` or `arena` trigger only | Registry group `Gone` with "beaten" kept apart from "despawned"; S |

### Co-op: which games make a trap

Every game runs its own world: an actor exists only in the game that made it, and every AI hunts that game's porter.
A trap therefore says which games make it.

| Option | Values (default) | Status | Difficulty |
|---|---|---|---|
| `games` | `trigger`: the game whose porter fired it | Now (`where: self`) | S |
| | `each`: every convoy member within R m of the place, each its own copy | Partly: non-boss kinds within 300 m (convoy copies, `Runner::remote`); a boss is the firing member's only | Bosses in every game: M (each game its own keyed fight) |
| | `nearest`: the member nearest the place | Missing | S |
| | `rival`: every other runner's game (race, hostile mode) | Missing | M (the same remote dispatch, gated by the job's hostile actions) |
| `same_places` | members stand at the same places in every game | Missing: needs the job-scoped key for `group_enemy_positions` ([jobs.md](../reference/features/jobs.md), spawns in co-op) | L |
| `shared_life` | one boss life for the convoy | Missing: the story-boss sharing (owner, visitors, one life) reads only replays (C7, `storyboss::readLocal`) | L |
| Markers | the trap's places as HUD markers in Strandbox | Now (the nearest 16 places) | S |

## Targeting, pathing and awareness

**Targeting.** Every boss and enemy AI reads its own game's porter: the catcher code calls the player getter at 112
sites (W4), a titan follows the porter's position binding (T1), a whale keeps 200 m from the porter (W1), a MULE's
perception and cargo theft read the player (A2). So "hunt player X" is `games` above: the trap is made in X's game.
Inside one game a member's target is one of:

| `target` | Meaning |
|---|---|
| `porter` (default) | Hunts this game's porter, as the game does |
| `point` | Goes to its home or route and stays there; turns on the porter only inside `engage` m (pathing below) |
| `none` | Calm: present, does not attack until hurt (awareness below) |

Hunting another player's stand-in body inside one game needs the faction and `AlertForEntity` reads of A2: XL.

**Pathing.** One field, `move`, with these modes; a kind takes the modes its AI can follow:

| `move` | Meaning |
|---|---|
| `roam` (default) | The kind's own AI: a territory for a boss, idling for MULEs, a patrol path for soldiers |
| `hold` R | Each member stays within R m of its home (put back when farther) |
| `toward` | Comes at the porter |
| `route` P | Walks route P drawn in Strandbox (`loop`, `pingpong` or `once`); P is a job `paths` entry |
| `follow` | Keeps after the porter wherever he goes (a moving route) |

`engage` R (0: the kind's own): the distance at which a member on `hold`, `route` or `point` turns on the porter.

**Awareness.** `aware`: `calm` (asleep or unaware), `normal` (default: the game's own), `alert` (searching for the
porter from the start). `detect`: a scale on the kind's own detection distance, where the game exposes one.

## Catcher bosses

Titan, whale, octopus, quad and ghost (`EDSCatcherType` 3, 2, 0, 1, 4; C2). Each is a keyed far fight on a territory
the mod keeps (`bossapi.h`, `catcherfar`); every boss of one kind shares that territory.

### Targeting and pathing

| Option | Kinds | Status | Backing, difficulty |
|---|---|---|---|
| `target porter` | all | Now | S |
| `hold` R | titan | Now: `spawn titan ... hold` (its own 9-node ring route of 2 m, `path=hold`) | T2; S |
| | whale | Partly: OverridePosition at its point, its mover clamp and every entity clamp at its radius (10 m by default); in a live run held whales left their points in their attack with the mover clamp alone | W2, W3: which writer moves it in the attack; L |
| | octopus | Partly: entity and catcher actor placed at the point, both clamped, put back each tick | Q1: not seen staying yet; L |
| | quad | In development: the same, its third entity writer (`0x22e97f0`) clamped too; its territory kept at 400 m while held (its fight ended when the porter left its 140 m) | Q1; live check |
| | ghost | In development: held like the octopus and the quad (body and catcher actor clamped, put back) | live check |
| `hold` radius | octopus, quad, whale | Partly: `bossplace ... hold R` / `radius M` (lab, default 10 m); not in `spawn` or the job | S |
| `roam` | all | Now (in its territory) | S |
| `toward` | titan | Now: `path=toward` lays its route through the porter's place at the call | T1; S |
| | whale | Now in effect: its AI keeps 200 m from the porter and closes on him | W1 |
| | octopus, quad, ghost | Missing: refused (`toward is the titan path's`) | XL |
| `route` | titan | In development: `move.mode=route` with `move.route`: its drawn route (up to 40 points) patrolled point by point (its own path a ring at the next point; live pr3: the whole route as its path left it at the edge nearest the porter) | T2; live check |
| | whale | Missing: its move and attack paths are AI facts (`whale_move_path`, `whale_attack_path`, W3) | XL |
| | octopus, quad, ghost | Missing: no path in their AI | XL |
| `follow` | titan | In development: `move.mode=follow`: its own path a line from it to the porter, laid again every 2 s | T2; live check |
| `engage` R | titan | Missing: `DefaultStartMoveDistance` / `DefaultEndMoveDistance` (`DSCatcherTitanParameter` `+0x40`/`+0x44`, T1) through a private copy of the parameter per trap | L |
| | others | Missing: `ActiveAreaDistance` `P+0x20`, `MimimumSpawnDistance` `P+0x24` (C5) | L |
| `target none`, `aware calm` | all | `aware=calm` in development: `MsgSleepAIIndividual` to its entity, woken by a hit or the porter within `move.engage`; `target none` missing | live check: surfaced and idle while asleep |

### Difficulty and world

| Option | Values (default) | Status | Backing, difficulty |
|---|---|---|---|
| `life` | 10..1000 % of the kind's full life (100) | In development: a private parameter per fight (`MaxLife`) for the octopus, quad, whale and ghost; the titan's damage scale (`+0x8e0`) | Full life per trap: a private parameter copy with its difficulty entries' `LifeScale` (`P+0x38..+0x58`, `+0x20`) set as the keyed territory's `OverraideParameterResource` `T+0x88` (C5); M |
| `damage` | % of the kind's damage to the porter (100) | Missing: the difficulty level (`0x2e1ef10`, 0..4) picks the difficulty entry for all fights; fields beyond `LifeScale` not read | L |
| `mercy` | `off` (off), `on`: a catch never kills | Missing: godmode holds the porter's NO_DAMAGE, NEVER_DEAD flags (P1); scoped to a trap's life it makes a catch survivable (with godmode a ghost's grab ends at once) | M |
| `tar` | encounter radius, annihilation radius (the territory's) | `tar.encounter` in development: the private parameter's `ActiveAreaDistance` (the catcher's abandon distance; the shared fight polygon and tar shader stay the first fight's); `tar.annihilation` missing (`T+0x84` is shared by the kind) | M |
| `tar.structures` | `spare` (spare), `sink` | In development (2026-11-26, static and game-free tests): `sink` is the game's own (structures in the fight's tar sink and tilt, and stand up when it ends); `spare` keeps them up within 600 m of the trap's point (or `tar.encounter` + 100 m) while the trap lives and 30 s after: the structure tick's tar test (`0x2cc4eea`) is answered 0 there (`mod/tarstructs.h`). Titan, whale, octopus, quad, ghost | Done: S |
| `weather` | `on` (on), `off` | Partly: `scenefog off\|on` (lab, global) sets `IsDisableWeatherControl` (`P+0xb7`) on the placed fights' parameters; per trap needs the parameter copy above | S after `life` |
| `tar_type`, boss mode | the fight's tar kind | Missing: `TarType` `P+0x90`, `IsBossMode` `P+0xb5`; the first fight's parameter rules every fight of the run (`C+0xc0`, R1) | L |
| Count | 1..64 alive | Partly: 64 keyed fights (`multiboss::MaxFights`, a mod bound); the binary has no count limit; fights past the fourth get no effect slot (C7) | Raise the bound: S; effect slots: L |

Why `tar.structures` defaults to `spare`: a trap is a player's toy, not the story. The structures near it are often
other players' (shared through the strand server), sinking them changes nothing a player chose, and with `sink` an
instant despawn stands every sunk structure up in one frame (live: a jump ramp 60-80 m from the porter sank, tipped and
snapped back in every titan row). A job that wants the game's flood sets `sink`. The game's own fights are not touched.
Where a `sink` trap and a `spare` trap overlap, `spare` wins inside the spare trap's circle. The tar never wrote a
structure's durability, level or saved place (mod/game_offsets.md, "What a catcher fight's tar does to structures").

### Kind options

| Option | Kind | Status | Backing, difficulty |
|---|---|---|---|
| `parts` | titan | Missing: life per body part, 18 entries (`S+0x5c+12*i`, C6) | Read now, writable like the main life; M |
| `phase` | titan | Missing: phase flags `S+0x134` (C6), `PhaseParameters` | XL |
| `rooted` | titan | Missing: the titan stops walking while the tar is at or above `NoMovePumpTarLevel` (`+0x48`, T1) | Parameter copy; L |
| `grab` | titan | Missing: its catch is the game's; its child entities (`AmelieResource`, `HiggsResource`, `TarBallResource`) come with its init (T3) | XL |
| `dive`, `fly` | whale | `false` in development: `EnableAutoSinking` 0 and `SetRising` 1, `SetFlyMode` 0, sent every second; path-mask and attack choice (`0x2a0cee0`, `0x2a0cab0`) missing | live check |
| `attacks` | whale | Missing: tidal wave, tar beam, smoke missiles, tar bombs (its child resources and attack tasks, W3) | XL |
| `count` | whale | Now: several whales, asked one at a time, each controller checked (`whaleFix`) | S |
| `reinforce` | quad | Missing: a running fight asks extra catchers of its own type (`0x2a287e0`, C2) | L |
| `rearm` | quad | Replaced: its fight ended when the porter left its 140 m territory; a held boss's territory is kept at 400 m instead | S |
| `grab` | ghost | Partly: its encounter is the grab; it ends once the porter is free (`mercy` above) | M |
| `count` | ghost | Missing: one at a time (the area files' unit, pool 1); a larger pool needs the unit remade with no actor alive (R2) | XL |

## BTs

Gazers (pool 256), catcher jellyfish (pool 400), BT areas and hands (`btareas.h`; B2, B3).

| Option | Kinds | Status | Backing, difficulty |
|---|---|---|---|
| `move roam` | gazer, jellyfish | Now: no locator; a gazer gets `DefaultConfig`, not a stray one (B4) | S |
| `hold` R | gazer, jellyfish | Missing: the generic actor teleport (`vt[+0x40]`, A2) as the MULE leash does | M |
| `route`, `follow` | gazer, jellyfish | Missing: gazer movement not read | XL |
| `life` | gazer, jellyfish | Missing: gazer life `+0x180` is written by the mod for kills (B1); a higher start life the same way | S |
| `detect`, `aware` | gazer | Missing: detection byte `+0x1a8` read, not decoded (B1) | L |
| BT area `radius` | btarea | Now: 10..500 m (`spawn btarea ... spread R`) | S |
| `density` | btarea | Now: `count` gazers on a ring inside the radius (`btarea X Y Z R N`) | S |
| `timefall` | btarea | Partly: the game's timed rain influence, renewed every 15 s; strength and length not options | Rain influence (B3, [Shared rain](../../mod/game_offsets.md#shared-rain)); S |
| `catch_brings` | btarea | Missing: a gazer's catch asks a fight of any type at the porter (C2); a kept territory of a chosen kind listed there makes the catch bring that boss | L |
| `hands` place | hands | Partly: inside a BT area the nearest hunting gazer is brought to the point (live once through `huntnear`); the direct crowd request (`0x29b8b50`, `handsAt`) not run | G1, B3; L |
| `hands` radius | hands | Missing: the crowd request's radius argument (45 m by the game) | M after the request runs |
| Count | all | Now: pools as ceilings; gazers raise the unit's entity slots (`R+0x24`) | S |

## MULEs and Demens

`mule`, `demens`, `mule_friendly` (`muleat.h`; M1). Camp-less: each group is its own pool, no camp.

| Option | Status | Backing, difficulty |
|---|---|---|
| `move roam` | Now (their own AI) | S |
| `hold` R | In development (2026-11-25): each member walks a 4-node loop of R m (3 by default) round its home by the forced destination; teleported there only when it does not walk and is 25 m off | A2, A3; S |
| `toward`, `follow` | `follow`: In development (2026-11-25): each member's forced destination on a 4 m ring round the porter, every 250 ms; `toward` missing | M |
| `route` | In development (2026-11-25): the forced destination stepped along the drawn route's nodes (loop, pingpong, once; members 2 m apart); the job posts the route's points with the spawn (`route.points`) | M |
| `aware alert` | In development (2026-11-25): each member alerted for the porter once with `AlertForEntity` "with perfect threat info" (`0x34d5a80`, A2) | L |
| `aware calm` | In development (2026-11-25): each member's AI put to sleep (`0x2551cb0`, what `MsgSleepAIIndividual` calls), woken (`0x2560d90`) when the porter comes inside `move.engage` (never without it) | M |
| `weapon` | Partly: `muleat ... weapon=0xNN` (lab): `0x3d` MultiRod, `0x3f` rubber rifle, `0x4f` Demens rifle, `0x50` shotgun (M2); not in `spawn` or the job | S |
| `life` | Missing: their life value is not read (life state `+0xea0` only, A1) | L |
| `speed` | Missing: an outside "run" request is overwritten by the walk task every tick (A4) | L |
| `until seconds` | Missing: the setup's lifetime float `+0x68` (M1) | S |
| `reinforce` | Partly: `mulereinforce N` (lab, needs a loaded patrol path); `ReinforceMaxCount` `R+0x78` (R2) | M |
| `steal` (cargo theft) | Missing: the theft reads the player; switching it per group is not researched | XL |
| `vehicle` (truck patrol) | Missing: camp riders are child entities of a truck (A3) | XL |
| Count | Now: the class's 8192 ids; weapon slots beyond the game's 288 (`weaponslots`) | S |

## Soldiers, Higgs and Cliff

`soldier`, `soldier_ww2`, `soldier_vn`, `soldier_afg`, `higgs`, `cliff`, `cliff_ww2`, `cliff_vn` (`humanload.h`; H1, H3).
Soldiers are MULE-class actors (MuleType 4): the MULE options above apply to them unless stated.

| Option | Kinds | Status | Backing, difficulty |
|---|---|---|---|
| `era` | soldiers, Cliff | Now: one kind per era | S |
| `hold` R | soldiers | Now: the MULE leash | S |
| `route` | soldiers | In development: as for MULEs (forced destinations along the drawn route); the reinforcement request still makes them on the nearest loaded patrol path's first node | M |
| `weapon` | soldiers | Partly: `warriorat ... weapon=0xNN` (lab) | S |
| `reinforce` | soldiers | Missing: battlefield soldiers are the game's reinforcements with a camp entry (H1) | L |
| Realization | soldiers, MULEs | Limit: while any catcher fight runs, MULE-class actors farther than about 236 m are not realized (R1) | none found |
| `ring` | Higgs | Partly: 8 teleport points on a 12 m ring around his point (H2); radius, count and drawn points missing. `hold` is refused for Higgs (live mx4: he walked 28-30 m to the porter; not built) | S |
| `phase` | Higgs | Partly: `higgsat X Y Z [0\|1]` (lab); the registry uses 0; phase 2 and phase changes are gated (H2) | S for 0/1 |
| `weapons` | Higgs | Partly: stand-in weapons; his own (`0x3c`, `0x4e`) are not loaded with his scene file (H3) | L |
| `life` | Higgs | Missing: life `+0x158`, phase lives `+0x160..+0x168` (H2) | M |
| `count` | Higgs | Partly: one per free pool actor; whether a second gets a body is unknown (H4) | L |
| `move` | Cliff | Partly: roam only; hold needs his locator's battle points (H3) | L |
| `with_soldiers` | Cliff | Partly: a second spawn action in the same trap | S |

## Guns, launchers, tanks and planes

`gun_ww1`, `gun_demens`, `gun_rubber`, `launcher`, `launcher_b`, `launcher_ww2`, `launcher_vn`, `tank`, `plane_ww1`,
`plane_ww2`, `plane_vn` (`humanat`, a locator from the scenes' objects files; H3).

| Option | Status | Difficulty |
|---|---|---|
| Place, count, ring | Now | S |
| `yaw` | Missing in the job: each gets its locator's transform | S |
| Target area of a launcher or bomber | Missing: what the scenes' locators steer is not read | L |
| Tank movement, plane routes | Missing: they take their scene's own data | XL |
| `life` | Missing | L |

## Gap list in build order

Built in this order; each step makes the steps after it usable in Strandbox and jobs at once.

1. **The option schema, end to end.** `spawn.options` in the job format (below), the registry's `Placement` options,
   the lab line's `key=value` options, Strandbox's `spawnopt` line and pickers; the job format and Strandbox take the
   registry's counts instead of 64. S to M. In development (2026-11-25): built game-free; the options with a backing
   work (hold radius, ground keep, weather off, facing), every other one is stored and refused when it would spawn.
2. **Instant spawn and despawn.** A job or an open draft preloads every trap kind within reach, pools sized from the
   job's counts; instant despawn for every family, bosses included (in development). M.
3. **Lifetime, respawn and waves.** `until seconds|far`, `respawn`, the `cleared` trigger and `defeat` for spawn traps,
   with "beaten" kept apart from "despawned". S to M. In development (2026-11-25): `until.seconds`, `until.far`,
   `until.after` run, `respawn.*`, `wave.count`/`wave.every`, the `cleared` condition and a spawn trap's `defeat`.
4. **Co-op.** `games each|nearest|rival` for every kind (each game its own keyed boss fight), the same places in every
   game through the job-scoped key, then one shared boss life for open-world fights. M to L. In development
   (2026-11-25): `games all|trigger|host|player`, one shared boss life, cleared once and despawn for the convoy through
   the convoy's JobEvents ([jobs.md](../reference/features/jobs.md#spawn-traps-in-a-convoy-trapsync)); `nearest` and
   `rival` not built; members on the same ring, each game's own ground; one owner's members' places followed by the
   other games ([jobs.md](../reference/features/jobs.md#trap-members-in-the-same-place)).
5. **Hold that holds.** The whale in its attack, the quad's body writer, the octopus's actor, then the ghost; the hold
   radius in the job format. L.
6. **Routes and follow.** Patrol routes recorded in Strandbox (`paths`); the titan walks its own route (T2); MULEs and
   soldiers step along it by the forced destination (A3); `follow` and `toward` for walking kinds the same way. M.
7. **Awareness of walking kinds.** `aware calm` (AI sleep, the game's asleep state) and `aware alert` (alert level per
   AI), checked live with the porter far from other players. L.
8. **Difficulty.** Boss `life` by a private parameter copy per trap, gazer and Higgs life, `mercy`, `weapon` for MULEs
   and soldiers in the job. M.
9. **Kind options with known backing.** Titan parts and `engage`, Higgs ring and phase, quad reinforcements, BT area
   `catch_brings`, hands radius, per-trap `weather` and `tar`. M to L.
10. **Research for the rest.** Whale dive, flight and attack set; calm bosses; boss `damage`; MULE `speed`, `life` and
    cargo theft; the boss appearance (`style native|instant` for bosses); a second ghost; a target other than the local
    porter. L to XL.

## Strandbox menu

The Traps page keeps **Spawn here** and **Spawn at a checkpoint**. Choosing one opens the trap's own rows; the rows a
kind does not take are hidden, a refused value is shown greyed with its reason, as refused kinds are today.

| Row | Picker |
|---|---|
| Kind | the registry's list |
| Count, Formation, Spread, Facing | numbers and lists (Left/Right, PgUp/PgDn) |
| Place | here, checkpoint N, area N's centre |
| Movement | roam, hold (radius), toward, route (route N), follow; engage distance |
| Target, Awareness | porter, point, calm; calm, normal, alert |
| Difficulty | life %, damage %, mercy, weather, tar radius |
| Kind options | the kind's own rows (whale dive, Higgs ring and phase, soldier weapon, ...) |
| Trigger | as today (enter, leave, checkpoint, after seconds, down, caught), plus cleared trap N |
| Lifetime, Respawn | until stage / run / N s / far R m; respawn off or after N s, at most M times |
| Games | trigger player, each member, nearest member, rivals |
| Try it (test mode) | spawn now where it would fire, despawn now (`spawn ... tag K`, `despawn tag K`) |

A **Routes** row on the Line page records a patrol route with **K** as the line is recorded (`r1`, `r2`, ...); its
nodes are HUD markers while the draft is open. The edit line stays `spawn KIND COUNT BEHAVIOUR SPREAD WHEN WHICH S [AT]`;
each further option is one line, `spawnopt N KEY VALUE` (trigger N, 0 the last), so the line grammar does not grow with
the options.

## Job format

Format 2 is unchanged. A document whose spawn action has `options`, or that has `paths`, says `"format": 3`. In format 3
`options` holds only the options that differ from their defaults, in the order of the table below; with none it is
left out. So a new option needs no new format and does not change the digest of a document that does not use it; a
build that does not know an option refuses the document (an unknown key is refused today), never ignores it.

```json
{
  "format": 3,
  "paths": [{"id": "r1", "points": "DSR1-...", "mode": "loop"}],
  "triggers": [{
    "id": "t1", "when": {"enter": "a1"}, "who": "first", "once": true, "every": 0,
    "do": [{"spawn": {
      "kind": "titan", "count": 3, "at": [1176, 336, 120], "behaviour": "hold", "spread": 30,
      "options": {
        "formation": "line", "yaw": 90, "ground": "snap",
        "move": {"mode": "route", "route": "r1", "engage": 40},
        "target": "porter", "aware": "normal",
        "life": 150, "mercy": true, "weather": "off",
        "kind": {"parts": 120},
        "until": {"after": "stage", "seconds": 600, "far": 400},
        "respawn": {"seconds": 30, "times": 3},
        "games": "each", "range": 300,
        "style": "instant", "preload": "job"
      }
    }, "where": "self"}]
  }]
}
```

| Key in `options` | Values | Default |
|---|---|---|
| `formation` | `ring`, `line`, `grid`, `scatter`, `points` (with `"points": [[x,y,z]...]`) | `ring` |
| `yaw` | 0..359 | none (the kind's own facing) |
| `ground` | `snap`, `keep` | `snap` |
| `move` | `{"mode": route\|follow, "radius", "route", "engage"}`; `behaviour` stays the base field (hold, roam, toward), `move.mode` adds `route` and `follow` | the `behaviour` |
| `target`, `aware`, `detect` | `porter`, `point`, `none`; `calm`, `normal`, `alert`; 25..400 % | `porter`, `normal`, 100 |
| `life`, `damage`, `mercy`, `weather`, `tar` | 10..1000 %; 10..1000 %; bool; `on`/`off`; `{"encounter", "annihilation"}` m, `{"structures": "sink"\|"spare"}` | 100, 100, false, `on`, the kind's, `spare` |
| `kind` | the kind's own options, keyed by the names in the sections above | none |
| `until` | `{"after": stage\|run, "seconds": 1..43200, "far": 10..5000}` | `{"after": "stage"}` |
| `wave` | `{"count": 2..100, "every": 1..3600}` | none (`every` 30) |
| `respawn` | `{"seconds": 1..3600, "times": 1..1000}` | none |
| `games`, `range` | `trigger`, `each`, `nearest`, `rival`; 10..5000 m | `trigger`, 300 |
| `style`, `preload` | `instant`, `native`; `job`, `trigger`, `off` | the kind's, `job` |

New trigger condition in format 3: `{"cleared": trigger id}` (every group of that trigger's spawn actions gone). The
`defeat` objective may name a trigger with a spawn action (every group of it beaten). As built, waves are timed
(`wave.count`, `wave.every`); waves of different kinds are triggers chained by `cleared`.

The lab line takes the same options as `key=value` after the existing words:
`spawn KIND N X Y [Z] [hold|roam|toward] [spread M] [yaw D] [tag K] [move.radius=25] [life=150] [until.seconds=600] ...`
(the option's full name, a group's member with its dot).
The server reads format 3 with the same parser; its `job_actions` tiers are unchanged (a spawn is `boss` for a boss
kind, else `enemies`), and `count` is checked against the registry's ceilings.

## Future: structures and props

Strandbox will also place buildings and other game assets along a recorded job run. A placement is therefore generic:
an **asset** (a spawn kind today; a structure or prop by its game resource later), a place and facing (on the ground
unless `ground=keep`), options, and a lifetime and trigger. Bosses and enemies are one asset family among several. The
extension points, built so that a new family is an addition, not a redesign:

| Where | Today | A structure or prop family adds |
|---|---|---|
| `mod/assets.h` | `Family::Enemy`: the spawn registry's kinds (`spawnkinds.h`) | Its family value and rows (name, what, ceiling, refusal) |
| `mod/trapopts.h` | Each option names its family: `""` any asset (formation, facing, ground, lifetime, respawn, games, style, preload), `"enemy"` (movement, targeting, awareness, difficulty, kind options) | Options of its own family (variant, level, owner, ...); the shared ones apply unchanged |
| `mod/spawnreg.h` | `Placement.kind` names the asset; one `Backend` per spawner family | A `Backend` for its spawner (the mod's structure placement), registered like the others |
| Job format | The `spawn` action's `kind` is the asset's name; `options`, `paths` and triggers are shared | Its asset names; a new action name only if its document fields differ |
| Co-op sync | A convoy's trap is one trap in every game: `games`, and the JobEvents TrapCleared, TrapGone and TrapDespawned by trigger; TrapLife for boss members | Nothing for placement, clear and give-back; a life only if its assets have one |
| Strandbox | The Spawn rows' picker lists `assets::count()` / `assets::at()`; **Spawn option** lists the options the asset takes | Its rows appear in the same picker |

Not built: any structure or prop family. Placing structures along a line also needs the line's points as placement
anchors (every N m, at a checkpoint), which the `formation` and `paths` options can carry.

## Documents corrected

The disagreements found while writing this (2026-11-25) are corrected in the same change as gap 1: the whale, octopus
and quad hold in [spawn-registry.md](../reference/features/spawn-registry.md), and a spawn's count (the kind's own
ceiling) and the kind names in [strandbox.md](../players/strandbox.md) and [jobs.md](../reference/features/jobs.md).
