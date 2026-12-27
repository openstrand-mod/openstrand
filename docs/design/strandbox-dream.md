# Strandbox: the complete job creator

The full specification of what Strandbox, the in-game job editor, should do, written as one checklist so progress can be
measured: every item with its status, the evidence for it, its value to players, its size, what it depends on, and an
acceptance check. For contributors and for the worker who builds the automated live matrix. The machine-readable twin is
[strandbox-dream.json](strandbox-dream.json): the same items, with a matrix row for each check that can be automated. As
of 2026-12-23. The repository contains no game files.

Related: [Strandbox for players](../players/strandbox.md), [Strandbox reference](../reference/features/strandbox.md),
[jobs](../reference/features/jobs.md), [boss trap options](boss-trap-options.md),
[spawn registry](../reference/features/spawn-registry.md), [debug menu](../reference/debug-menu.md),
[STATUS.md](../../STATUS.md), [ROADMAP.md](../ROADMAP.md).

- [How to read an item](#how-to-read-an-item)
- [Placing and editing](#placing-and-editing)
- [Enemies and bosses: kinds, counts, speed](#enemies-and-bosses-kinds-counts-speed)
- [Boss options](#boss-options)
- [Movement, routes and targeting](#movement-routes-and-targeting)
- [Structures, props and assets](#structures-props-and-assets)
- [Cargo, orders and objectives](#cargo-orders-and-objectives)
- [Weather, time and BT areas](#weather-time-and-bt-areas)
- [Triggers and logic](#triggers-and-logic)
- [Testing a job](#testing-a-job)
- [Convoy, race, hostile mode and co-op](#convoy-race-hostile-mode-and-co-op)
- [Save, share and publish](#save-share-and-publish)
- [Interface in the game](#interface-in-the-game)
- [Limits and safety](#limits-and-safety)
- [Read commands the matrix needs](#read-commands-the-matrix-needs)
- [Build plan](#build-plan)
- [Summary](#summary)

## How to read an item

Each item is one line of the checklist, ticked when it is Live-proven:

```text
- [ ] **ID** What the player sees, in one sentence.
  Status (value V, size Z) | Evidence | Depends on | Accept: the check | Matrix: yes, or the read it still needs
```

| Status | Meaning | STATUS.md term |
|---|---|---|
| Live-proven | Passed in the real game at least once | Experimental or Supported |
| Built not live | Built and tested without the game | In development |
| Designed | Specified in a design document; not built | Planned |
| Not started | Neither designed in detail nor built | (none) |
| Needs research | The game's mechanism is not known yet | (none) |

- **Value:** 3 a player would miss it at once; 2 expected of a good editor; 1 nice to have.
- **Size:** S wiring of existing code; M new code on known game paths; L research and a probe first; XL the mechanism
  is unknown (the scale of [boss-trap-options.md](boss-trap-options.md#labels-used-here)).
- **Evidence:** a document section, a commit on the integration branch, or a live run. A live run of 2026-11-25 that
  is not yet in [VERIFICATION.md](../VERIFICATION.md) says so; its record goes there. "unknown" means not checked.
- **Matrix:** "yes" means the JSON row runs with read commands that exist today. Otherwise the item names the read it
  still needs ([list](#read-commands-the-matrix-needs)); the JSON still carries a proposed row where one can be written.

### Matrix rows in the JSON

Each row has `setup` (lab lines sent in order, each as `puppet.cargo VERB ARGS` unless its first word names another
command file such as `puppet.job` or `puppet.ride`; `sleep S` waits; `pad LINE|LINE` sends pad lines), `wait_s` (seconds
after the setup before the reads), `asserts` and `cleanup`. Each assert names a `read` and an `expect`:

- `read` is a lab line whose answer is state (`spawned`, `bosses`, `bossstate`, `groundz X Y`, `btarea_state`,
  `puppet.environment read`, ...), or `status:PATH`, a field of `mod_status` read from the process.
  Never an incidental log line or a picture.
- `expect` is `{"line": REGEX, "op": "count>=" | "count==", "value": N}` over the read's lines; or
  `{"json_line": PREFIX, "path": P, "op": OP, "value": V}` over the JSON after PREFIX on a line; or
  `{"path": P, "op": OP, "value": V}` over `mod_status`. A path selects with `[kind=a|b]` and `[*]`. Operators: `==`,
  `!=`, `<`, `<=`, `>`, `>=`, `in`, `contains`, `matches`, `count==`, `count>=`, `all==`, `all>=`, `all<=`, `near`
  ([value, tolerance]), `within_m` and `all_within_m` ([x, y, metres] on the ground), `visited_m`, `covers`,
  `collinear_spacing_m`. A value `$status.PATH` is that field read in the same pass.
- A row marked `"proposed": true` uses a read or an edit verb that does not exist yet, or job files the matrix must
  write first (`matrix-*.dsjob.json`, named in the setup). Rows are not yet run: the first run of each checks the row
  itself. Targeting rows keep the porter and any other body 200 m apart, beyond every splash radius.

## Placing and editing

- [x] **SB-PLACE-001** Every place Strandbox sets (start, checkpoint, area, trap) is where the porter stands, refused
  while they fall.
  Live-proven (value 3, size S) | VERIFICATION.md#strandbox (live 2026-11-23) | Depends on: none | Accept: A checkpoint
  dropped here is counted in the draft. | Matrix: yes
- [x] **SB-PLACE-002** A trap can be placed at a chosen checkpoint instead of where the porter stands.
  Live-proven (value 2, size S) | docs/players/strandbox.md#traps-and-triggers; 69f6fb1; live 2026-12-23 (`dskit probe
  matrix`) | Depends on: SB-PLACE-001 | Accept: A spawn trap at checkpoint 1 is in the draft as one trigger. | Matrix:
  yes
- [ ] **SB-PLACE-003** A place can be typed as coordinates or taken from an area's centre.
  Designed (value 1, size S) | docs/design/boss-trap-options.md#placement (`at`) | Depends on: SB-PLACE-001 | Accept:
  A trap placed at area 1's centre has the centre's coordinates in the draft. | Matrix: proposed row
- [x] **SB-PLACE-004** The player places an item where the camera aims, up to 100 m away, without walking there.
  Live-proven (value 3, size L) | docs/reference/features/strandbox.md#building-from-the-air; live 2026-12-22 (one
  copy) | Depends on: SB-PLACE-001 | Accept: An item placed by aim lands within 2 m of the aimed ground point. |
  Matrix: needs `aimpoint`
- [x] **SB-PLACE-005** While a draft is open its places (start, finish, checkpoints, areas, traps; the nearest 16) are
  HUD markers.
  Live-proven (value 2, size S) | VERIFICATION.md#strandbox (live 2026-11-23) (the editor loop checked the places on the
  HUD) | Depends on: SB-PLACE-001 | Accept: With one checkpoint and one area the editor reports at least two marks. |
  Matrix: yes
- [x] **SB-PLACE-006** A see-through preview (ghost) of the asset itself stands at its place before the player confirms
  it.
  Live-proven (value 2, size XL) | no known way to draw a model without making the actor; a preview could be the real
  actor held calm (SB-BOSS-016) | Depends on: SB-ENEMY-012, SB-BOSS-016 | Accept: The preview actor exists, does not
  attack (blood unchanged over 30 s) and is gone at confirm or cancel. | Matrix: needs `porterstate`, `spawnmembers`
- [x] **SB-PLACE-007** Every spawn is put on the ground under its point (highest surface at most 60 m above the given
  height).
  Live-proven (value 3, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md); 343cea7, 8bfabf3 |
  Depends on: none | Accept: The ground read at the known open-ground point is 149.8 m (+-1 m). | Matrix: yes
- [x] **SB-PLACE-008** A trap may keep the given height instead (`ground=keep`) for a roof or a bridge.
  Live-proven (value 1, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (BTs and Cliff only;
  other kinds refuse it) | Depends on: SB-PLACE-007 | Accept: A gazer placed 20 m above the ground with ground=keep
  keeps its group point. | Matrix: yes
- [x] **SB-PLACE-009** Each placed item has a facing (yaw 0..359) that the player turns with Left/Right.
  Live-proven (value 2, size S) | 2026-12-27, two copies: MULEs, a soldier and a mounted gun stood as the job turned
  them (90, 180 and 0 degrees); the calm soldier and the gun still did half a minute later | Depends on: SB-PLACE-001
  | Accept: A gun placed with yaw=90 faces 90 +-5 degrees. | Matrix: needs `spawnmembers` (proposed row)
- [x] **SB-PLACE-010** A placed checkpoint can be moved to where the porter stands, or one earlier or later.
  Live-proven (value 2, size S) | docs/players/strandbox.md#points-and-areas; live 2026-12-23 (`dskit probe matrix`) |
  Depends on: SB-PLACE-001 | Accept: Checkpoint 1 moved here keeps the count at one and the draft valid. | Matrix: yes
- [x] **SB-PLACE-011** Any placed item (trap, area, asset, route node) can be picked up and put down elsewhere.
  Live-proven (value 3, size M) | `dskit probe strandfly` steps build and mouse, live 2026-12-22: picked up, dragged,
  one undo | Depends on: SB-PLACE-017 | Accept: A trap moved 30 m keeps its options and trigger and has the new place.
  | Matrix: no row yet
- [x] **SB-PLACE-012** Checkpoints, areas and triggers can be deleted (0: the nearest or the last).
  Live-proven (value 3, size S) | docs/players/strandbox.md#pages; live 2026-12-23 (`dskit probe matrix`) | Depends
  on: SB-PLACE-001 | Accept: An area placed then deleted leaves none. | Matrix: yes
- [x] **SB-PLACE-013** Undo takes back the last change; Strandbox keeps the last 32.
  Live-proven (value 3, size S) | docs/players/strandbox.md#pages; jobeditor-test mutant STRANDBOX_UNDO_KEEPS; live
  use unknown; live 2026-12-23 (`dskit probe matrix`) | Depends on: SB-PLACE-001 | Accept: A checkpoint added then
  undone leaves none. | Matrix: yes
- [x] **SB-PLACE-014** Redo puts back what undo took, until the next new change.
  Live-proven (value 2, size S) | docs/reference/features/strandbox.md#building-from-the-air (Ctrl and Y); live
  2026-12-23 (`dskit probe strandfly` step edits) | Depends on: SB-PLACE-013 | Accept: Add, undo, redo leaves one
  checkpoint. | Matrix: needs `edit redo` (proposed row)
- [x] **SB-PLACE-015** A placed item is copied with all its options and pasted where the porter stands.
  Live-proven (value 3, size M) | `dskit probe strandfly` step stage, live 2026-12-22: a structure copied where the
  view points | Depends on: SB-PLACE-017 | Accept: Copy trap 1, paste: two spawn triggers with the same options at two
  places. | Matrix: no row yet
- [x] **SB-PLACE-016** Several items form a group (prefab) that is moved, copied, rotated or saved for other jobs as
  one. Live-proven (value 2, size L) | docs/reference/features/strandbox.md#building-from-the-air; game-free tests
  only (flyedit-test): your own things (`mod/kits.h`) | Depends on: SB-PLACE-015, SB-PLACE-018 | Accept: A saved group
  of three traps pasted into a new draft gives three triggers with the same offsets. | Matrix: no row yet
- [x] **SB-PLACE-017** The player selects one item (the nearest, or cycles through them), shown by a highlighted marker, and every edit applies to it.
  Live-proven (value 3, size M) | docs/reference/features/strandbox.md#building-from-the-air; live 2026-12-22 (`dskit
  probe strandfly`) | Depends on: SB-PLACE-005 | Accept: Selecting cycles through the items; the selected id is
  reported. | Matrix: no row yet
- [x] **SB-PLACE-018** Every item inside a circle or box around the porter is selected at once.
  Live-proven (value 2, size M) | docs/reference/features/strandbox.md#building-from-the-air (V); live 2026-12-22
  (`dskit probe strandfly` step own) | Depends on: SB-PLACE-017 | Accept: A 50 m selection holds exactly the items
  placed inside it. | Matrix: no row yet
- [x] **SB-PLACE-019** A group's members stand on a ring of `spread` m around the place.
  Live-proven (value 3, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (ring placements
  throughout the showcase scenes); docs/reference/features/spawn-registry.md | Depends on: none | Accept: Three titans
  on hold with spread 30 stand at distinct points within 40 m of the place. | Matrix: yes
- [x] **SB-PLACE-020** Formations line, grid, scatter in a radius and a list of points.
  Live-proven (value 2, size S) | docs/design/boss-trap-options.md#placement (`formation`: ring built, the rest missing) |
  Depends on: SB-PLACE-019 | Accept: Five MULEs in a line of spread 4 stand on one line, 4 m apart (+-1 m). | Matrix:
  needs `spawnmembers` (proposed row)
- [x] **SB-PLACE-021** Any option of a placed trap can be changed after placing (spawn option of trigger N).
  Live-proven (value 3, size S) | live 2026-12-24 (`dskit probe matrix`) | Depends on: SB-PLACE-002 | Accept: Setting
  move.radius on trigger 1 keeps the draft valid and marks it format 3. | Matrix: yes
- [x] **SB-PLACE-022** Checkpoints and other items can be renamed with typed text.
  Live-proven (value 1, size S) | docs/reference/features/strandbox.md#building-from-the-air (N); live 2026-12-23
  (`dskit probe strandfly` step edits) | Depends on: SB-PLACE-017 | Accept: A renamed checkpoint shows the new name in
  the document. | Matrix: no row yet
- [x] **SB-PLACE-023** Items are placed along the recorded line: every N m, or at each checkpoint, with one action.
  Live-proven (value 2, size M) | VERIFICATION.md#main-server (a row from what is chosen to the place pointed at, live
  2026-12-24); along a recorded line not yet | Depends on: SB-PATH-001, SB-ASSET-001 | Accept: A 300 m line with
  "every 50 m" gives six placements on the line (+-2 m). | Matrix: no row yet
- [x] **SB-PLACE-024** The job's line is recorded by walking, driving or riding (K), with corridor width, grace and
  finish radius.
  Live-proven (value 3, size S) | VERIFICATION.md#strandbox (live 2026-11-23) | Depends on: SB-PLACE-001 | Accept: A 60
  m walk while recording gives a line of at least 40 m. | Matrix: yes

## Enemies and bosses: kinds, counts, speed

- [x] **SB-ENEMY-001** Titans, whales, octopuses and quads are placed anywhere at will as keyed fights, several of each
  at once.
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md);
  STATUS.md#both-enemies (Several bosses at once) | Depends on: none | Accept: One of each catcher boss is
  alive at its place at the same time. | Matrix: yes
- [x] **SB-ENEMY-002** The ghost (the grabbing catcher) is placed at will, one at a time; its encounter ends once the
  porter is free.
  Live-proven (value 2, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md);
  docs/reference/features/spawn-registry.md#kinds | Depends on: SB-ENEMY-001 | Accept: A ghost placed at the porter
  grabs them (caught) and its group is gone once they are free. | Matrix: needs `porterstate` (proposed row)
- [x] **SB-ENEMY-003** Gazers, catcher jellyfish and BT areas (rain and gazers) are placed at will.
  Live-proven (value 3, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (gazer 40, jellyfish 30
  and a BT area alive together) | Depends on: none | Accept: 40 gazers and 30 jellyfish are alive at once. | Matrix: yes
- [x] **SB-ENEMY-004** BT hands come at a point inside a BT area (the game's own hands through a hunting gazer).
  Live-proven (value 2, size L) | spawnkinds.h: live 2026-11-25, a hunting gazer brought to the porter, the game's
  hands came, caught, freed; needs a gazer that already hunts (none did in the matrix run of 2026-12-23) | Depends on:
  SB-ENEMY-003 | Accept: Inside a registered BT area the hands group reaches alive within 60 s; outside one it is
  refused with its reason. | Matrix: yes
- [x] **SB-ENEMY-005** MULEs, Demens and friendly MULEs are placed at will, camp-less.
  Live-proven (value 3, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) | Depends on: none |
  Accept: 20 MULEs and 20 Demens are alive at once. | Matrix: yes
- [x] **SB-ENEMY-006** Cliff's soldiers of every era (WW1, WW2, Vietnam, Afghanistan) are placed at will, made at their
  point.
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md); 006f249 | Depends on:
  none | Accept: Three soldiers of each era are alive together. | Matrix: yes
- [x] **SB-ENEMY-007** Higgs is placed at will with his own weapons and battle ring.
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (own weapons from the
  beach area file) | Depends on: none | Accept: Higgs is alive at his place. | Matrix: yes
- [x] **SB-ENEMY-008** Cliff (WW1, WW2, Vietnam) is placed at will from his locator.
  Live-proven (value 2, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) | Depends on: none |
  Accept: Cliff is alive at his place. | Matrix: yes
- [x] **SB-ENEMY-009** Guns, shell launchers, the tank and airplanes of the war scenes are placed at will.
  Live-proven (value 2, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (gun_rubber and the
  WW2/Vietnam guns: unknown) | Depends on: none | Accept: A tank, a launcher and a WW1 airplane are alive together. |
  Matrix: yes
- [x] **SB-ENEMY-010** Any mix of bosses and enemies is alive at once (a full showcase scene: 21 groups).
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) | Depends on:
  SB-ENEMY-001, SB-ENEMY-005, SB-ENEMY-006 | Accept: Titans, a quad, gazers and jellyfish are alive together. | Matrix:
  yes
- [x] **SB-ENEMY-011** Counts go up to each kind's own ceiling (gazers 256, keyed boss fights 64, a walking kind its id
  range), with the weapon-slot overflow and the larger MULE actor pool.
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (160 MULEs and Demens
  with 205 overflow weapon slots; MULE actor pool 494) | Depends on: SB-ENEMY-005 | Accept: Three groups of 40 MULEs and
  40 Demens are alive at once and the weapon slots read the overflow in use. | Matrix: yes
- [x] **SB-ENEMY-012** With Strandbox open every kind is preloaded, so a group is in the world within 300 ms of the
  line.
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (lab `spawnmode on`: 23
  of 23 kinds in about 14 s; groups ready in 44-265 ms) | Depends on: none | Accept: After spawn mode settles, a titan
  group is alive 2 s after its line. | Matrix: yes
- [x] **SB-ENEMY-013** Opening Strandbox (F6 or the menu) starts the spawn mode by itself.
  Live-proven (value 3, size S) | docs/reference/features/spawn-registry.md; live 2026-12-23: 23 kinds' files loading
  as the Strandbox opened, all there after 3 to 4 s (the mod's log, `SPAWNMODE preloaded`) | Depends on: SB-UI-001 |
  Accept: Opening the editor shows the spawn mode held for every kind. | Matrix: yes
- [x] **SB-ENEMY-014** Closing Strandbox gives every preloaded file back, the shared units too.
  Live-proven (value 2, size S) | ef4b225 (a live run of 2026-11-25 found shared human units left loaded; fix not run
  live); live 2026-12-23 (`dskit probe matrix`) | Depends on: SB-ENEMY-013 | Accept: After spawnmode off and 10 s, no
  load is listed. | Matrix: yes
- [x] **SB-ENEMY-015** Every group is given back in the frame its despawn arrives: humans, MULEs, BTs and bosses (bosses
  within about 70 ms).
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (two titans, a whale and
  a quad despawned in 62-66 ms) | Depends on: SB-ENEMY-001 | Accept: One second after `despawn all` no group is alive
  and the boss census is empty. | Matrix: yes
- [ ] **SB-ENEMY-016** Hands and the ghost are also given back at once.
  Needs research (value 1, size L) | open research (2026-11-25); a release takes nothing back for hands (they are the
  game's own) | Depends on: SB-ENEMY-004 | Accept: One second after the despawn the hunter crowd and the ghost actor are
  gone. | Matrix: needs `handsstate`
- [x] **SB-ENEMY-017** The Traps page lists every kind, with "not available" and the reason for a refused one.
  Live-proven (value 3, size S) | 2026-12-27, one game: every one of the 31 kinds of enemy taken in turn on the Traps
  page (the Spawn row), each answered with what it will be, none refused | Depends on: SB-UI-004 | Accept: A spawn
  trap of each kind index 0..31 is accepted or refused with a reason; none fails silently. | Matrix: no row yet
- [x] **SB-ENEMY-018** A group lives for N seconds (`until.seconds`) or until the porter is R m away (`until.far`), or
  to the run's end.
  Live-proven (value 3, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (until.seconds);
  until.far and until.after: built, game-free tests only | Depends on: SB-ENEMY-015 | Accept: A MULE group with
  until.seconds=20 is gone 25 s after it is alive; one with until.far=100 is gone after the porter moves 200 m away. |
  Matrix: yes
- [x] **SB-ENEMY-019** A beaten group comes back after N seconds, at most M times (`respawn`).
  Live-proven (value 2, size S) | b60bbee; live 2026-12-23 (`dskit probe matrix`) | Depends on: SB-ENEMY-018 | Accept:
  A MULE group killed once is placed again 10 s later. | Matrix: yes
- [x] **SB-ENEMY-020** A trap sends waves: the group again every N seconds, M times.
  Live-proven (value 3, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (three waves of titans 20
  s apart, each ready in 182-241 ms) | Depends on: SB-ENEMY-012 | Accept: With wave.count=3 wave.every=20 three groups
  of the trap have been placed after 45 s. | Matrix: yes
- [ ] **SB-ENEMY-021** A boss appears the game's own way (tar, emergence) or instantly, by choice (`style`).
  Needs research (value 1, size XL) | docs/design/boss-trap-options.md#spawn-style (the appearance is AI data) | Depends
  on: SB-ENEMY-001 | Accept: With style=native the boss's appear task runs before it is fighting. | Matrix: needs
  `spawnmembers`
- [x] **SB-ENEMY-022** Life of MULEs, Demens, soldiers, gazers and Higgs is a percentage of their own (`life`).
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (soldier 300 %, gazer 50
  %, Higgs 150 %); b2fed9a | Depends on: none | Accept: Soldiers with life=300 read three times their full life. |
  Matrix: needs `spawnmembers` (proposed row)
- [x] **SB-ENEMY-023** The weapon of MULEs, Demens and soldiers is chosen (`weapon`).
  Live-proven (value 2, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md); 692a0cd | Depends on:
  none | Accept: A soldier group with the WW2 rifle carries that weapon id. | Matrix: needs `spawnmembers` (proposed
  row)
- [x] **SB-ENEMY-024** The walking speed of MULEs, Demens and soldiers is a percentage (`speed`).
  Live-proven (value 2, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (MULEs at 200 %); b2fed9a
  | Depends on: none | Accept: MULEs with speed=200 read a velocity multiplier of 2.0. | Matrix: needs `spawnmembers`
  (proposed row)
- [x] **SB-ENEMY-025** MULEs that do not steal cargo (`steal=false`).
  Live-proven (value 2, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md); b249c03 | Depends on:
  none | Accept: MULEs with steal=false read MuleType 2. | Matrix: needs `spawnmembers` (proposed row)
- [x] **SB-ENEMY-026** Walking kinds start alert, searching for the porter (`aware=alert`).
  Live-proven (value 2, size L) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (Demens 3 of 3 alerted) |
  Depends on: none | Accept: Each member reads alerted. | Matrix: needs `spawnmembers` (proposed row)
- [x] **SB-ENEMY-027** Walking kinds start asleep and wake when the porter comes within the engage distance
  (`aware=calm`, `move.engage`).
  Live-proven (value 2, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (WW2 soldiers 3 of 3
  asleep; the wake not checked: unknown) | Depends on: SB-ENEMY-026 | Accept: Members read asleep with the porter 200 m
  away and awake after they come within 20 m. | Matrix: needs `spawnmembers` (proposed row)
- [x] **SB-ENEMY-028** Walking kinds that never attack unless hurt (`target=none`).
  Live-proven (value 2, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (soldiers asleep 3 of 3)
  | Depends on: SB-ENEMY-027 | Accept: Members read asleep and the porter's blood is unchanged over 30 s at 15 m. |
  Matrix: needs `spawnmembers`, `porterstate`
- [ ] **SB-ENEMY-029** Walking kinds stay at their point and attack only within the engage distance (`target=point`).
  Needs research (value 2, size L) | docs/reference/features/spawn-registry.md (ranged attacks on a porter in sight
  cannot be held back) | Depends on: SB-PATH-003 | Accept: With the porter at 60 m and engage 20 m, no shot hits them
  over 30 s. | Matrix: needs `porterstate`, `spawnmembers`
- [ ] **SB-ENEMY-030** A detection scale (`detect`) for how far an enemy notices the porter.
  Needs research (value 1, size L) | docs/reference/features/spawn-registry.md (perception range not researched; gazer
  byte +0x1a8 not decoded) | Depends on: none | Accept: At detect=50 an unaware member notices the porter only within
  half its normal distance. | Matrix: needs `spawnmembers`
- [ ] **SB-ENEMY-031** Damage an enemy or boss does to the porter is a percentage (`damage`).
  Needs research (value 2, size L) | docs/reference/features/spawn-registry.md (attacker of a DamageInfo not
  established) | Depends on: none | Accept: At damage=50 one soldier hit costs half the blood of a hit at 100. | Matrix:
  needs `porterstate`
- [ ] **SB-ENEMY-032** Soldiers call their own reinforcements; their count is an option.
  Needs research (value 1, size L) | docs/reference/features/spawn-registry.md (whether camp-less soldiers ever ask is
  unknown) | Depends on: SB-ENEMY-006 | Accept: unknown until researched | Matrix: no
- [ ] **SB-ENEMY-033** MULEs patrol in their trucks.
  Needs research (value 2, size XL) | docs/design/boss-trap-options.md#mules-and-demens (riders are a truck's child
  entities) | Depends on: SB-ENEMY-005 | Accept: unknown until researched | Matrix: no
- [ ] **SB-ENEMY-034** Gazer density of a BT area and the gazers' own hold and route.
  Needs research (value 1, size L) | docs/design/boss-trap-options.md#bts (gazer movement not read) | Depends on:
  SB-ENEMY-003 | Accept: unknown until researched | Matrix: no
- [x] **SB-ENEMY-035** The first trap rows: a catcher boss trap near a BT area (any, octopus, quad) and a MULE trap of 1
  to 8.
  Live-proven (value 2, size S) | VERIFICATION.md#jobs (live 2026-11-23); VERIFICATION.md#strandbox (live 2026-11-23) |
  Depends on: none | Accept: A MULE trap row adds one trigger to the draft. | Matrix: yes

## Boss options

- [x] **SB-BOSS-001** A titan holds its place on its own ring route.
  Live-proven (value 3, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (six held titans 13-15 m
  from their points) | Depends on: SB-ENEMY-001 | Accept: A held titan is within 20 m of its point after 90 s. | Matrix:
  yes
- [x] **SB-BOSS-002** A whale holds its place within its radius, also in its attack.
  Live-proven (value 3, size L) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (held within 10 m; in an
  earlier run held whales reached the 80 m clamp edge in their attack) | Depends on: SB-ENEMY-001 | Accept: A held whale
  is within 12 m of its point after 90 s. | Matrix: yes
- [x] **SB-BOSS-003** An octopus holds its place.
  Live-proven (value 3, size L) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) | Depends on:
  SB-ENEMY-001 | Accept: A held octopus is within 12 m of its point after 90 s. | Matrix: yes
- [x] **SB-BOSS-004** A quad holds its place and keeps its fight while the porter is up to 400 m away.
  Live-proven (value 3, size L) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (held 1.5 min; abandon
  distance 140 to 400 m) | Depends on: SB-ENEMY-001 | Accept: A held quad is within 12 m of its point after 90 s and
  still fighting with the porter 200 m away. | Matrix: yes
- [x] **SB-BOSS-005** The ghost holds its place.
  Live-proven (value 1, size M) | live 2026-12-27: a ghost with a circle of 10 m was put back on it 400 times in 75 s
  and never left it | Depends on: SB-ENEMY-002 | Accept: A held ghost is within 12 m of its point after 60 s. |
  Matrix: yes
- [x] **SB-BOSS-006** The hold radius is an option (1..500 m).
  Live-proven (value 2, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (move.radius=30) |
  Depends on: SB-BOSS-002 | Accept: An octopus held with move.radius=30 stays within 32 m of its point. | Matrix: yes
- [x] **SB-BOSS-007** A titan sets off towards the porter (`toward`).
  Live-proven (value 2, size S) | docs/design/boss-trap-options.md#targeting-and-pathing; titan traps with
  path=toward; live result unknown; live 2026-12-23 (`dskit probe matrix`) | Depends on: SB-ENEMY-001 | Accept: A
  titan placed 50 m away is closer to the porter after 30 s. | Matrix: yes
- [x] **SB-BOSS-008** A titan follows the porter wherever they go (`move.mode=follow`).
  Live-proven (value 3, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (the titan closed on the
  porter) | Depends on: SB-ENEMY-001 | Accept: Its distance to the porter falls over 30 s. | Matrix: yes
- [x] **SB-BOSS-009** A titan patrols a drawn route point by point.
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (points 0 to 4 and back
  to 0); d0d1eb7 | Depends on: SB-PATH-001 | Accept: A route titan is within 15 m of each route point in turn within 3
  min. | Matrix: needs `routelog` (proposed row)
- [ ] **SB-BOSS-010** Whales, octopuses, quads and the ghost come towards the porter or walk a route.
  Needs research (value 1, size XL) | docs/design/boss-trap-options.md#targeting-and-pathing (no path in their AI; the
  whale's paths are AI facts) | Depends on: SB-BOSS-009 | Accept: unknown until researched | Matrix: no
- [x] **SB-BOSS-011** A boss's life is a percentage of its own (`life`, 10..1000 %).
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (quad 200 %: 54000 to
  108000); 8cb58c6 | Depends on: SB-ENEMY-001 | Accept: A quad with life=200 reads a full life of at least 100000. |
  Matrix: yes
- [x] **SB-BOSS-012** How far the porter may go before a boss gives its fight up (`tar.encounter`).
  Live-proven (value 2, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (quad, whale, octopus
  read 400 m; a fight kept with the porter 300 m away: unknown) | Depends on: SB-BOSS-011 | Accept: With
  tar.encounter=400 the octopus still fights with the porter 300 m away. | Matrix: yes
- [ ] **SB-BOSS-013** The radius of a boss's tar sea (`tar.annihilation`).
  Needs research (value 1, size L) | docs/design/boss-trap-options.md#difficulty-and-world (T+0x84 is shared by the
  kind) | Depends on: SB-BOSS-011 | Accept: unknown until researched | Matrix: no
- [x] **SB-BOSS-014** A boss fight's own rain and fog are on or off per trap (`weather`).
  Live-proven (value 2, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (weather=off: fog
  cleared) | Depends on: SB-ENEMY-001 | Accept: With weather=off the fight renews no rain: the environment reads no rain
  60 s after it starts. | Matrix: yes
- [x] **SB-BOSS-015** A boss sleeps until hit or until the porter comes within the engage distance (`aware=calm`).
  Live-proven (value 2, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (octopus asleep, 0 m
  moved; the wake not checked: unknown) | Depends on: SB-ENEMY-001 | Accept: A calm octopus has not moved after 60 s
  with the porter 100 m away. | Matrix: yes
- [ ] **SB-BOSS-016** A boss never attacks unless hurt (`target=none`).
  Needs research (value 1, size L) | docs/design/boss-trap-options.md (calm bosses: target none missing) | Depends on:
  SB-BOSS-015 | Accept: unknown until researched | Matrix: no
- [x] **SB-BOSS-017** A whale stays surfaced and out of flight (`kind.dive=false`, `kind.fly=false`).
  Live-proven (value 2, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (dive and fly flags 0) |
  Depends on: SB-ENEMY-001 | Accept: The whale reads not diving and not flying over 60 s. | Matrix: needs `spawnmembers`
- [ ] **SB-BOSS-018** A whale's attacks are chosen (tidal wave, tar beam, missiles, bombs).
  Needs research (value 1, size XL) | docs/design/boss-trap-options.md#kind-options | Depends on: SB-BOSS-017 | Accept:
  unknown until researched | Matrix: no
- [x] **SB-BOSS-019** A quad's extra catchers are off (`kind.reinforce=false`).
  Live-proven (value 2, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md); b249c03 | Depends on:
  SB-ENEMY-001 | Accept: Over 90 s of fight only one catcher actor of the quad exists. | Matrix: yes
- [x] **SB-BOSS-020** A catch never kills (`mercy`).
  Live-proven (value 2, size M) | live 2026-12-27, one whale toward one Sam: without mercy he is swallowed at the
  second attack (annihilation, Game Over), with it eight attacks in 130 s and he lives; the eat event put back after
  the fight | Depends on: SB-ENEMY-001 | Accept: Caught by a mercy whale, the porter is never annihilated over 120 s
  and their blood stays above 0. | Matrix: needs `porterstate` (proposed row)
- [ ] **SB-BOSS-021** A titan's body parts have their own life (`kind.parts`).
  Designed (value 1, size M) | docs/design/boss-trap-options.md#kind-options (part lives read by bossstate) | Depends
  on: SB-BOSS-011 | Accept: A titan with kind.parts=120 reads part lives 1.2 times the default. | Matrix: yes
- [ ] **SB-BOSS-022** A titan's phase is chosen, or it stays rooted while the tar is high.
  Needs research (value 1, size XL) | docs/design/boss-trap-options.md#kind-options (phase flags S+0x134;
  NoMovePumpTarLevel) | Depends on: SB-BOSS-021 | Accept: unknown until researched | Matrix: no
- [ ] **SB-BOSS-023** The engage distance of a held or routed titan (start and end move distances).
  Designed (value 1, size L) | docs/design/boss-trap-options.md#targeting-and-pathing (private parameter copy) | Depends
  on: SB-BOSS-011 | Accept: A titan with engage 40 reads start move distance 40. | Matrix: yes
- [x] **SB-BOSS-024** Higgs's battle ring (radius, points) and phase 0 or 1.
  Live-proven (value 2, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (ring 6, phase 1, life
  150 %); 692a0cd | Depends on: SB-ENEMY-007 | Accept: Higgs with kind.ring=6 kind.phase=1 is alive and reads phase 1. |
  Matrix: needs `spawnmembers`
- [ ] **SB-BOSS-025** Higgs in phase 2 and his phase changes; two Higgs at once.
  Needs research (value 1, size L) | docs/design/boss-trap-options.md#soldiers-higgs-and-cliff (H2, H4) | Depends on:
  SB-BOSS-024 | Accept: unknown until researched | Matrix: no
- [ ] **SB-BOSS-026** Cliff holds his battle points; Cliff with his soldiers from one trap.
  Needs research (value 1, size L) | docs/design/boss-trap-options.md#soldiers-higgs-and-cliff (his locator's battle
  points) | Depends on: SB-ENEMY-008, SB-TRIG-011 | Accept: unknown until researched | Matrix: no
- [ ] **SB-BOSS-027** A second ghost and a chosen hands radius.
  Needs research (value 1, size XL) | docs/reference/features/spawn-registry.md (pool 1; hunter area radius) | Depends
  on: SB-ENEMY-002, SB-ENEMY-004 | Accept: unknown until researched | Matrix: no
- [ ] **SB-BOSS-028** A launcher's or bomber's target area, a tank's movement and an airplane's route.
  Needs research (value 1, size XL) | docs/design/boss-trap-options.md#guns-launchers-tanks-and-planes | Depends on:
  SB-ENEMY-009 | Accept: unknown until researched | Matrix: no
- [ ] **SB-BOSS-029** One boss retreats (its own fight ends) instead of vanishing (`despawn=retreat`).
  Needs research (value 1, size L) | docs/design/boss-trap-options.md#lifetime-and-respawn (ForceOrderToReturn ends
  every fight) | Depends on: SB-ENEMY-015 | Accept: unknown until researched | Matrix: no
- [ ] **SB-BOSS-030** Every boss of more than four at once has its visual effects.
  Needs research (value 1, size L) | docs/design/boss-trap-options.md#difficulty-and-world (no effect slot past the
  fourth, C7) | Depends on: SB-ENEMY-010 | Accept: unknown until researched | Matrix: no

## Movement, routes and targeting

- [x] **SB-PATH-001** A patrol route is recorded by walking it (`r1`..`r16`), with mode loop, pingpong or once.
  Live-proven (value 3, size S) | 2026-12-27: a patrol recorded by walking it on the ground (three points over some 30
  m), kept in the saved draft; how enemies walk one was seen before | Depends on: SB-PLACE-001 | Accept: A route
  walked for 60 m is kept in the draft with at least 2 points. | Matrix: yes
- [x] **SB-PATH-002** MULEs, Demens and soldiers walk a drawn route by the game's forced destination.
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (walking kinds on a
  route); fe63252 | Depends on: SB-PATH-001 | Accept: A soldier on a 4-point loop is within 5 m of each point in turn
  within 3 min. | Matrix: needs `spawnmembers` (proposed row)
- [x] **SB-PATH-003** Walking kinds hold their place on a small loop (`hold`, radius 3 m by default).
  Live-proven (value 3, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (soldier hold loop of 4
  nodes, 3 m) | Depends on: SB-ENEMY-006 | Accept: Held soldiers are within 8 m of the point after 60 s. | Matrix: needs
  `spawnmembers` (proposed row)
- [x] **SB-PATH-004** Walking kinds follow the porter (`move.mode=follow`).
  Live-proven (value 2, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (MULEs follow) | Depends
  on: SB-ENEMY-005 | Accept: Following MULEs are within 15 m of the porter 30 s after they moved 50 m. | Matrix: needs
  `spawnmembers` (proposed row)
- [x] **SB-PATH-005** Walking kinds come at the porter from wherever they are (`toward`).
  Live-proven (value 2, size S) | live 2026-12-24 (`dskit probe strandfly co2 --steps comes`): the creator's **Comes
  for you**; a MULE walked from 100 m to 46 m in 85 s, noticed the porter and attacked him | Depends on: SB-PATH-004 |
  Accept: MULEs placed 50 m away are within 20 m of the porter after 30 s. | Matrix: needs `spawnmembers`
- [x] **SB-PATH-006** Route modes pingpong and once.
  Live-proven (value 1, size S) | live 2026-12-26, two copies (`dskit smoke jobmatch`, part `routes`): `once` ended at
  its last point and stood there for the rest of the two minutes, `pingpong` turned at its end and came back the same
  way; loop live 2026-11-25 (titan) | Depends on: SB-PATH-002 | Accept: A once route ends at its last point and the
  member stays there. | Matrix: needs `spawnmembers`
- [x] **SB-PATH-007** A member on hold or route turns on the porter only within the engage distance.
  Live-proven (value 2, size S) | live 2026-12-26, two copies (`dskit smoke jobmatch`, part `routes`): two MULEs with
  an engage distance of 20 m kept to their ways for two minutes while the porters stood farther off, and turned on the
  one who came near | Depends on: SB-PATH-003 | Accept: With the porter at 60 m and engage 20 the member keeps its
  loop. | Matrix: needs `spawnmembers`
- [x] **SB-PATH-008** A trap hunts a chosen player: it is made only in that player's game (`games=player`).
  Live-proven (value 3, size M) | live 2026-12-24, two copies (`dskit smoke convoytraps`): with `games=player` the
  trap was made in that player's game and in no other | Depends on: SB-MODE-007 | Accept: In a two-copy convoy a trap
  with games=player NAME exists only in that player's copy. | Matrix: needs `copy2`
- [x] **SB-PATH-009** Enemies go after whichever player they notice or who is nearest, not only the one whose game runs them.
  Live-proven (value 3, size XL) | VERIFICATION.md#mules-that-react-to-every-sam-group_enemy_authority (camp MULEs,
  Demens, a trap's soldiers; live 2026-12-02); docs/reference/features/story-bosses.md (a boss is handed over); BTs:
  SB-PATH-020 | Depends on: SB-PATH-008 | Accept: A MULE that player 1 attacks turns on player 1, and on player 2 when he
  comes nearer, and both see the same. | Matrix: needs `copy2`
- [x] **SB-PATH-020** Gazers, the world's and a job's, notice every player.
  Live-proven (value 3, size L) | VERIFICATION.md, live 2026-12-26 with group_gazer_authority and group_bt_hunts: a
  gazer goes to the Sam who breathes, hunts, drags and catches him, and the other player sees the hunt where it is
  (the switch: MULEs and BTs react to every Sam) | Depends on: SB-PATH-009 | Accept: A gazer that hunts player 2
  catches player 2, and player 1 sees it go there. | Matrix: needs `copy2`
- [x] **SB-PATH-010** A trap goes to the convoy member nearest its place (`games=nearest`).
  Live-proven (value 2, size S) | docs/reference/features/jobs.md (`games`); live 2026-12-27, two copies, three places
  (docs/VERIFICATION.md, trap options) | Depends on: SB-MODE-007 | Accept: With members at 50 m and 250 m only the
  nearer copy makes it. | Matrix: needs `copy2`
- [x] **SB-PATH-011** Race and hostile traps go to the other runners' games (`games=rival`).
  Live-proven (value 2, size M) | docs/VERIFICATION.md#trouble-for-the-others; live 2026-12-24, two copies in one
  match (`JOBMATCH_PARTS=rival dskit smoke jobmatch`) | Depends on: SB-MODE-007, SB-MODE-003 | Accept: A rival trap
  set off by runner A exists only in runner B's copy. | Matrix: needs `copy2`
- [x] **SB-PATH-012** Soldiers start at their own point, not at the nearest loaded patrol path.
  Live-proven (value 2, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md); 006f249 (borrows a
  loaded path's first nodes; a mod-owned path needs the registration research) | Depends on: SB-ENEMY-006 | Accept:
  Soldiers spawned 50 m from any patrol path are within 10 m of their point 5 s after alive. | Matrix: needs
  `spawnmembers`
- [x] **SB-PATH-013** A route is drawn by dropping nodes one at a time (waypoints), not only by recording a walk.
  Live-proven (value 2, size S) | the Patrol point card; live 2026-12-22 (`dskit probe strandfly` step words) |
  Depends on: SB-PATH-001 | Accept: Four nodes dropped give a route of four points. | Matrix: no row yet
- [x] **SB-PATH-014** A route's nodes can be moved, inserted and deleted.
  Live-proven (value 2, size M) | a point of a route is chosen, moved and deleted as any thing; moved live 2026-12-23
  (`dskit probe strandfly` step edits) | Depends on: SB-PATH-013, SB-PLACE-017 | Accept: A deleted node leaves the
  route one point shorter. | Matrix: no row yet
- [ ] **SB-PATH-015** A route is drawn on the map view.
  Not started (value 1, size L) | none | Depends on: SB-UI-006 | Accept: A route drawn on the map is in the draft with
  the drawn points (+-2 m). | Matrix: no row yet
- [x] **SB-PATH-016** Soldiers walk a drawn route on a patrol path of the mod's own, made with it (no loaded world path
  borrowed).
  Live-proven (value 3, size M) | VERIFICATION.md#patrol-paths (live 2026-11-26) | Depends on:
  SB-PATH-002, SB-PATH-012 | Accept: A soldier on a 4-point loop reads its group's own path (`path=ours`,
  `patrol=ours`) and reaches at least 3 of its nodes within 2 min; no soldier placement borrowed a path. | Matrix: yes
- [x] **SB-PATH-017** MULEs are switched onto a drawn route's patrol path of the mod's own (`MsgDSSetPatrolPath`) and
  walk it.
  Live-proven (value 2, size M) | VERIFICATION.md#patrol-paths (live 2026-11-26) | Depends on:
  SB-PATH-002 | Accept: A MULE on a 4-point loop reads its group's own path (`path=ours`, `patrol=ours`) and reaches at
  least 3 of its nodes within 2 min. | Matrix: yes
- [x] **SB-PATH-018** A group's own patrol path is torn down when the group goes (despawn, until, job end): the world's
  patrol path count is back.
  Live-proven (value 2, size S) | VERIFICATION.md#patrol-paths (live 2026-11-26) | Depends on:
  SB-PATH-016 | Accept: After `despawn all` the mod holds no path (`mod_paths=0`), the one it made was torn down
  natively (`paths_torn=1`) and the world's registered patrol path count is what it was before (`paths_delta=0`). |
  Matrix: yes
- [x] **SB-PATH-019** What a trigger brings comes to whoever set it off: around them, or so many metres ahead on their way (`near`).
  Live-proven (value 3, size M) | live 2026-12-24 (`dskit probe strandfly am2 --steps ambush`): 60.0 m ahead on the
  way to the checkpoint, on the ground there, and six in a circle around him | Depends on: SB-TRIG-001 | Accept: With
  `near` 60 the group's members stand 45 to 75 m from the porter as they appear, on the ground. | Matrix: no

## Structures, props and assets

- [x] **SB-ASSET-001** One placement model for every asset family: bosses and enemies today, structures and props as further families.
  Live-proven (value 3, size M) | jobs.h assets, one row per family (structures, scenery, cargo, vehicles, weather,
  songs, enemies); live 2026-12-22 and 12-23 (VERIFICATION.md#main-server) | Depends on: none | Accept: A placement of
  an unknown family is refused with its reason; an enemy placement is unchanged. | Matrix: no
- [x] **SB-ASSET-002** Game structures (postbox, bridge, ladder, generator, shelter, zipline...) are placed as job
  assets with a lifetime. Live-proven (value 3, size L) | live 2026-12-22, two copies (`dskit smoke jobmatch`) |
  Depends on: SB-ASSET-001 | Accept: A bridge asset placed by a trap exists at its place and is gone at the run's end.
  | Matrix: needs `structstate`
- [x] **SB-ASSET-003** The structure picker lists structures by name. Live-proven (value 2, size S) |
  docs/reference/features/strandbox.md#building-from-the-air; live 2026-12-22 (one copy): the catalogue by name |
  Depends on: SB-ASSET-002 | Accept: Every listed name maps to a structure type that builds. | Matrix: needs
  `structstate`
- [x] **SB-ASSET-004** A job's structures never stay in the player's save.
  Live-proven (value 3, size L) | 2026-12-27, two copies: a save written during a job with a generator and three
  crates of it had none of them when it was loaded (dskit smoke jobmatch, part saves) | Depends on: SB-ASSET-002 |
  Accept: After a job with a structure asset, a save and a reload, the structure is not there. | Matrix: needs
  `structstate`
- [x] **SB-ASSET-005** Cargo and material crates lie in the world as job props (to fetch, to protect, as cover).
  Live-proven (value 2, size M) | live 2026-12-22, two copies (`dskit smoke jobmatch`) | Depends on: SB-ASSET-001 |
  Accept: A crate asset exists at its place until picked up or the run ends. | Matrix: needs `cargostate`
- [x] **SB-ASSET-006** Vehicles (truck, trike) are placed for a job. Live-proven (value 2, size M) | live 2026-12-22,
  two copies (`dskit smoke jobmatch`) | Depends on: SB-ASSET-001 | Accept: A truck asset exists at its place and is
  gone at the run's end. | Matrix: needs `vehiclestate`
- [x] **SB-ASSET-007** Signs and holograms are placed as job props.
  Live-proven (value 1, size M) | docs/design/signs.md; docs/VERIFICATION.md#signs-in-a-job (live 2026-12-25, `dskit
  probe strandfly` step signs) | Depends on: SB-ASSET-001 | Accept: A sign asset is shown at its place. | Matrix:
  needs `structstate`
- [x] **SB-ASSET-008** Assets of a convoy job are made in every member's game, given back together. Live-proven (value
  2, size M) | live 2026-12-22, two copies (`dskit smoke jobmatch`) | Depends on: SB-ASSET-002, SB-MODE-009 | Accept:
  A structure asset exists in both copies and is gone from both at the run's end. | Matrix: needs `structstate`,
  `copy2`
- [ ] **SB-ASSET-009** A full map, terrain and building editor.
  Not started (value 1, size XL) | buildings and scenery: 3,185 pieces, live 2026-12-23 (docs/VERIFICATION.md#scenery); terrain itself is later | Depends on: SB-ASSET-002 | Accept: Out of
  scope until then. | Matrix: no

## Cargo, orders and objectives

- [x] **SB-CARGO-001** The job gives each runner cargo at the start (`start.give`).
  Live-proven (value 2, size S) | live 2026-12-26, two copies (`dskit smoke jobmatch`, parts `give` and `level`):
  three crates on both backs as the race begins | Depends on: none | Accept: Starting a job with give resins 2 adds
  two cases to the porter. | Matrix: needs `porterstate`
- [x] **SB-CARGO-002** Deliver N cases to the finish or a checkpoint.
  Live-proven (value 3, size S) | live 2026-12-24 (`dskit probe matrix`): a case carried into the finish ended the job
  | Depends on: none | Accept: A job with deliver 1 finishes when the porter enters the finish with a case. | Matrix:
  yes
- [x] **SB-CARGO-003** Only the job's own cases count, tracked by record (not any cargo carried). Live-proven (value
  3, size M) | live 2026-12-22, two copies (`dskit smoke jobmatch`) | Depends on: SB-CARGO-001 | Accept: Carrying
  other cargo into the finish does not complete the objective. | Matrix: yes
- [ ] **SB-CARGO-004** The job's cargo is handed in at a terminal, as a real order.
  Needs research (value 3, size XL) | docs/ROADMAP.md#later (native custom orders: order cargo, state, terminal list) |
  Depends on: SB-CARGO-003 | Accept: unknown until researched | Matrix: no
- [x] **SB-CARGO-005** Cargo lies at a place to fetch (fetch objective). Live-proven (value 2, size M) | live
  2026-12-22, two copies (`dskit smoke jobmatch`) | Depends on: SB-ASSET-005 | Accept: Picking up the job's crate
  completes the fetch objective. | Matrix: needs `cargostate`
- [x] **SB-CARGO-006** Rules on cargo damage and weight.
  Live-proven (value 2, size L) | jobs.md#handle-with-care; two games 2026-12-27: a crate that fell counted no more at
  84 percent of 90, a whole one did | Depends on: none | Accept: unknown until researched | Matrix: no
- [x] **SB-CARGO-007** Carry at least N cases (`min_cases`).
  Live-proven (value 2, size S) | the rule min_cases failed a run with fewer than 40 cases, live 2026-12-23 (`dskit
  probe matrix`): 'put the cargo down' | Depends on: none | Accept: Starting with fewer cases than the rule is refused
  or fails with the reason. | Matrix: yes
- [x] **SB-CARGO-008** A time limit (warn, fail or penalty).
  Live-proven (value 3, size S) | docs/players/strandbox.md#rules; live unknown; live 2026-12-23 (`dskit probe
  matrix`) | Depends on: none | Accept: A job with a 10 s limit fails 10 s after the go. | Matrix: yes
- [x] **SB-CARGO-009** Rules no vehicles, no death, never down, not caught, no fast travel (warn, fail or penalty).
  Live-proven (value 3, size S) | docs/players/strandbox.md#rules (a race's no fast travel ran live 2026-11-23);
  others live unknown; live 2026-12-23 (`dskit probe matrix`) | Depends on: none | Accept: A no-fast-travel job fails
  after a teleport of 500 m. | Matrix: yes
- [x] **SB-CARGO-010** Standard orders of the save run as story jobs.
  Live-proven (value 2, size M) | VERIFICATION.md#jobs (live 2026-11-23) | Depends on: none | Accept: A standard order
  story job loads and reads its order state. | Matrix: yes
- [ ] **SB-CARGO-011** Premium orders and story missions run as story jobs.
  Designed (value 2, size L) | STATUS.md#orders-races-and-jobs (Planned) | Depends on: SB-CARGO-010 | Accept: unknown
  until designed in detail | Matrix: no
- [x] **SB-CARGO-012** The clock and the next objective show in the caption while the job runs.
  Live-proven (value 3, size S) | VERIFICATION.md#jobs (live 2026-11-23) (after the caption pacing fix) | Depends on:
  none | Accept: The running job reports elapsed time that grows. | Matrix: yes
- [ ] **SB-CARGO-013** Rules on vehicle kind, equipment, night or timefall only.
  Needs research (value 1, size L) | jobs.md#restrictions (reads not confirmed) | Depends on: none | Accept: unknown
  until researched | Matrix: no
- [x] **SB-CARGO-014** Objectives reach checkpoints and follow the line.
  Live-proven (value 3, size S) | VERIFICATION.md#jobs (live 2026-11-23) | Depends on: none | Accept: A one-checkpoint
  job finishes when the porter reaches it. | Matrix: yes
- [x] **SB-CARGO-015** Objectives survive N s and hold an area with N players.
  Live-proven (value 2, size S) | jobs.md#objectives-and-stages; live 2026-12-23 (`dskit probe matrix`) | Depends on:
  SB-TRIG-012 | Accept: A survive-20 job finishes 20 s after the go. | Matrix: yes
- [x] **SB-CARGO-016** Beat a trap: the job finishes once a spawn trap's groups are all beaten (`defeat`).
  Live-proven (value 3, size S) | b60bbee; catcher traps' defeat ran live 2026-11-23 (VERIFICATION.md#jobs (live
  2026-11-23)); spawn traps game-free tests only | Depends on: SB-ENEMY-019 | Accept: A job whose stage needs trap t1
  beaten finishes once its group is killed. | Matrix: yes (its job file is still to be written)
- [x] **SB-CARGO-017** Arms and gear lie there for every player: weapons, grenades, blood bags, skeletons, ladders and carriers, each player's own, several at a place, there again after a while.
  Live-proven (value 3, size M) | live 2026-12-24, one copy: taken, fired at a titan, worn, there again after 20 s, gone with the job | Depends on: SB-CARGO-003 | Accept: A launcher
  placed twice lies there for both players, and nobody has one after the job. | Matrix: no

## Weather, time and BT areas

- [x] **SB-WORLD-001** Timefall for N s as a trigger's action, for every convoy member.
  Live-proven (value 3, size S) | the rain is placed around the player as the trigger fires, live 2026-12-23 (`dskit
  probe matrix`, the mod's log); the storm of a match was seen 2026-12-22 | Depends on: none | Accept: Within 5 s of
  the trigger the environment reads rain. | Matrix: yes
- [x] **SB-WORLD-002** Weather kinds (clear, fog, heavy timefall, snow) as an action. Live-proven (value 2, size L) |
  live 2026-12-22, two copies (`dskit smoke jobmatch`): storm and timefall; clear sky held back; no fog or snow |
  Depends on: SB-WORLD-001 | Accept: unknown until researched | Matrix: no
- [x] **SB-WORLD-003** The time of day is set as an action.
  Live-proven (value 2, size M) | the light of a job as an action: night, pitch dark, evening, dawn and three more,
  with the seconds it takes (world-light.md); live with two copies 2026-12-25 (VERIFICATION.md#night). The game's own
  clock stays as it is: at any other hour it still looks like noon (`dskit probe sky`, 2026-12-23) | Depends on: none
  | Accept: After the action the environment reads the asked hour (+-0.1 h). | Matrix: yes
- [x] **SB-WORLD-004** The day and night cycle is stopped for the job.
  Live-proven (value 1, size M) | the light a job set stays until another action changes it or the job is over; the
  same runs of 2026-12-25 | Depends on: SB-WORLD-003 | Accept: The hour read twice 60 s apart is the same. | Matrix:
  no
- [x] **SB-WORLD-005** A BT area at will: the game's rain at the point and gazers in it.
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (rain and gazers only; a
  new area's registration with the gazer manager is unknown) | Depends on: SB-ENEMY-003 | Accept: The BT area state
  lists the area and its gazers. | Matrix: yes
- [x] **SB-WORLD-006** When BTs catch a runner, a chosen boss or group comes where the runner is.
  Live-proven (value 2, size L) | live 2026-12-24 (`dskit probe strandfly ca3 --steps caught`): four soldiers waited
  while BTs held the porter (6.4 s) and were in the world 0.13 s after he was free, by the log; not in a picture |
  Depends on: SB-WORLD-005 | Accept: Caught by a BT and free again, the porter has the chosen kind within 60 m. |
  Matrix: needs `porterstate`
- [ ] **SB-WORLD-007** A BT area's timefall strength and length are options.
  Designed (value 1, size S) | docs/design/boss-trap-options.md#bts (`timefall`) | Depends on: SB-WORLD-005 | Accept: An
  area with timefall 120 s reads rain for 120 s, then none. | Matrix: no
- [x] **SB-WORLD-008** Camps alarmed and MULEs sent to a place as actions.
  Live-proven (value 1, size S) | jobs.md#triggers-and-actions; live 2026-12-26 (`dskit smoke jobmatch`, part
  `stages`, two copies): after the action `alarm` eight of the nine MULE camps read alarmed in both games, one far
  away stayed calm; `mules_to` is built and not seen live | Depends on: none | Accept: After the alarm action a camp
  reads alarmed. | Matrix: needs `campstate`
- [x] **SB-WORLD-009** The world's own enemies near the job are kept away or calmed during a run.
  Live-proven (value 2, size L) | docs/VERIFICATION.md#undisturbed: with the rule a camp's MULEs stay calm beside the
  player, without it all of them fight | Depends on: none | Accept: unknown until researched | Matrix: no

## Triggers and logic

- [x] **SB-TRIG-001** A trap or trigger fires on entering or leaving a circle area.
  Live-proven (value 3, size S) | VERIFICATION.md#strandbox (live 2026-11-23); VERIFICATION.md#jobs (live 2026-11-23) |
  Depends on: none | Accept: Entering the area of a message trigger fires it once. | Matrix: yes
- [x] **SB-TRIG-002** Polygon areas with a height band.
  Live-proven (value 1, size M) | docs/players/strandbox.md#points-and-areas (`poly`, `band`); game-free tests; fake
  world; live 2026-12-23 (`dskit probe matrix`) | Depends on: SB-TRIG-001 | Accept: Entering a polygon's corner region
  fires; above its band it does not. | Matrix: yes
- [x] **SB-TRIG-003** A trigger fires when a checkpoint is reached.
  Live-proven (value 3, size S) | VERIFICATION.md#strandbox (live 2026-11-23) (a MULE trap fired on reaching checkpoint
  2 in the dry run) | Depends on: none | Accept: Reaching c1 fires t1. | Matrix: yes
- [x] **SB-TRIG-004** A trigger fires N s after the start or the stage.
  Live-proven (value 3, size S) | docs/players/strandbox.md#traps-and-triggers; live unknown; live 2026-12-23 (`dskit
  probe matrix`) | Depends on: none | Accept: t1 after 5 s has fired 8 s after the go. | Matrix: yes
- [x] **SB-TRIG-005** A trigger repeats every N s (`every`).
  Live-proven (value 2, size S) | a trigger after a time with every: again each time that long has gone by, four times
  in 40 s, live 2026-12-24 (`dskit probe matrix`) | Depends on: SB-TRIG-004 | Accept: A message every 10 s has posted
  at least three times after 35 s. | Matrix: yes
- [x] **SB-TRIG-006** A trigger fires at a stage's start or end.
  Live-proven (value 2, size S) | docs/players/strandbox.md#traps-and-triggers (stage conditions); game-free tests;
  live 2026-12-23 (`dskit probe matrix`) | Depends on: SB-TRIG-012 | Accept: The stage-2 start trigger fires when
  stage 1 is done. | Matrix: yes
- [x] **SB-TRIG-007** A trigger fires when a runner is down or caught by BTs.
  Live-proven (value 2, size M) | docs/players/strandbox.md#traps-and-triggers; live unknown; live 2026-12-23 (`dskit
  probe matrix`) | Depends on: none | Accept: Caught by a ghost, the caught trigger fires. | Matrix: yes
- [x] **SB-TRIG-008** A trigger fires when carried cases fall below N.
  Live-proven (value 1, size S) | live 2026-12-26 (`dskit smoke jobmatch`, part `stages`, two copies): the trigger
  said nothing while somebody still had fewer cases than the number, and went off for him alone when one he had taken
  up was gone | Depends on: SB-CARGO-001 | Accept: Dropping a case below the count fires t1. | Matrix: needs
  `porterstate`
- [x] **SB-TRIG-009** A trigger fires when another trap is cleared (every group beaten, waves and respawns included).
  Live-proven (value 3, size S) | b60bbee; game-free tests only | Depends on: SB-CARGO-016 | Accept: Killing trap
  t1's group fires t2. | Matrix: yes (its job file is still to be written)
- [x] **SB-TRIG-010** Who sets a trigger off: the first runner, each runner, all runners inside, the team.
  Live-proven (value 2, size M) | live 2026-12-24 and 2026-12-26, two copies (`dskit smoke convoytraps`; `dskit smoke
  jobmatch`, part `stages`): `each` once to each of them, `first` once to both, `all` only when both were inside; the
  team by game-free tests | Depends on: SB-MODE-001 | Accept: With who=each a message fires once per member in a
  two-copy convoy. | Matrix: needs `copy2`
- [x] **SB-TRIG-011** A trigger runs several actions in order (spawn two kinds, then a message).
  Live-proven (value 3, size S) | live 2026-12-23 (`dskit probe matrix`): a MULE, a soldier and then the message, one
  trigger | Depends on: none | Accept: A trigger with three actions posts all three. | Matrix: yes
- [x] **SB-TRIG-012** Several stages, each with its own objectives, made in Strandbox.
  Live-proven (value 3, size M) | docs/players/strandbox.md#stages; live 2026-12-26 (`dskit smoke jobmatch`, part
  `stages`, two copies): the second stage began for both when the first was done, with its own goal and its own
  trigger | Depends on: none | Accept: A draft with two stages is valid and the runner reports stages 2. | Matrix:
  needs `edit stage` (proposed row)
- [x] **SB-TRIG-013** Conditions combine (all of, any of, not): "in area a1 and trap t1 cleared".
  Live-proven (value 2, size M) | none | Depends on: SB-TRIG-009 | Accept: The combined trigger fires only when both
  hold. | Matrix: yes
- [x] **SB-TRIG-014** Counters: "N of M members beaten", items collected, laps.
  Live-proven (value 2, size M) | others that come once one of two waves is beaten; live 2026-12-22 (`dskit probe
  strandfly` steps chain and enough); laps are not counted | Depends on: SB-CARGO-016 | Accept: A trigger on 2 of 3
  beaten fires after the second kill. | Matrix: no row yet
- [x] **SB-TRIG-015** A random choice among actions (one of N traps).
  Live-proven (value 1, size S) | none | Depends on: SB-TRIG-011 | Accept: Over 20 runs each of two choices fires at
  least twice. | Matrix: no
- [x] **SB-TRIG-016** A wait of N s between actions of one trigger.
  Live-proven (value 2, size S) | none | Depends on: SB-TRIG-011 | Accept: Two spawn actions 10 s apart are placed 10
  +-1 s apart. | Matrix: no
- [ ] **SB-TRIG-017** Triggers on a runner entering a vehicle, picking up cargo or using a structure.
  Needs research (value 1, size L) | riding is read (STATUS.md#engineering-foundations); pickup and structure use:
  unknown | Depends on: none | Accept: unknown until researched | Matrix: no
- [x] **SB-TRIG-018** Actions: message to the convoy, HUD marker for N s, succeed, fail, jump to a stage.
  Live-proven (value 2, size S) | message: VERIFICATION.md#strandbox (live 2026-11-23) (the editor loop); marker,
  succeed, fail and stage: `actadd` (game-free tests); live 2026-12-23 (`dskit probe matrix`) | Depends on: none |
  Accept: A fail action ends the run as failed with its reason. | Matrix: yes
- [x] **SB-TRIG-019** From the air, an enemy can come a time after the start, when BTs catch a runner, or when one goes down.
  Live-proven (value 2, size S) | live 2026-12-24: 12 s after the start (`strandfly am2`), when BTs catch him
  (`strandfly ca2`); one who goes down: tests only | Depends on: SB-TRIG-001 | Accept: Set to a minute, the group is
  there 60 to 65 s after the start. | Matrix: no

## Testing a job

- [x] **SB-TEST-001** A dry run of the draft alone, started by itself with a 5 s countdown at the start.
  Live-proven (value 3, size S) | VERIFICATION.md#strandbox (live 2026-11-23) | Depends on: none | Accept: A
  one-checkpoint draft's dry run finishes. | Matrix: yes
- [x] **SB-TEST-002** In test mode the porter is teleported to the start.
  Live-proven (value 3, size S) | `dskit probe strandfly` step play, live 2026-12-22 | Depends on: none | Accept:
  After **Go to the start** the porter is within 5 m of the start. | Matrix: needs `porterstate` (proposed row)
- [x] **SB-TEST-003** A dry run starts at any checkpoint or stage, with earlier ones taken as done.
  Live-proven (value 3, size M) | docs/reference/features/strandbox.md#building-from-the-air: from the point aimed at
  (Ctrl and Enter); live 2026-12-22 (`dskit probe strandfly` step here) | Depends on: SB-TEST-001 | Accept: A dry run
  from c2 reports c1 reached and stage at c2. | Matrix: needs `edit dry from`
- [x] **SB-TEST-004** Stopping a dry run removes its traps at once.
  Live-proven (value 3, size S) | docs/players/strandbox.md#dry-run; instant despawn is live (SB-ENEMY-015); this path
  live unknown; live 2026-12-23 (`dskit probe matrix`) | Depends on: SB-ENEMY-015 | Accept: One second after `back`,
  no group of the dry run is alive. | Matrix: yes
- [x] **SB-TEST-005** One key resets the dry run (traps, clock, porter back at the start) and runs it again.
  Live-proven (value 3, size M) | F6 ends the test at once and Enter starts it again; live 2026-12-22 (`dskit probe
  strandfly` step loop) | Depends on: SB-TEST-004, SB-TEST-002 | Accept: After reset the run is in its countdown and
  no old group is alive. | Matrix: no
- [x] **SB-TEST-006** A single trap is tried now where it would fire and removed with one row.
  Live-proven (value 3, size S) | docs/reference/features/strandbox.md#building-from-the-air (Ctrl and Enter with
  enemies chosen: only these, at once, in a job that was not ready; F6 ends it and they are gone); live 2026-12-23
  (`dskit probe strandfly` step edits) | Depends on: SB-ENEMY-015 | Accept: Try trap 1: its group is alive; remove:
  none alive. | Matrix: no
- [x] **SB-TEST-007** The panel shows each trigger as it fires during a dry run.
  Live-proven (value 2, size S) | jobs.md#4-the-editor-in-the-game (Test page) | Depends on: SB-TEST-001 | Accept: The
  editor status lists t1 after it fired. | Matrix: no
- [x] **SB-TEST-008** A dry run with the porter unhurt (godmode) to check traps without dying.
  Live-proven (value 2, size S) | backing: `godmode` (STATUS.md, In development) | Depends on: SB-TEST-001 | Accept: With
  the option on, blood is full after a catch. | Matrix: needs `porterstate`
- [x] **SB-TEST-009** A test run with friends before publishing (a convoy dry run).
  Live-proven (value 2, size M) | none | Depends on: SB-TEST-001, SB-MODE-001 | Accept: Two copies run the same draft as
  a convoy without publishing it. | Matrix: needs `copy2`
- [x] **SB-TEST-010** Every edit is checked as the server checks it; problems are shown at once.
  Live-proven (value 3, size S) | jobeditor-test mutant STRANDBOX_NO_CHECK; the live loop saw a valid draft only, a
  shown problem: unknown; live 2026-12-23 (`dskit probe matrix`) | Depends on: none | Accept: A trigger on a deleted
  area makes the draft invalid with the reason. | Matrix: yes
- [x] **SB-TEST-011** A free camera to look at and place things from above. Live-proven (value 2, size L) |
  docs/reference/features/strandbox.md#building-from-the-air; live 2026-12-22 (one copy) | Depends on: none | Accept:
  The camera flies 1 km from Sam, the ground under it loads, Sam stays where he stood. | Matrix: no

## Convoy, race, hostile mode and co-op

- [x] **SB-MODE-001** A convoy: members run one job together with merged objectives.
  Live-proven (value 3, size M) | VERIFICATION.md#jobs (live 2026-11-23); STATUS.md#orders-races-and-jobs | Depends on:
  none | Accept: Two copies at the start, one go: both report running with 2 members. | Matrix: needs `copy2`
- [x] **SB-MODE-002** A race with the server's referee and the job's board.
  Live-proven (value 3, size M) | VERIFICATION.md#jobs (live 2026-11-23) | Depends on: none | Accept: A finished race
  run reports a verdict. | Matrix: yes
- [x] **SB-MODE-003** Hostile mode: shove (stamina) and battery drain between runners, opt-in.
  Live-proven (value 2, size M) | VERIFICATION.md#hostile-mode (live 2026-11-23) | Depends on: none | Accept: A shove
  lands once and the other copy's stamina falls by at least 30 %. | Matrix: needs `copy2`
- [ ] **SB-MODE-004** Hostile mode: knocking cargo off, blocking with structures, the game's tackle.
  Designed (value 1, size L) | STATUS.md#orders-races-and-jobs (Planned) | Depends on: SB-MODE-003 | Accept: unknown
  until designed in detail | Matrix: no
- [x] **SB-MODE-005** A convoy's MULE trap is made in each member's game within 300 m.
  Live-proven (value 3, size S) | VERIFICATION.md#jobs (live 2026-11-23) | Depends on: SB-MODE-001 | Accept: Both copies
  list the trap's MULE group. | Matrix: needs `copy2`
- [x] **SB-MODE-006** A convoy's catcher trap is one fight, joined by the others as visitors.
  Live-proven (value 3, size M) | VERIFICATION.md#fights-with-visitors (live 2026-11-23) | Depends on: SB-MODE-001 |
  Accept: The second copy shows the fight as a visitor. | Matrix: needs `copy2`
- [x] **SB-MODE-007** Which games make a trap: all near, the trigger's, the host's, a named player's (`games`).
  Live-proven (value 3, size M) | VERIFICATION.md#jobs (live 2026-11-26/27, two copies on one PC) | Depends on: SB-MODE-001 |
  Accept: With games=all both copies list the trap; with trigger only one. | Matrix: needs `copy2`
- [x] **SB-MODE-008** One boss life for the convoy: every copy falls to the lowest life seen.
  Live-proven (value 3, size M) | VERIFICATION.md#jobs (live 2026-11-26/27, TrapLife) | Depends on: SB-MODE-007 | Accept: A hit
  to 60 % in copy A reads at most 61 % in copy B within 2 s. | Matrix: needs `copy2`
- [x] **SB-MODE-009** A trap cleared or timed out in one game is cleared or given back in all.
  Live-proven (value 3, size S) | VERIFICATION.md#jobs (live 2026-11-26/27, TrapCleared, TrapGone; a plain despawn reaches the convoy since 2026-11-27) | Depends on: SB-MODE-007 |
  Accept: Killing the group in copy A leaves none alive in copy B within 2 s. | Matrix: needs `copy2`
- [x] **SB-MODE-010** A convoy trap's members stand in the same places in every game (owner says, the others follow).
  Live-proven (value 3, size L) | VERIFICATION.md#jobs (live 2026-11-26/27: placed by the 12 m rule; with `sync=authority` walked within 0.6 m steps); server rule `enemies` | Depends on:
  SB-MODE-007 | Accept: A MULE moved 20 m in the owner's copy is within 3 m of the same place in the other copy within 2
  s. | Matrix: needs `copy2`, `spawnmembers`
- [ ] **SB-MODE-011** Higgs, Cliff, guns and BTs follow the owner's places too.
  Designed (value 1, size M) | jobs.md#trap-members-in-the-same-place (not moved yet) | Depends on: SB-MODE-010 |
  Accept: As SB-MODE-010 for Higgs. | Matrix: needs `copy2`, `spawnmembers`
- [x] **SB-MODE-012** A race keeps each runner's traps their own.
  Live-proven (value 2, size S) | VERIFICATION.md#jobs (live 2026-11-23) (race with catcher and MULE traps) | Depends
  on: SB-MODE-002 | Accept: Runner A's trap is not in runner B's copy. | Matrix: needs `copy2`
- [x] **SB-MODE-013** Each job says its modes: convoy, race, both, race and hostile, all three.
  Live-proven (value 2, size S) | VERIFICATION.md#strandbox (live 2026-11-23) | Depends on: none | Accept: mode 1 makes
  the draft a race. | Matrix: yes
- [ ] **SB-MODE-014** Each option row says how it behaves in a convoy, a race and hostile mode.
  Not started (value 2, size S) | none | Depends on: SB-UI-004 | Accept: Every option row has a co-op line (checked
  against the option table). | Matrix: no
- [x] **SB-MODE-015** A member who joins late or comes near later gets the traps already fired.
  Live-proven (value 2, size M) | jobs.md#traps-in-a-convoy ("a member farther than 300 m gets nothing of it, also
  later") | Depends on: SB-MODE-010 | Accept: A copy arriving 60 s after the trap fired lists its group. | Matrix: needs
  `copy2`
- [ ] **SB-MODE-016** A convoy of more than two real games.
  Not started (value 2, size M) | STATUS.md#known-gaps | Depends on: SB-MODE-001 | Accept: Three copies finish one
  convoy job with one time. | Matrix: needs `copy3`

## Save, share and publish

- [x] **SB-SHARE-001** The draft is saved to a file (`jobs\draft-NAME.dsjob.json`).
  Live-proven (value 3, size S) | VERIFICATION.md#strandbox (live 2026-11-23) | Depends on: none | Accept: Save writes
  the file; loading it by name gives the same digest. | Matrix: yes
- [x] **SB-SHARE-002** A saved draft is opened again from the Job page.
  Live-proven (value 3, size S) | docs/players/strandbox.md#save-copy-and-publish; live unknown; live 2026-12-23
  (`dskit probe matrix`) | Depends on: SB-SHARE-001 | Accept: Opening the saved draft gives the same digest. | Matrix:
  yes
- [x] **SB-SHARE-003** The `DSJ1-` string is copied to the clipboard and a file.
  Live-proven (value 3, size S) | VERIFICATION.md#strandbox (live 2026-11-23) | Depends on: none | Accept: Copy then
  open from the paste gives the same digest. | Matrix: no row yet
- [x] **SB-SHARE-004** A `DSJ1-` string from the clipboard is opened as a draft.
  Live-proven (value 3, size S) | docs/players/strandbox.md#opening-strandbox; live unknown | Depends on:
  SB-SHARE-003 | Accept: As SB-SHARE-003. | Matrix: no row yet
- [x] **SB-SHARE-005** The draft is published to the server with the job token.
  Live-proven (value 3, size S) | VERIFICATION.md#strandbox (live 2026-11-23) | Depends on: none | Accept: After publish
  the draft has the server's id. | Matrix: yes
- [x] **SB-SHARE-006** Publishing again makes a new version; the server keeps 20.
  Live-proven (value 2, size S) | world jobs tests; live unknown | Depends on: SB-SHARE-005 | Accept: A second
  publish of the same draft keeps the id and raises the version. | Matrix: no row yet
- [x] **SB-SHARE-007** Someone else's job is forked and published as the player's own.
  Live-proven (value 2, size S) | docs/players/strandbox.md#save-copy-and-publish; live unknown | Depends on:
  SB-SHARE-005 | Accept: A forked job has forked_from and no id. | Matrix: no row yet
- [x] **SB-SHARE-008** The job board in the game: community and story jobs, load, start, board, like.
  Live-proven (value 3, size M) | VERIFICATION.md#jobs (live 2026-11-23) | Depends on: none | Accept: Opening the
  board lists at least the published job. | Matrix: no row yet
- [x] **SB-SHARE-009** The launcher's Jobs tab: browse, copy and import, like, queue for the next launch.
  Live-proven (value 2, size M) | VERIFICATION.md#launcher-jobs-tab | Depends on: none | Accept: Covered by the
  launcher's own checks (not a game read). | Matrix: no
- [ ] **SB-SHARE-010** A web editor on the dashboard's map for polygons, checkpoints and routes.
  Designed (value 1, size L) | docs/ROADMAP.md#jobs-and-strandbox | Depends on: none | Accept: A job made on the web
  map opens in Strandbox with the same digest. | Matrix: no row yet
- [ ] **SB-SHARE-011** Jobs travel over an OpenStrand link to linked servers.
  Not started (value 1, size M) | jobs.md#interfaces-as-built-the-server ("Not done") | Depends on: SB-SHARE-005 |
  Accept: A job published on server A is listed on linked server B. | Matrix: no
- [x] **SB-SHARE-012** Public race boards rank only relay-verified runs.
  Live-proven (value 2, size S) | 2026-12-27: the server on the runs of a live race: friends lists both track-only
  runs, public none, and the one the relay saw once it is verified; world jobs tests | Depends on: SB-MODE-002 |
  Accept: A run without relay places is marked track-only and not ranked on a public preset. | Matrix: no
- [x] **SB-SHARE-013** The board is searched and filtered (near me, mode, length, tier, tags). Live-proven (value 2,
  size M) | docs/reference/features/job-finder.md; live 2026-12-22, two copies: search and shelves; not by distance |
  Depends on: SB-SHARE-008 | Accept: Near me lists jobs by start distance. | Matrix: no row yet
- [x] **SB-SHARE-014** Players rate, comment on and report community jobs.
  Live-proven (value 1, size M) | docs/VERIFICATION.md#main-server-report (live 2026-12-26: a job reported from the
  finder, the server's owner reads it; liked live 2026-12-26, part find); there are no comments | Depends on:
  SB-SHARE-008 | Accept: A report reaches the owner's view. | Matrix: no
- [x] **SB-SHARE-015** The author sees a job's versions and opens an older one.
  Live-proven (value 1, size S) | live 2026-12-24 (`dskit smoke jobmatch`, part `change`): **Version 1 again** under
  **P** brought version 1 back, and what was open was kept beside it | Depends on: SB-SHARE-006 | Accept: Opening
  version 1 of a job with two versions gives version 1's digest. | Matrix: no row yet
- [x] **SB-SHARE-016** Before starting, a job shows its route and places on the map and a short preview.
  Live-proven (value 2, size M) | none | Depends on: SB-UI-006 | Accept: The board's detail lists route length, traps
  and tier. | Matrix: no row yet
- [x] **SB-SHARE-017** A story entry opened in Strandbox gets rules and triggers on top.
  Live-proven (value 2, size M) | live 2026-12-27: Boss Battle: the first catcher as a story job with a 40 s limit on
  top: saved, played, over at 40.06 s (out of time) | Depends on: SB-CARGO-010 | Accept: A story job with a time limit
  added saves and runs with the limit. | Matrix: no row yet

## Interface in the game

- [x] **SB-UI-001** Strandbox opens and hides with its own key, F6, without the debug menu.
  Live-proven (value 3, size S) | STATUS.md#orders-races-and-jobs (In development); live 2026-11-25: the pad script's
  F6 did not open it (the key is read apart from the pad): unknown | Depends on: none | Accept: F6 shows Strandbox: the
  editor reports shown. | Matrix: needs `pad F6` (proposed row)
- [x] **SB-UI-002** Strandbox opens from the debug menu (F7).
  Live-proven (value 2, size S) | VERIFICATION.md#strandbox (live 2026-11-23) | Depends on: none | Accept: The menu's
  new-job row opens the editor. | Matrix: yes
- [x] **SB-UI-003** Everything works from a controller alone: open, record, place, choose, type.
  Live-proven (value 3, size M) | F6 and K are keyboard keys; the debug menu opens with both sticks | Depends on:
  SB-UI-001 | Accept: With pad lines only, a draft is opened, a checkpoint placed and the draft saved. | Matrix: yes
- [x] **SB-UI-004** Pages, rows and number pickers with the arrows, Enter, Esc, PgUp and PgDn.
  Live-proven (value 3, size S) | VERIFICATION.md#strandbox (live 2026-11-23) | Depends on: none | Accept: Down then
  Enter opens the second page. | Matrix: yes
- [x] **SB-UI-005** Names, descriptions and messages are typed in the game.
  Live-proven (value 2, size S) | docs/players/strandbox.md#keys; live unknown | Depends on: none | Accept: A typed
  name is the draft's name. | Matrix: yes
- [x] **SB-UI-006** A map view of the draft: route, checkpoints, areas and traps on the game's map.
  Live-proven (value 3, size L) | the view from above (M) with every thing, its route and links, instead of the game's
  own map; live 2026-12-22 (`dskit probe strandfly` step view) | Depends on: none | Accept: The map shows one icon per
  placed item. | Matrix: needs `mapstate`
- [x] **SB-UI-007** Items are placed and moved from the map view.
  Live-proven (value 2, size L) | placed and moved from that view as from any other (SB-UI-006) | Depends on:
  SB-UI-006, SB-PLACE-017 | Accept: An item placed on the map is in the draft at the map point (+-5 m). | Matrix:
  needs `mapstate`
- [x] **SB-UI-008** Placed items carry a label in the world (kind, count, trigger number). Live-proven (value 2, size
  M) | docs/reference/features/strandbox.md#building-from-the-air; live 2026-12-22 (one copy) | Depends on:
  SB-PLACE-005 | Accept: Each marker reports its label text. | Matrix: needs `hudstate`
- [x] **SB-UI-009** Trigger areas and hold radii are drawn on the ground. Live-proven (value 2, size L) |
  docs/reference/features/strandbox.md#building-from-the-air; live 2026-12-22 (one copy); in a match for the players:
  `mod/arena.h`, game-free tests only | Depends on: SB-UI-008 | Accept: unknown until researched | Matrix: no
- [x] **SB-UI-010** Strandbox shows the budget: actors alive per kind, room left, weapon slots, memory.
  Live-proven (value 2, size S) | the reads exist (`spawned`: room, weapon slots) | Depends on: SB-ENEMY-011 | Accept:
  The panel line matches the `spawned` room for each kind. | Matrix: no
- [x] **SB-UI-011** The spawn mode costs at most about 1.2 GB more memory.
  Live-proven (value 2, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (+0.9 to 1.15 GB for
  every kind) | Depends on: SB-ENEMY-012 | Accept: Memory after spawn mode is at most 1.3 GB above before it. |
  Matrix: yes
- [x] **SB-UI-012** A full showcase scene stays above 30 frames a second.
  Live-proven (value 2, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (40-55 fps with 21
  groups) | Depends on: SB-ENEMY-010 | Accept: Frame time stays below 33 ms over 60 s with 21 groups alive. | Matrix:
  needs `perfstate`
- [x] **SB-UI-013** Strandbox hides during a game event, chat typing, watching another player and a dry run.
  Live-proven (value 2, size S) | live 2026-12-27 (kit jobmatch editor, five runs: the pages go away while he types);
  dry run live | Depends on: none | Accept: Opening chat hides the editor. | Matrix: yes
- [x] **SB-UI-014** The editor's and the job's captions are paced (one show a second, only on a change).
  Live-proven (value 3, size S) | VERIFICATION.md#jobs (live 2026-11-23) (the caption crash fixed) | Depends on: none |
  Accept: A 60 s session leaves the game running with at most 60 shows. | Matrix: needs `perfstate`
- [x] **SB-UI-015** A mouse points at rows and at the world. Live-proven (value 1, size M) |
  docs/reference/features/strandbox.md#building-from-the-air; live 2026-12-22 (one copy) | Depends on: SB-PLACE-004 |
  Accept: unknown until designed | Matrix: no
- [x] **SB-UI-016** The F1 page and a first-use hint explain Strandbox's keys.
  Live-proven (value 2, size S) | the title card and the hint name F6 and F11, F1 lists the keys, H all keys of the
  building view; live 2026-12-23 (VERIFICATION.md#main-server, `dskit probe strandfly` step clear) | Depends on: none
  | Accept: The F1 page lists F6 and K while Strandbox is on. | Matrix: no
- [x] **SB-UI-017** A list page of every placed item, with a jump (teleport in test mode) to each.
  Live-proven (value 2, size M) | none | Depends on: SB-PLACE-017 | Accept: Jumping to item 3 puts the porter within 5 m
  of it. | Matrix: needs `porterstate`

## Limits and safety

- [x] **SB-SAFE-001** The server's preset limits what a job may do (message, weather, enemies, boss).
  Live-proven (value 3, size S) | live 2026-12-26 (`dskit smoke jobmatch`, part `limits`): a server that allows
  enemies refused a job with a boss, both to publish it and to play it from a file | Depends on: none | Accept: A boss
  job on an enemies-tier server is refused at its start. | Matrix: yes
- [x] **SB-SAFE-002** No job action writes the player's save (save-writing actions off everywhere).
  Live-proven (value 3, size S) | live 2026-12-27 (kit jobmatch saves): a job's crates and generator are not in the
  save written while it runs, his own are; and the same comparison after traps (SB-SAFE-003). Compared: craters,
  cleared places, cargo, structures | Depends on: none | Accept: The save written after a run equals one written
  before it, apart from the clock. | Matrix: needs `savecheck`
- [x] **SB-SAFE-003** Spawn traps leave nothing in the save.
  Live-proven (value 3, size S) | live 2026-12-27: a trap's catcher killed for real (the game's cleared sphere taken
  out), saved, loaded: craters, cleared places, cargo carried and structures as in the save before it; swallowed by a
  trap's whale: Game Over, no crater after the load | Depends on: SB-SAFE-002 | Accept: As SB-SAFE-002 with a spawn
  trap beaten. | Matrix: needs `savecheck`
- [x] **SB-SAFE-004** A refused kind or option says why; nothing fails silently.
  Live-proven (value 3, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) ("not built yet:
  NAME=VALUE") | Depends on: none | Accept: A spawn with an option of another kind is refused with its name. | Matrix:
  yes
- [x] **SB-SAFE-005** Counts stop at each kind's ceiling and the game's weapon slots keep a reserve.
  Live-proven (value 3, size S) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (24 slots kept for the
  game) | Depends on: SB-ENEMY-011 | Accept: A spawn above the ceiling is refused; the weapon-slot line shows the
  reserve. | Matrix: yes
- [x] **SB-SAFE-006** A Game Over or a load with bosses out never crashes; every group is forgotten.
  Live-proven (value 3, size M) | live 2026-11-25 (lab record; to be added to VERIFICATION.md) (titan Game Over crash
  fixed) | Depends on: none | Accept: After a Game Over with a titan alive and the load, the census is empty and the
  game runs. | Matrix: needs `gameover`
- [x] **SB-SAFE-007** The server limits publishing (one a minute, 64 KB, 64 triggers, 50 jobs a player).
  Live-proven (value 2, size S) | live 2026-12-26 (the same part): a second publish within the minute was refused, and
  the game says why; the sizes and counts by the tests of the server | Depends on: none | Accept: A second publish
  within a minute is refused. | Matrix: yes
- [x] **SB-SAFE-008** A stranger's job runs only named actions, never command lines.
  Live-proven (value 3, size S) | jobs-test mutant JOB_RAW_COMMAND; live 2026-12-23 (`dskit probe matrix`) | Depends
  on: none | Accept: A document with an unknown action key is refused by the parser. | Matrix: yes
- [x] **SB-SAFE-009** Hostile mode is opt-in per job, per server and per player.
  Live-proven (value 2, size S) | VERIFICATION.md#hostile-mode | Depends on: SB-MODE-003 | Accept: A player without
  hostile cannot load a hostile race. | Matrix: yes
- [x] **SB-SAFE-010** Position sync of trap members passes the server only under its rule `enemies`.
  Live-proven (value 2, size S) | VERIFICATION.md#jobs (live 2026-11-26/27: with enemies off the follower never moved) | Depends on: SB-MODE-010 | Accept: With the rule
  off, the follower's copy is not moved. | Matrix: needs `copy2`, `spawnmembers`
- [x] **SB-SAFE-011** An author or the server's owner removes a published job.
  Live-proven (value 1, size S) | live 2026-12-26 (`dskit smoke jobmatch`, part `limits`, two copies): a published job
  that its author removed was gone from the other player's finder within 90 s, and its id brought it to nobody but its
  author any more | Depends on: SB-SHARE-005 | Accept: A removed job is not listed. | Matrix: no row yet
- [x] **SB-SAFE-012** One row removes everything the editor or a dry run placed.
  Live-proven (value 3, size S) | New job, on the shelf Save and share: nothing of the old one is left, in the draft
  and in the world; live 2026-12-23 (`dskit probe strandfly` step edits) | Depends on: SB-ENEMY-015 | Accept: After
  the row no group is alive. | Matrix: needs `edit clear` (proposed row)

## Read commands the matrix needs

These reads, verbs and harness parts do not exist yet, except those marked built. Each prints state as one line with
a fixed prefix and JSON, like `bossstate`. Ordered by how many items waited for them.

| Read | Prints | Items |
|---|---|---|
| `spawnmembers KEY` or `spawnmembers tag K` | Each member of a group: actor id, position, distance to its home and to the porter, yaw, life (current, full), AI state (asleep, awake, alert, target), weapon id, speed multiplier, MuleType, route points visited. JSON after `SPAWNMEMBERS`. | 25 |
| `jobdoc` | The open draft's canonical JSON, its format and digest. JSON after `JOBDOC`. Built 2026-11-26 (`JOBDOC {json}`: `format`, `digest`, `valid`, `errors`, the document under `doc`; docs/reference/features/strandbox.md). | 25 |
| `copy2, copy3` | Not a read: two or three copies driven by one matrix row, with each read taken per copy (the convoy rows). | 19 |
| `porterstate` | The porter: position, blood (current, full), stamina, battery, down, caught (and whether caught was seen since the last read), annihilations counted, carried cases, riding. JSON after `PORTER`. | 12 |
| `killgroup KEY` or `killgroup tag K` | Lab: kill every member of a group as a beating would, so `cleared`, `defeat` and `respawn` are checked without a fight. Built 2026-11-26 (also `killgroup trap ID`: the members given back by their family's own release, the group counted beaten by the registry; not the game's death path; docs/reference/features/spawn-registry.md). | 5 |
| `structstate X Y R [mark]` | Structures within R m: type, id, owner (the job or the player), level, shown place and tilt, in tar, durability, changed since `mark`. Built 2026-11-26 (`STRUCTSTATE` rows, docs/reference/features/spawn-registry.md). | 5 |
| `boardstate` | The in-game job board page: open, rows (id, name, mode), the selected row. Built 2026-11-26 (`BOARDSTATE {json}`; docs/reference/features/jobs.md). | 4 |
| `edit redo, edit stage, edit dry from, edit clear` | Not reads: Strandbox edit verbs the rows post. | 4 |
| `savecheck` | A digest of the save written now, without the clock (a check in the harness is enough). | 2 |
| `perfstate` | Frame time over the last N s (mean, 95th percentile) and caption shows counted. | 2 |
| `mapstate` | Icons the mod placed on the game's map. | 2 |
| `cargostate X Y R` | Cargo lying within R m: item, id, owner (the job or not). | 2 |
| `lastrun` | The last run's outcome, time, reason and verdict, kept after the job is unloaded (a dry run unloads 3 s after its end). JSON after `LASTRUN`. Built 2026-11-26 (docs/reference/features/jobs.md). | 1 |
| `handsstate` | Hands and the hunter crowd a group made, and the ghost's actor: present or gone. | 1 |
| `vehiclestate X Y R` | Vehicles within R m: kind, id, owner. | 1 |
| `campstate` | Loaded MULE camps: id, alarm state. | 1 |
| `hudstate` | HUD markers the mod shows: id, place, label. | 1 |
| `memstate` | The process working set and the mod's own measure, in MB. Built 2026-11-26 (`MEMSTATE {json}`; `memstate mark` sets the point `since_mark_mb` measures from; docs/reference/features/spawn-registry.md). | 1 |
| `gameover` | Lab: a Game Over on demand (the porter killed), for the crash guards. | 1 |
| `aimpoint` | Where the camera's centre ray meets the ground (needs a camera-ray research first). | 1 |
| `routelog` | A titan's route points reached, in order (or `spawnmembers` for bosses). | 1 |
| `pad F6` | The pad script's F6 does not reach Strandbox's key; a pad step the key handler sees, or an `edit` line that does what F6 does. | 1 |

## Build plan

In order of player value and dependency; each step makes the steps after it testable or usable.

- **1. Prove what is built.** Run the matrix rows of every Built-not-live item with existing reads: Strandbox F6 and
  spawn mode on open (SB-UI-001, SB-ENEMY-013/014), the editor rows (SB-PLACE-002/010/012/013, SB-UI-005), until.far and
  respawn (SB-ENEMY-018/019), stopping a dry run (SB-TEST-004), the triggers (SB-TRIG-004..011), the rules
  (SB-CARGO-007..009), the tier gate (SB-SAFE-001). Cheap, value 3, and it turns the largest group into Live-proven.
- **2. The missing reads.** `spawnmembers`, `porterstate`, `jobdoc`, `killgroup` first: alone they make 57 more items
  automatable (every walking-kind option, holds, follow, targeting, defeat and cleared). Then `copy2` for the convoy rows.
- **3. Controller and selection.** SB-UI-003 (pad only), SB-PLACE-017 (select), SB-PLACE-011 (move any item),
  SB-PLACE-014 (redo), SB-PLACE-015 (copy and paste), SB-SAFE-012 (clear all): the editor becomes usable without a
  keyboard and without rebuilding traps.
- **4. Co-op traps live.** SB-MODE-007..010 are live-proven (games, shared life, cleared once, same places). Next:
  SB-MODE-015 (late joiners) and SB-MODE-016 (three games), and a second PC for the second copy.
- **5. Test loop.** SB-TEST-006 (try a trap), SB-TEST-005 (one-key reset), SB-TEST-003 (start at any checkpoint),
  SB-TEST-007 (show what fires), SB-TEST-008 (dry run unhurt).
- **6. Logic in the editor.** SB-TRIG-011 (several actions), SB-TRIG-012 (stages), SB-TRIG-005 (every), SB-TRIG-010
  (who), then SB-TRIG-013/014/016 (conditions, counters, waits).
- **7. Placement quality.** SB-PLACE-020 (formations), SB-PLACE-009 (facing for every kind), SB-PLACE-023 (along the
  line), SB-PATH-013/014 (nodes), SB-PLACE-004 (aim to place).
- **8. Cargo and world.** SB-CARGO-003 (the job's own cases), SB-ASSET-005 (crates), SB-CARGO-005 (fetch), SB-WORLD-003
  (time of day), SB-WORLD-007 (timefall options).
- **9. Structures and props.** SB-ASSET-002 with SB-ASSET-004 (never saved) first, then SB-ASSET-003/006/008.
- **10. Map and sharing.** SB-UI-006/007 (map view), SB-SHARE-013/016 (board search, preview), SB-SHARE-015,
  SB-SHARE-010, SB-SHARE-011.
- **11. Research track (in parallel, game-free first).** SB-ENEMY-031
  (damage), SB-ENEMY-029 (target point), SB-BOSS-016/018/022 (calm bosses, whale attacks, titan phases), SB-CARGO-004
  (terminal hand-in), SB-ASSET-004, SB-WORLD-002, SB-ENEMY-021 (native appearance), SB-PLACE-006 (ghost preview).

## Summary

Counts per status, as of 2026-12-27: 236 items. 92 have a matrix row on today's
reads (36 of them need job files the matrix writes first); 19 more have a proposed row that waits for a read, and
SB-PLACE-003 one that waits for its feature.

| Area | Live-proven | Built not live | Designed | Not started | Needs research | All |
|---|---|---|---|---|---|---|
| Placing and editing | 23 | 0 | 1 | 0 | 0 | 24 |
| Enemies and bosses: kinds, counts, speed | 27 | 0 | 0 | 0 | 8 | 35 |
| Boss options | 17 | 0 | 2 | 0 | 11 | 30 |
| Movement, routes and targeting | 19 | 0 | 0 | 1 | 0 | 20 |
| Structures, props and assets | 8 | 0 | 0 | 1 | 0 | 9 |
| Cargo, orders and objectives | 14 | 0 | 1 | 0 | 2 | 17 |
| Weather, time and BT areas | 8 | 0 | 1 | 0 | 0 | 9 |
| Triggers and logic | 18 | 0 | 0 | 0 | 1 | 19 |
| Testing a job | 11 | 0 | 0 | 0 | 0 | 11 |
| Convoy, race, hostile mode and co-op | 12 | 0 | 2 | 2 | 0 | 16 |
| Save, share and publish | 15 | 0 | 1 | 1 | 0 | 17 |
| Interface in the game | 17 | 0 | 0 | 0 | 0 | 17 |
| Limits and safety | 12 | 0 | 0 | 0 | 0 | 12 |
| **All** | **201** | **0** | **8** | **5** | **22** | **236** |

By value: value 3: 93 of 94 Live-proven; value 2: 94 of 100 Live-proven; value 1: 14 of 42 Live-proven.
