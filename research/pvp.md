# PvP and Race Mode Research & Design

> **Research record as of 2026-11-23.** Written on that date; the text below is not rewritten.
>
> **Since then.** Hostile mode (the PvP mode) and races are built since this was written. The stamina shove, the battery drain and
> per-run scores passed a live check on 2026-11-23: see [Hostile mode](../docs/VERIFICATION.md#hostile-mode), the design
> in [jobs.md](../docs/reference/features/jobs.md) and [STATUS.md](../STATUS.md#orders-races-and-jobs). Cargo knocked
> off, blocking and the game's tackle stay Planned. Where this document says a mechanism is unbuilt or not run in a game,
> read those records first.

Research and design notes for competitive play on the same "job" (a delivery, route challenge, or boss trap) in
**DEATH STRANDING DIRECTOR'S CUT (PC, Steam build 13300582)**: **race mode** and **opt-in PvP**. Design only; no
code changes and no game launch were performed for this document.

**Evidence tags used throughout:**
- **Live-verified**: observed in a running copy of build 13300582 (`STATUS.md`, `mod/game_offsets.md`).
- **Static-verified**: machine code or reflection metadata read in pinned `ds.exe`, not yet confirmed live.
- **Game-free**: implemented and tested with fake memory, `openstrand-server`, and mutants; not run live.
- **Unknown / Unverified**: not yet established statically or live; requires targeted RE or live probing before
  coding.

---

## 1. What Exists Today

Every piece below is already built in this repository (`STATUS.md`, `mod/README.md`, `world/README.md`,
`docs/ROUTES.md`, `core/broadcast.h`).

| Capability | Code / Wire | Evidence State | Relevance to Race / PvP |
|---|---|---|---|
| **Other players' bodies & presence** | `mod/others.h`, `mod/crowd.h`, `mod/body.h`, `mod/double.h`, `core/broadcast.h` | **Live-verified** (2 games + 12 stand-ins in broadcast mode; gear & carried cases live 2026-11-18). | Renders rivals (`DSPlayerAKukanEntity`), gear, cases, vehicles (`others_vehicles`), carts (`others_carts`), and names. |
| **Mirrored animation controls** | `mod/controls.h/.cpp` (160 bools, 160 floats from `ds.exe 0x18838b0..`) | **Live-verified** (2026-11-13). | Already reads/sends combat & reaction controls: `Is_Tackle`, `Is_Tackle2`, `Is_Stepon`, `Gun_Hold`, `Is_Fire`, `Is_Fire_Rewind`, `Fire_Type`, `Aim_Type`, `Is_Damage`, `Damage_Type`, `Damage_Heading`, `Is_Flinch`, `Flinch_Type`, `Is_Try_Guard`, `Is_Guard_Left/Right`, `Baggage_Throw_Speed_Modifier`, `Baggage_Throw_Stagger_Type`. |
| **Shared enemies & MULE positions** | `mod/enemies.h`, `mod/groupevents.h`, `mod/enemy_poses.h` (`STEER` 106/107) | **Live-verified** (`group_enemies` MULE down/camp alarm 2026-11-20; `group_enemy_positions` median 1.5–2.6 m 2026-11-22). | Shared camp alarms and MULE locations let rivals trigger or clear hazards along a shared route. |
| **Boss fights & story bosses** | `mod/fights.h`, `mod/storyboss.h`, `world/relay.cpp` (types 11–16, 115; kinds 1, 110–114) | **Live-verified** for BT catchers (`fights.h` 2026-11-17; `group_bosses` replay 287 2026-11-22). Hand-off, Titan/Higgs/Cliff, `group_boss_replays`: **game-free**. | Proven owner/visitor cumulative hit-report and authority hand-off protocol; already tracks per-player cumulative damage. |
| **Cargo & equipment transfer** | `mod/groupcargo.h`, `mod/handover.h`, `mod/vehicleload.h`, `world/lostcargo.h`, `world/wasted.h` | `group_cargo` **live-verified** (2026-11-20); `group_handover` (ordinary cargo + weapons/PCC/ladders/anchors), `group_load`, lost/wasted cargo: **game-free**. | Uses `CreateBaggage` (`0x2cd6b20`, live) and `DeleteBaggage` (carried location 2 **static-verified**). Refuses order/story cargo (`mission != 0`, `kind 5`). |
| **Orders & delivery board** | `mod/orders.h`, `mod/grouporders.h`, `mod/together.h`, `mod/board.h`, `coop/board` | Two-player order start **live-verified** (2026-11-12); `group_orders`, `group_together`, `group_board` (P page): **game-free**. | Same standard order at a terminal (`group_orders`), active-order roster (`group_board`), proximity delivery credit (`group_together`). |
| **Vitals, blood, rescue & struggle** | `mod/vitals.h`, `mod/testmode.h`, `mod/rescue.h` (`SIGNAL` 61/62, 125–127) | Blood (`S+0xc0`/`+0xc4`), stamina (`S+0x110`/`+0x104`), battery (`D+0x4810`/`+0x4814`) read/write **live-verified** (2026-11-19). Blood setter `0x27400f0` **static-verified**. `group_pull_free` chain corrected live (2026-11-22), write **game-free**. | Proves victim-authoritative remote gauge modification with server-checked proximity (`RescueReachMetres = 8 m`) and rate gating. |
| **Carrying a player & death pose** | `mod/carryplayer.h` (`SIGNAL` 73–76), `mod/death_pose.h` (`others_death_pose`) | **Game-free** (`DSPlayerMover` follow hold `0x26bcfa0` live on vehicles; fixed-place hold `0x26bd130` **static-verified**; `privateDown` fix **game-free**). | Mover hold can immobilize a consenting local porter cleanly; `others_death_pose` drives collapse/lying/respawn transitions. |
| **Route challenges & sync start** | `mod/route.h`, `docs/ROUTES.md`, `world/challenges.h`, `SIGNAL` `RaceStart` 111 / `RaceGo` 112 | Single-player record/run/corridor-fail **live-verified** (2026-11-18). `route_together` countdown, `DST1-` track replay, `/coop/challenges` board: **game-free**. | Direct foundation for Race Mode: synchronized 5 s countdown, corridor/speed/vehicle/case rules, server track replay validation. |
| **Rankings (DC leaderboards)** | `world/rankings.h`, `coop/rankings`, gateway `putRankingRecords` / `getRankingSchedules` | **Game-free**; **off by default** after live 2026-11-22 crash (`ds.exe+0x19e6000` reader fault after empty-medals fix). | Native leaderboards for DC racetrack races, ranking orders, and firing range once the gateway response crash is resolved live. |

---

## 2. PvP Mechanics: What Works vs Engine Limits

### 2.1 Fundamental Constraint: Bodies Have No Physics or Damage Component

**Live-verified (`mod/game_offsets.md`, "The resident Sam double"):** Other players' shown bodies are
`DSPlayerAKukanEntity` (vtable `0x3d7de48`, 0x7a0 bytes, 15 components, `FixedPositionMover`), **not**
`DSPlayerEntity`, `DSControlledEntity`, or `DSMuleGameActor`. They have **no** `DSPlayerState`, **no** ragdoll
component, **no** `DamageComponent`, and **no** Havok collision/hitbox (similarly, display vehicles lack Havok
physics `+0x330` and have no collision parts; solidness in `mod/othervehicles.h` is synthesized by box push-out).

**Architectural consequence:** Native melee swings, bullets, bola cords, and thrown cargo will **not** natively
register hits or damage on another player's `DSPlayerAKukanEntity` (**unverified** whether any engine raycast
touches `SkinnedModel`, but no damage handler exists on the entity). Therefore, PvP uses the same
**attacker-detected, relay-validated, victim-authoritative** pattern already proven in `mod/fights.h`,
`mod/storyboss.h`, and `mod/rescue.h`:

1. **Attacker** detects a local attack (mirrored animation controls, equipped weapon, or thrown case) and tests
   geometry against shown target bodies' transforms.
2. **Relay (`openstrand-server`)** verifies server policy (`pvp`), mutual opt-in / shared job membership, visibility
   (`show_others`), per-weapon reach from the server's own relay positions, and rate limits; forwards a targeted hit
   message with the server's record of the sender ID (anti-spoofing).
3. **Victim's game** enforces its own local gate (local opt-in, not in cutscene/loading/Photo Mode/safe
   zone/immunity window) and applies the effect on its game thread, sending an acknowledgement (`PvpAck`) so the
   attacker gets hit confirmation (info log / sound).

