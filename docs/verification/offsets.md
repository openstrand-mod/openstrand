# Verification: game research

The record of runs behind [mod/game_offsets.md](../../mod/game_offsets.md): the commands and timings of the first
static pass, and an index of the sections whose facts were observed in a running game. For contributors who check or
extend the research. The facts, addresses and evidence summaries stay in `mod/game_offsets.md`; this file was split
from it on 2026-11-23 without changing the moved text, except that internal run labels were removed.

- [Commands and timings of the first static pass](#commands-and-timings-of-the-first-static-pass)
- [Sections with live evidence](#sections-with-live-evidence)
- [Boss and room research](#boss-and-room-research)
- [MULE and Demens resource residency](#mule-and-demens-resource-residency)

## Commands and timings of the first static pass

"Above" in this section means the first-pass sections of `mod/game_offsets.md`
([PE and name-reference method](../../mod/game_offsets.md#pe-and-name-reference-method) to
[Unknowns and required next evidence](../../mod/game_offsets.md#unknowns-and-required-next-evidence)).

Commands were run from the repository root unless noted. Working disassembly and
JSON dumps are confined to ignored `mod/build/`; they are not repository evidence
files. Focused disassembly used `objdump -d -M intel --start-address=<VA>
--stop-address=<VA> "<game dir>/ds.exe"` over the functions
above (0.72-0.95 s per small range).

| Command | Result | Wall time |
|---|---|---:|
| `sha256sum "<game dir>/ds.exe"` | matched profile hash | not measured |
| `objdump -h "<game dir>/ds.exe"` | section table above | 0.07 s |
| `python3 mod/build/analyze_rtti.py "<game dir>/ds.exe" mod/build/rtti` | 191 Microsoft RTTI descriptors | 11.17 s |
| `python3 mod/build/analyze_decima.py "<game dir>/ds.exe" mod/build/rtti` | keyword/name-pointer leads; later exact pass superseded noisy counts | 9.30 s |
| `python3 mod/build/exact_name_refs.py "<game dir>/ds.exe" mod/build/rtti/exact_name_refs.json` | exact standalone-name/direct-RIP inventory | 14.34 s |
| `python3 -B mod/find_signatures.py "<game dir>/ds.exe"` | six unique candidates | 13.62 s first pass; 13.34 s final pass |
| `python3 -B -m unittest ./tests/test_find_signatures.py -v` | 9 synthetic host tests passed | 0.06 s |
| `python3 -B -m unittest discover -s ./tests -v` | 71 game-free tests passed | 104.80 s |
| `make -C ./mod test all` | adapter tests, safety mutants and Windows cross-build passed | 30.90 s |
| `make -C ./core test` | core fuzz and all 28 mutants passed; includes mod tests | 23.80 s |

The scanner's rejected runs failed loudly as intended: 31 and then 12 entity-position
matches, 3 transform-default matches and 37 vehicle type-check matches. They were
analysis evidence, not successful verifier runs.

## Sections with live evidence

Each row is a section of `mod/game_offsets.md` whose evidence line names a live observation (or a crash record), with
that line as written there. Sections whose evidence is static only are not listed.

| Section | Evidence |
|---|---|
| [The local player's pose, decoded live](../../mod/game_offsets.md#the-local-players-pose-decoded-live) | Live, 2026-11-01; read-only discovery, one walk and one quarter turn |
| [Cargo: where an item is, and deleting one](../../mod/game_offsets.md#cargo-where-an-item-is-and-deleting-one) | Live, 2026-11-07 |
| [Cargo: the porter's own pick-ups and put-downs](../../mod/game_offsets.md#cargo-the-porters-own-pick-ups-and-put-downs) | Live, 2026-11-07, with keyboard input |
| [Gear on the partner body](../../mod/game_offsets.md#gear-on-the-partner-body) | Live (2026-11-08) |
| [The common entity creator with the double's resource](../../mod/game_offsets.md#the-common-entity-creator-with-the-doubles-resource) | Live, 2026-11-07 |
| [Structures](../../mod/game_offsets.md#structures) | Static and live (2026-11-07) |
| [What completes a structure](../../mod/game_offsets.md#what-completes-a-structure) | Live with a write watch on the state byte, and static (2026-11-12) |
| [Enemies: the game actor manager](../../mod/game_offsets.md#enemies-the-game-actor-manager) | Static, the reads and the defeat call confirmed live (2026-11-12) |
| [What gives a MULE its goal, and how the goal could follow the host](../../mod/game_offsets.md#what-gives-a-mule-its-goal-and-how-the-goal-could-follow-the-host) | Static; the chain and the forced destination confirmed live the same day, at the end (2026-11-15) |
| [The walk's gait: the move speed request](../../mod/game_offsets.md#the-walks-gait-the-move-speed-request) | Static; the write not yet run live (2026-11-22) |
| [Orders: the mission system](../../mod/game_offsets.md#orders-the-mission-system) | Static, the reads and the three requests confirmed live (2026-11-12) |
| [Order cargo: how a cargo record becomes an order's](../../mod/game_offsets.md#order-cargo-how-a-cargo-record-becomes-an-orders) | Static; the creator run live 2026-11-15 and 16 (2026-11-14) |
| [Save sections: the game's own serialization over a memory buffer](../../mod/game_offsets.md#save-sections-the-games-own-serialization-over-a-memory-buffer) | Static; one section run live (2026-11-12) |
| [BTs: what destroys a gazer, and the catcher command](../../mod/game_offsets.md#bts-what-destroys-a-gazer-and-the-catcher-command) | Live, 2026-11-12 |
| [Floating carriers](../../mod/game_offsets.md#floating-carriers) | Live (2026-11-14) |
| [Real captures and the end-of-fight message](../../mod/game_offsets.md#real-captures-and-the-end-of-fight-message) | Live (2026-11-14) |
| [The game's death and drag poses on the body](../../mod/game_offsets.md#the-games-death-and-drag-poses-on-the-body) | Static, then live (2026-11-13) |
| [Wheels: how the game poses them, and the partner's display vehicle](../../mod/game_offsets.md#wheels-how-the-game-poses-them-and-the-partners-display-vehicle) | Static, then live (2026-11-14) |
| [Mirroring the porter's animation controls](../../mod/game_offsets.md#mirroring-the-porters-animation-controls) | Live (2026-11-13) |
| [Voidout craters](../../mod/game_offsets.md#voidout-craters) | Static, then live (2026-11-13) |
| [Riding along](../../mod/game_offsets.md#riding-along) | Static, then live (2026-11-13) |
| [Carried cargo: where the game puts each case](../../mod/game_offsets.md#carried-cargo-where-the-game-puts-each-case) | Static, the reads confirmed live (2026-11-13) |
| [Structure levels](../../mod/game_offsets.md#structure-levels) | Live (2026-11-13) |
| [Roads: auto-pavers](../../mod/game_offsets.md#roads-auto-pavers) | Static; reads, delivery and completion confirmed live (2026-11-13) |
| [Catcher life](../../mod/game_offsets.md#catcher-life) | Static; read and write confirmed live (2026-11-13) |
| [BTs: the gazer and catcher managers](../../mod/game_offsets.md#bts-the-gazer-and-catcher-managers) | Static; the reads confirmed live (2026-11-12) |
| [Culling job and a drawable that left the tree](../../mod/game_offsets.md#culling-job-and-a-drawable-that-left-the-tree) | 2026-11-13: crash record, then static |
| [Deferred rep calls: what "the creation callback with no function" is](../../mod/game_offsets.md#deferred-rep-calls-what-the-creation-callback-with-no-function-is) | Static, 2026-11-13, after a live record |
| [Creation callback with no function](../../mod/game_offsets.md#creation-callback-with-no-function) | From two crash dumps (2026-11-12) |
| [The partner's own body, live](../../mod/game_offsets.md#the-partners-own-body-live) | Live, 2026-11-07 |
| [Riding](../../mod/game_offsets.md#riding) | Live, 2026-11-08; Episode 3 save, a truck in the Lake Knot garage |
| [The partner's vehicle](../../mod/game_offsets.md#the-partners-vehicle) | Live, 2026-11-08 |
| [Static ride-component path](../../mod/game_offsets.md#static-ride-component-path) | Static, 2026-11-07; refuted live for the truck, kept for reference |
| [Shared rain](../../mod/game_offsets.md#shared-rain) | Live, 2026-11-09 |
| [The partner's vehicle paint](../../mod/game_offsets.md#the-partners-vehicle-paint) | Live, 2026-11-09 |
| [What the game shows of a structure's builder](../../mod/game_offsets.md#what-the-game-shows-of-a-structures-builder) | Live, one test copy, Episode 3 save (2026-11-17) |
| [What the game does with a served object](../../mod/game_offsets.md#what-the-game-does-with-a-served-object) | Live, one test copy, Episode 3 save (2026-11-11) |
| [Received structures built](../../mod/game_offsets.md#received-structures-built) | Live (2026-11-17) |
| [Menus and the mouse: the pointer decides](../../mod/game_offsets.md#menus-and-the-mouse-the-pointer-decides) | Static; the cargo pages' Confirm, not yet seen live (2026-11-22) |
| [Blood, stamina and battery: the real values](../../mod/game_offsets.md#blood-stamina-and-battery-the-real-values) | Live, 2026-11-19 |
| [Free build: the rules on where a structure may stand](../../mod/game_offsets.md#free-build-the-rules-on-where-a-structure-may-stand) | Static 2026-11-19; to be confirmed live |
| [Icons on the device map](../../mod/game_offsets.md#icons-on-the-device-map) | Live, 2026-11-19 |
| [Keeping structures out of the world](../../mod/game_offsets.md#keeping-structures-out-of-the-world) | Static 2026-11-19; live the same day |
| [Common telop: a caption of any text](../../mod/game_offsets.md#common-telop-a-caption-of-any-text) | Live, 2026-11-19 |
| [Common dialogue: text and up to three buttons](../../mod/game_offsets.md#common-dialogue-text-and-up-to-three-buttons) | Live, 2026-11-19 |
| [Many bodies of the player's kind in one game](../../mod/game_offsets.md#many-bodies-of-the-players-kind-in-one-game) | Live, 2026-11-16 |
| [Titan and Higgs health](../../mod/game_offsets.md#titan-and-higgs-health) | Static, 2026-11-23; constants UNVERIFIED until a live read |
| [Cliff health](../../mod/game_offsets.md#cliff-health) | Static, 2026-11-23; constants UNVERIFIED until a live read |
| [Assisting the BT struggle](../../mod/game_offsets.md#assisting-the-bt-struggle) | Static, 2026-11-21; chain corrected live, 2026-11-22 |
| [Unknowns](../../mod/game_offsets.md#unknowns) | Each requires further static inspection of `ds.exe` or live verification |

## Boss and room research

These are research commands, not player features. The following entries record supplied live results; raw process
readbacks are not included here. Addresses, layouts and command prerequisites remain in
[mod/game_offsets.md](../../mod/game_offsets.md).

### Private-room exit and landing

**2026-11-23, live (reported check), one copy.** The `roomexit` command left the private room through the game's
exit event, and the landing completed. Result: passed. This is separate from the refused direct exit
`privateroom 0`. See [Private-room exit event](../../mod/game_offsets.md#private-room-exit-event) and
[the landing](../../mod/game_offsets.md#after-the-exit-event-where-the-porter-is-and-the-landing).

### Held titan arena

**2026-11-23, live (reported check), one copy.** A titan was recreated outside its replay with its arena held; it
was alive and visible. It was then recreated on open ground after a world-save load, with the porter in normal gear:
alive and visible for 60 s, then ended and dropped without a fault. Result: partly. Unknown at the time: whether the
fight is functional; the 2026-11-24 runs show it is (see Open checks). This did not establish a titan job trap or the held-arena route for an
open-world whale; later runs did (see Open checks). The linked research section's heading predates these runs. See
[the held arena across a save load](../../mod/game_offsets.md#a-held-arena-across-a-save-load-2026-11-23-static--fake-unverified-live).

### Cliff's soldiers

**2026-11-23, live (reported check), one copy.** Cliff's soldiers spawned and were released inside the replay.
Keeping the warrior resource, loading a save and restoring it in the open world passed up to the unit and body
stream. Result: partly. The soldier spawn after that open-world restore was verified later (see Open checks).
See [Warriors in the open world](../../mod/game_offsets.md#warriors-in-the-open-world).

### Open checks

Settled by later live runs, recorded in [VERIFICATION.md](../VERIFICATION.md):

- An open-world whale: placed and fought the porter on 2026-11-24 ([Arena scene load](../VERIFICATION.md#arena-scene-load),
  [Titans and whales at will](../VERIFICATION.md#bosses-at-will)).
- Higgs and Cliff outside their replays: placed, released and respawned on 2026-11-24 to 2026-11-26
  ([Higgs and the WW1 soldiers](../VERIFICATION.md#human-bosses-streamed)).
- The titan's fight functionality: it hunted the porter and killed them on 2026-11-24 ([Arena scene
  load](../VERIFICATION.md#arena-scene-load)).
- The soldier spawn after open-world restore: 4 soldiers placed in the open world on 2026-11-24 (same section as Higgs).

Still open: a placed Higgs or Cliff fighting the porter (damage taken, phases) is not recorded.


## MULE and Demens resource residency

**2026-11-24, live (supplied read-only census), one copy.** A supplied process census covers three ordinary-world
positions: open ground, a MULE camp and a BT area. All three snapshots contain ordinary MULE pools of 32 and 64,
a Demens pool of 90 and a Friendly pool of 48; their entity limits are 4, 16, 24 and 8 respectively. The two
ordinary MULE pools have loaded body data from `ds/entities/npc/mule/mule_game_actor`; Demens body data is loaded
from `ds/entities/npc/mule/demens_game_actor`. Unit and body UUIDs match the static file keys in
[MULEs and Demens without a camp](../../mod/game_offsets.md#mules-and-demens-without-a-camp). These observations
establish residency in that world state, not successful direct spawning or camp-free AI. The direct spawner has
only game-free checks: its fake passes and all 14 protection mutants fail. No new spawner command was run live.