### 2.2 Attack Types & Detection Feasibility

| Attack | Attacker-Side Detection | Intended PvP Effect | Feasibility & Gaps |
|---|---|---|---|
| **Punch / kick / tackle** | Read existing controls (`mod/controls.cpp`): `Is_Tackle` (8), `Is_Tackle2` (9), `Is_Stepon` (10), `Is_AttackHand_Switch` (61), `Attack_Is_LeftHand` (61), `Basic_Upper_Type` (54) + forward capsule check (2.2 m reach, ±45° cone) against target body. | Stamina drain + minor blood loss (floored); combo finisher or tackle knocks off 1 ordinary crate. | **Buildable now** (all controls live-verified). Exact `Basic_Upper_Type` values distinguishing punches from non-combat actions are **unknown** (needs one live dump while punching). |
| **Thrown cargo** | Watch `DSBaggage2Manager` (`mod/cargo.h`) for a `kind 7` record transitioning `OnPorter` (2) → `InWorld` (1) while `Baggage_Throw_Speed_Modifier` (107) / throw state is active; track fast-moving `InWorld` position (`+0x38`) vs target body cylinder (0.6 m radius). | High stamina drain + short stun hold (2 s) + 1-crate knock-off; heavy skill-shot reward. | **Buildable now** (cargo table and throw floats exist), limited by 20 Hz sampling (~0.5–1 m travel per tick) and 120 ms remote body presentation delay. |
| **Strand parry / bind** | Victim checks `Is_Try_Guard` (72), `Is_Try_Guard_Safe` (73), `Is_Guard_Left/Right` (98/99) when a melee `PvpHit` arrives; reflects a 2.5 s stun back to attacker via `PvpAck` and negates incoming hit. | Counter-stun attacker; negates melee combo. | Guard bools are **live-verified** in `controls.cpp`; exact bit patterns separating Strand-ready from backpack-strap hold (`L2+R2`) are **unverified live**. |
| **Bola Gun** | Read `Is_Fire` (3) / `Is_Fire_Rewind` (4) / `Fire_Type` (62) + active Bola item hash in `DSBaggage2CarrierComponent` (slots 6–7 or 10–12) + aim ray (`0x3703ab0`, `game_offsets.md` "Where the player looks") vs target capsule (≤ 25 m). | Immobilize victim for 3–4 s (non-lethal); no blood loss. | **Needs RE / live checks:** (a) which rotation row of `0x3703ab0` is camera forward is **unverified live**; (b) **no world LOS raycast is established** (risk of hitting through terrain/walls); (c) native bola-rope visual on `DSPlayerAKukanEntity` is **unknown** (placeholder: `MuleRestrainedIcon` `0x96` HUD marker + crouch/drag pose). |
| **Non-lethal guns** (rubber bullets, riot shotgun, stun bomb) | Same fire/aim detection as Bola Gun, keyed by weapon item hash; range cap by weapon class (15–45 m). | Stamina drain + battery drain (stun) + moderate floored blood loss; KO on stamina/blood floor. | Same LOS raycast and camera-row gaps as Bola Gun; item-hash → weapon-class table needs a live dump from an Episode 3+ save. |
| **Lethal firearms** | Same fire/aim detection as non-lethal guns. | **Recommended: disabled or downgraded to non-lethal KO in PvP.** If allowed in explicit `pvp=open`, still clamped above zero blood on victim (§4) to prevent death/Seam/voidout save disruption. | Same LOS/weapon-table gaps. Death Stranding's lethal-corpse voidout loop makes lethal PvP actively harmful to players' saves. |
| **Hematic grenades** | Against BTs: works natively via `fights.h` / `group_enemies`. Against players: optional low-impact stamina/vision disruption or excluded (consistent with lore/gameplay: hematic rounds cost Sam's blood and target BTs, not humans). | In BT-trap jobs, players can kill or deny a rival's BT catcher, or lure BTs toward a rival. | **Works natively for BT-trap competition**; player-vs-player grenade splash detection is **unknown** (needs projectile/explosion RE). |

### 2.3 Hit Outcomes on the Victim's Game (Offset & Capability Ledger)

| Effect / Primitive | Offset / Function (build 13300582) | Evidence State | Safety & Limitations |
|---|---|---|---|
| **Blood loss** | `S = *(E+0x54e0)`: `S+0xc0` value, `S+0xc4` max; setter `0x27400f0(S, val, 0, 0)` (signature-checked in `rescue.cpp`). | Gauge read/write **live-verified** (2026-11-19); setter **static-verified**. | **Clamp to KO floor ≥ 15% of `S+0xc4`** so `0x27400f0` never reaches its zero-blood event `0x2dce3d0(.., 1<<42)`. Never call `Entity_ExportedKill` (`0x2361bf0`), which **faulted and hung live** (2026-11-12). |
| **Stamina drain** | `S+0x110` stamina (`S+0x104` max, `S+0x108` ceiling). | **Live-verified** (2026-11-19). | Safest PvP pressure: degrades sprint and balance without lethal or save risk. |
| **Battery drain (EMP/stun)** | `D = *(E+0x54c8)`: `D+0x4810` charge, `D+0x4814` max. | **Live-verified** (2026-11-19). | Temporarily weakens exoskeleton/gear; zero save risk. |
| **Synthetic bind / stun hold** | `DSPlayerMover` (`*(E+0xb0)`, vtable `0x3d6f018`): fixed-place hold `0x26bd130`, release `0x2696c50`, state byte `+0x720` (`0` free, `2` held). | Follow hold `0x26bcfa0` **live-verified** (vehicles); fixed hold `0x26bd130` **static-verified** (`carryplayer.h`). | Immobilizes consenting porter for 2–4 s (bola/KO). Must release immediately on expiry, game event, BT catch (`Is_Drag`), or disconnect. |
| **Native stagger / knockdown / ragdoll** | `DSPlayerState` (`P = *(*(E+0x5460)+0x54a0)`): action enum `Damage = 0x14` (20) at `P+0x820` slots (next to `InGameGesture = 0x15` and `Drag = 0x10`); or `DSPlayerEntity` `MsgDamage`. | **Unknown / Unverified.** | Direct Morpheme writes (`Is_Damage`, `Is_Flinch`) on local porter are overwritten each frame by `DSPlayerState`. Real stagger/knockdown needs RE of `DSPlayerState::Damage` or `MsgDamage`. |
| **Cargo knock-off & theft** | `DeleteBaggage` on carried slot (location 2) + `CreateBaggage` (`0x2cd6b20`) 1.5 m away (`mod/handover.h`). `group_cargo` propagates the dropped crate to rivals. | `CreateBaggage` **live-verified**; `DeleteBaggage` on carried slot 2 **static-verified**. | **Never touch story cargo (`kind 5`) or personal order cargo (`mission != 0`)**: an order belongs to the victim's save and cannot be delivered by a thief (`mod/README.md`, "Handing cargo over"). Competitive "steal the cargo" must use **job-scoped ordinary crates (`kind 7`)** or shared-order units. |
| **Blocking & sabotage** | Structures (`build_received`, `free_build`), parked vehicles (`parked_vehicles`), solid display vehicles (`vehicle_push`), MULE camp alarms (`group_enemies`), BT catcher fights (`host_fights`). | `build_received`, `group_enemies`, `host_fights` **live-verified**; `parked_vehicles`, `vehicle_push` **game-free**. | Works today for route sabotage, but `build_received` skips spacing/area checks (`STATUS.md`) — requires terminal/start/finish exclusion zones and `free_build=off` in races (§4). |
| **Voidout craters & death** | Catcher annihilation submits `CatcherAnnihilationAttack` (`0x12e`) and persists a crater (`C = *(image+0x7bee060)`, `C+0x280`, saved via `0x2a90d80`). | **Static/live-verified** (`game_offsets.md`, "Voidout craters"). | **Hard invariant:** PvP never drives blood to 0, never triggers voidouts, and forces `group_voidouts` off. If a runner dies naturally (cliff fall / BT), `others_death_pose` shows collapse/respawn and the job records a DNF or time penalty. |

### 2.4 Proposed Relay Wire Additions (Broadcast Mode)

Unused `ds::broadcast::SignalKind` values exist in `core/broadcast.h` (currently used: `1..3`, `61..62`, `69`,
`73..76`, `111..112`, `125..127`). Fitting PvP into targeted 44-byte `SIGNAL`/`SIGNALLED` messages (kinds **80–85**)
reuses the relay's anti-spoofing, area/visibility filtering, and build isolation with minimal wire surface:
- `DuelAsk` (80), `DuelAccept` (81), `DuelEnd` (82): handshake within 15 m, matching
  `CarryAsk`/`CarryAccept`/`CarryEnd`.
- `PvpHit` (83): targeted from attacker to victim; `serial` packs 16-bit sequence + 4-bit attack class (`melee`,
  `throw`, `bola`, `nonlethal`) + 12-bit intensity/flags; `place` carries attacker position (server verifies reach
  per attack class, e.g. 6 m melee, 25 m throw/bola, 50 m ranged, using its own relay coordinates).
- `PvpAck` (84): targeted from victim to attacker; `serial` echoes sequence + outcome (`applied`, `parried`, `ko`,
  `immune`, `refused`).
- **Rate budget note:** Shared `SignalsPerMinute = 20` (`SignalEveryMs = 500`) is enough for slow melee/bola/throw
  exchanges, but sustained combat needs a dedicated per-player PvP token bucket (e.g. 4 hits/s, 60/min) separate
  from pings/rescue so PvP never starves rescue or race signals. Older servers automatically reject unknown signal
  kinds.

---

## 3. Race Mode & Competitive Jobs

Owner direction: players can run the **same job** (a delivery route, standard order, or boss trap) either
cooperatively OR competitively.

### 3.1 Job Modes on Existing Infrastructure

1. **Pure Route Race (non-contact, buildable now):** Uses `DSR1-` route challenges (`docs/ROUTES.md`) +
   `route_together` (`SIGNAL` `RaceStart` 111 / `RaceGo` 112: 5 s synchronized countdown within 100 m). Rivals
   appear side by side as normal shown bodies (`others`).
2. **Combat / Sabotage Race (opt-in PvP):** Same `DSR1-` route and `RaceGo` start, tagged `pvp` on the race session;
   enables non-lethal PvP hits (stamina drain, stun hold, ordinary/job-crate knock-off) outside start/finish safe
   zones.
3. **Same-Order Delivery Race:** Reuses `group_orders` (`mod/grouporders.h`) to start the same standard order at a
   terminal for players within 30 m, **with cooperative unit-sharing disabled**: each porter keeps their own units,
   the server times start-to-completion, and `group_board` (P page) displays live standings.
4. **Boss-Trap / Boss-DPS Competition:** Uses `group_boss_replays` (`mod/storyboss.h`) or BT catcher fights
   (`mod/fights.h`):
   - *Co-op with scoreboard*: shared boss fight where the server ranks participants by cumulative damage dealt
     (already computed per visitor in `fights.h` and `storyboss.h`).
   - *Solo-speed race*: synchronized start in separate boss instances (`group_bosses` off), compared by clear time
     via rankings.

### 3.2 Timing & Server Validation (Anti-Cheat Basics)

`mod/route.h` `route::verify(route, track)` (**game-free**, 31 mutants) already replays `DST1-` tracks (2 s sample
spacing, 0.5 m ground / 1 m height quantisation) on `openstrand-server` before recording a board result:
- **Already enforced:** start/finish zone membership, flat corridor width + grace window, monotonic arc-length
  progress (60 m lookahead, 2 m finish slack), teleport jumps (>25 m in <0.5 s or >60 m/s over ≥1 s), on-foot speed
  cap (>15 m/s over ≥2 s with `noVehicles`), vehicle flag, time limit, and claimed time within `ClaimSlackMs` (3 s)
  of track span (or longer for `RaceGo` starts).
- **Additions needed for competitive races:**
  1. **Ordered checkpoints (`DSR2-` or route extension):** Intermediate checkpoint circles along the route so wide
     corridors and mountain switchbacks cannot be cut.
  2. **Server wall-clock cross-check:** When `openstrand-server` emits `RaceGo` (112), record `(raceId, challengeCrc,
     startServerMs, entrants)` in memory; reject any submission whose claimed `ms` is shorter than `(submitServerMs
     - startServerMs - slack)` or whose wall-clock pace disagrees with the track.
  3. **Rule-integrity separation:** Tag and segregate (or refuse on competitive boards) runs from servers with
     `test_mode=on` (unlimited stamina/blood; tracked in `docs/ROADMAP.md`), `free_build=on`, or players who
     received a `/coop/travel` approval during the run (server already tracks travel requests).
  4. **Authenticated identity:** Require `identity=keys` (Ed25519 signed submissions) on competitive boards so
     scores cannot be forged under another player's name.
  5. **Honest anti-cheat boundary:** Consistent with `docs/ROUTES.md` and `world/README.md` (`travel`), server
     validation catches obvious cheats (teleports, speed hacks, forbidden vehicles, edited times, test mode), not a
     modified client fabricating a physically plausible track.

### 3.3 Results via Rankings & Delivery Board

- **Route challenge boards (`world/challenges.h`, game-free):** Store top 100 best times per challenge (top 10
  shown) via `/coop/challenges` and `/coop/challenge-result`. Extend entries with `mode` (`solo`, `together`, `pvp`,
  `test_mode`) and optional `ko_count` / `cargo_dropped` stats.
- **Native Director's Cut rankings (`world/rankings.h`, game-free, currently OFF):** Handles DC racetrack races,
  ranking orders, and firing range (`putRankingRecords`, `/coop/rankings`). **Blocker:** must resolve and
  live-verify the 2026-11-22 gateway JSON reader crash (`ds.exe+0x19e6000`) before enabling `rankings=on` in
  presets; also confirm live `r`/`dr` display, season timestamp units, and race category/score format
  (`world/README.md`, "Rankings").
- **In-game standings (`mod/board.h`):** Extend the P-key Delivery Board page (no new hotkey) with an active
  race/job standings page showing entrants' progress, elapsed time, and finished places.

### 3.4 Ghosts & Visibility

- **Live rivals:** Shown through broadcast `others` (up to `near_cap`: 16 public / 32 friends) plus `player_map` /
  `player_hud` when `map=on`. During an active `RaceGo` session, prioritize race entrants in `relay.cpp` `select()`
  ahead of non-racing bystanders (same priority tier as friends) so rivals never vanish in a crowd.
- **Asynchronous ghosts (best-run replay):** Download a top `DST1-` track (or compact recorded presence track) from
  `/coop/challenges` and drive a local `OwnBody` (`mod/body.h` + `mod/double.h`) at 20 Hz with zero relay traffic,
  labeled `"Ghost · Name"`. **Limitation (unverified):** `DSPlayerAKukanEntity` transparency/tint is **unknown**
  (`game_offsets.md`, "Player colour rendering limits"), so v1 ghosts appear as normal Sam bodies distinguished by
  their name tag.

---

## 4. Rules and Safety

All competitive features must preserve the mod's safety invariants (`AGENTS.md`, `world/README.md` "Server policy"):

1. **Opt-in at every layer, off by default:**
   - **Server policy:** `pvp=off|duel|race|open`, defaulting to **`off`** in every preset (`friends`, `solo`,
     `public`), printed clearly in `/coop/policy` before joining (same pattern as `voice=off`, `travel=nobody`,
     `rankings=off`).
   - **Client config:** `"group_pvp": false` by default in `mod.json`; a player without it enabled ignores all
     incoming PvP signals and transmits none.
   - **Scoped consent:** `pvp=duel` allows hits only between two players who exchanged `DuelAsk`/`DuelAccept`;
     `pvp=race` allows hits only between runners in the same PvP-flagged `RaceGo` session.
2. **Friendly fire off by default:** Members of the same `group_orders` party, participants in the same `fights.h` /
   `group_bosses` fight, or mutual friends (outside an accepted duel) cannot hit each other.
3. **Zero save damage:**
   - Proxy save redirection (`redirect/`) and `enforce` network policy remain unchanged; never run memory-writing
     PvP features under `log-only`.
   - **Non-lethal blood floor:** Remote PvP hits clamp `0x27400f0` at ≥ 15% of `S+0xc4`. No `Entity_ExportedKill`,
     no `CatcherAnnihilationAttack`, and `group_voidouts` is forced off whenever `pvp != off`.
   - **Protected cargo:** Story cargo (`kind 5`), main/sub order cargo, and private personal order cargo (`mission
     != 0`) are never deleted, dropped, or stolen by PvP.
4. **Griefing limits:**
   - **Safe zones:** Victim's game refuses PvP hits within 30 m of delivery terminals, inside start/finish zones
     during countdown, during cutscenes/menus/Photo Mode (`photo_mode.h`), or while loading.
   - **Anti-stunlock:** Every stun/bind or KO cargo drop grants a 10 s victim immunity window; relay enforces
     per-attacker hit caps and per-weapon reach from server positions.
   - **Visibility symmetry:** Under `show_others=friends|nobody`, hidden players cannot hit or be hit by players
     they do not see (enforced by the relay's visibility set).
   - **Structure anti-grief:** Competitive races disable `free_build` and can require `world=server` (identical
     shared infrastructure); server `spread` (20 m) and owner kick/ban (`identity=keys`) remain active.

---

## 5. Phased Plan & Verification

### Phase 0 — Race Mode v1 (Buildable Now; No New Engine RE)
- **Deliverables:** Live-verify existing `route_together` (`RaceStart`/`RaceGo`) and `challenges`; diagnose and fix
  the `rankings` gateway crash (`ds.exe+0x19e6000`); add server wall-clock cross-check on `RaceGo`,
  `test_mode`/`free_build`/`travel` board segregation, ordered checkpoints (`DSR2-`), and P-page race standings
  (`board.h`).
- **Game-free checks:** Extend `mod/route_test.cpp`, `world/challenges_test.cpp`, `world/rankings_test.cpp`,
  `mod/test_route_together.py` with mutants for checkpoint skipping, wall-clock forgery, and `test_mode` board
  contamination.
- **Live checks (two disposable copies, `pad.script`, save hashes verified before/after):** Both porters at start
  zone press K → countdown fires within 300 ms → one finishes clean, one skips a checkpoint (rejected) → server
  board accepts only the clean run; rankings `--trace` probe confirms zero crash at `ds.exe+0x19e6000` and settles
  `r`/`dr`/season date units.

### Phase 1 — Ghosts & Boss Damage Scoreboard (Buildable Now; No New Engine RE)
- **Deliverables:** Replay a server-stored `DST1-` track onto a local `OwnBody` (`mod/body.h` + `mod/double.h`)
  labeled `"Ghost · Name"`; expose per-player cumulative damage rankings from `fights.h` and `storyboss.h` in the
  info log and P page.
- **Game-free checks:** Unit and fake-world tests with mutants verifying ghost lifecycle (spawn, interpolate, hide
  in cutscene/Photo Mode, clean removal on finish/reload) and accurate per-visitor damage attribution.
- **Live checks (one/two disposable copies):** Run a recorded route against its own ghost; assert ghost entity
  transform follows waypoints within 1 m and removes cleanly on finish/reload; in two-copy boss replay (code 287),
  verify both copies report per-player damage shares matching process health reads.

### Phase 2 — Non-Lethal Opt-In PvP Prototype (Buildable Now; Existing Verified/Static Writers)
- **Deliverables:** Server policy `pvp=off|duel|race|open` (default `off`), client `group_pvp` (default `false`),
  relay `SIGNAL` kinds 80–84 (`DuelAsk`/`Accept`/`End`, `PvpHit`/`Ack`) with dedicated PvP rate bucket and reach
  checks. Attacker detects melee (`Is_Tackle`/`Is_Stepon`) and thrown `kind 7` cargo; victim applies stamina drain
  (`S+0x110`), battery drain (`D+0x4810`), floored blood loss (`0x27400f0`, ≥ 15%), bounded 3 s `DSPlayerMover` hold
  (`0x26bd130`), and optional 1-crate `kind 7` drop (`DeleteBaggage` + `CreateBaggage`) with 10 s post-KO immunity
  and terminal safe zones.
- **Game-free checks:** `mod/pvp_test.cpp`, `world/pvp_test.cpp`, `mod/test_pvp_group.py` with mandatory mutants:
  `PVP_DEFAULT_ON`, `PVP_UNCONSENTED`, `PVP_LETHAL_ZERO`, `PVP_STORY_CARGO`, `PVP_STUNLOCK`, `PVP_OUT_OF_RANGE`,
  `PVP_SAFE_ZONE`, `PVP_FRIENDLY_FIRE`.
- **Live checks (two disposable copies, `pad.script`, process-memory assertions, save hashes checked):**
  1. With `pvp=off` or `group_pvp=false`: melee/throw writes zero bytes to victim gauges.
  2. Accepted duel at 2 m (and separately at 20 m to verify range refusal): assert melee hit drops victim `S+0x110`
     / `S+0xc0` (never below 15%), never triggers death/Seam/voidout, holds then cleanly releases `DSPlayerMover`
     (`mover+0x720` returns to `0`), drops at most one `kind 7` crate while leaving order/story cargo untouched, and
     10 s immunity blocks follow-up hits.

### Phase 3 — Native Reactions, Ranged Ballistics & True Bola/Drop (Needs Targeted Game RE)
- **Offsets/functions to reverse in `ds.exe` (build 13300582) before coding:**
  1. **`DSPlayerState` `Damage` action (slot `0x14`, `P+0x820`) & `DSPlayerEntity` `MsgDamage` handler:** entry
     contract and damage-type enum (stagger, knockdown, bola bind, electric stun) to replace synthetic
     `DSPlayerMover` holds with native reactions.
  2. **World line-of-sight / raycast query:** Havok or engine raycast against terrain/structures so ranged guns and
     Bola Gun cannot hit through walls or hills.
  3. **Camera look row & active weapon reader:** Confirm live which rotation row of `0x3703ab0` is view forward;
     read active equipped weapon and ammo/fire discriminator (rubber vs lethal vs bola vs hematic) from
     `DSPlayerInventoryComponent` (`*(E+0x54c8)`).
  4. **Native cargo knock-off routine & durability offset:** Confirm live whether cargo `+0x30`/`+0x34` is
     case/contents durability and find the native impact-scatter routine so knocked cargo preserves wear instead of
     being remade fresh.
  5. **Ghost shader/alpha parameter** on `DSPlayerAKukanEntity` (extends `game_offsets.md` "Player colour rendering
     limits") so ghosts are visually distinct from live rivals.
- **Live checks (two disposable copies, explicit distance/cover assertions):** Verify ranged hit with clear LOS
  succeeds while solid cover blocks it; verify non-lethal vs bola reactions trigger native animations and clean
  recovery; assert zero crashes, zero voidouts, and identical ordinary save hashes before/after.
