# Boss Battle Replays on Demand (Research & Design)

> **Research record as of 2026-11-22.** Written on that date; the text below is not rewritten.
>
> **Since then.** Story BT bosses on demand are built (`group_boss_replays`) and still In development: not run live as a feature
> ([Story BT boss on demand](../docs/VERIFICATION.md#story-bt-boss-on-demand)). Later research found a different route for
> whales and titans, the arena load, which passed live in part (2026-11-24): see
> [Open-world spawners](../docs/VERIFICATION.md#open-world-spawners) and [Titans and whales at
> will](../docs/VERIFICATION.md#bosses-at-will), and the private-room records in
> [game research](../docs/verification/offsets.md#boss-and-room-research). The "latent bug" noted for `group_replays` and
> the unknowns below are not rechecked here.

Target: DEATH STRANDING DIRECTOR'S CUT (PC Steam, build 13300582).
Goal: let a player or group start a chosen story BT boss on demand from anywhere, independent of story save progress, then fight it together via `group_bosses` + `group_boss_replays` (`mod/storyboss.h`).

> **Scope note:** Static binary disassembly and external research readers were not accessible in this game-free review; all RVAs and behaviours below are drawn from `mod/game_offsets.md`, `mod/*.{h,cpp}`, `world/*.{h,cpp}` and the earlier live runs of the boss test. Items needing `ds.exe` inspection or live verification are explicitly marked.

---

## 1. Most Direct Safe Route (Summary)

Three routes were evaluated against `mod/game_offsets.md` ("Boss replays", "A story BT boss on demand"):

1. **Open-world catcher spawn (`0x29fafb0`)** — Rejected. Requires a matching `DSCatcherTerritoryLocator` and boss path nodes (`DSWhaleMovePath`, `DSCatcherTitanPath`), does not set `BossBattle`, and writes cleared spheres / voidout craters into the save.
2. **Direct open-world mission start (`0x33b80a0(S, id, 0, 0)`)** — Live-disproven as-is (2026-11-20: `0x33b0bc0(S, id, 0)` refuses replay IDs outside the private room). Bypassing `0x33b0bc0` without entering the room risks breaking return-to-room transitions and porter cargo backup (`PlayerBackup`).
3. **Programmatic Private Room Entry + Blackboard Trigger (Recommended)** — Use the game's own private-room entry call (`0x3411950`) with a **valid facility construction object** (`0x2c57350` / construction manager `0x7bf4960`), wait for the controllable room (`PrivateRoom` + `StayPrivateRoom`), then write the Boss Battle blackboard code with the porter-entity flag call (`writeReplayCode(code, true)`). Once the arena loads, existing `group_bosses` + `group_boss_replays` (`mod/storyboss.h`) handles owner election, damage sync, and health mirroring.

**Why `privateroom 1` failed (first live run) and why `replaycode 287` worked (second and third live runs):**
- `requestPrivateRoom(true)` (`mod/mod.cpp:5125`) copied the *direct-entry* path (`0x2839640`): it read `*(player + 0xfeb4)` and passed it to `0x2c57cf0`. Outside that path `+0xfeb4` is `0x1fffff` (none), so `facility` was `NULL` and `0x3411950` queued request `+8 = -1`. Mode 1 entered (`PrivateRoom` bit 3 + `GF+0x58` bit 25 set), but the interior never loaded (`StayPrivateRoom` stayed 0) and Sam remained outside at the terminal.
- By contrast, the terminal's own "Rest in Private Room" path (`0x27919e9`) passes a **real facility object** from `0x2c57350(constructionManager, *(player + 0xfeb0))`, whose construction ID (`obj+0x30`) goes into request `+8`.
- Inside the real room (second live run), `replaycode 31` (`flag=false`, writing `GF+0x80`/`GF+0x8c` only) did nothing, while `replaycode 287` (`31+256`, `flag=true`: calling `0x273fe10(porter, 0x1a, 1, 0)` first) started the replay; in the third live run both copies joined it live (`kind 110`).
- **Latent bug found in `mod/mod.cpp:5220`:** `group_replays` calls `writeReplayCode(*act.start, false)` — it must pass `true`.

---

## 2. Game Call Chain, Required State & Returning

### Game's own chain (Terminal -> Room -> Figures -> Replay)
1. **Terminal "Rest in Private Room" (`0x27919e9`):** resolves facility via `0x2c57350(*(image+0x7bf4960), *(*(image+0x7be7980)+0xfeb0))` -> calls `0x3411950(GF, 0x3a1bb216, id, facility)` -> queues GameFlow mode 1 (`PrivateRoom`, vtable `0x3ed5140`, priority `0x80`, `+4 = id`, `+8 = facility->+0x30`). Gate `0x34090a0` allows start unless `GameOver` (13), `PlayerDied` (42), or `PlayerFainted` (43) is set (`TerminalOperation` 0 or `DirectIntoPrivateRoom` 30 always pass). Mode enter `0x341eeb0` sets `PrivateRoom` (bit 3) and `GF+0x58` bit 25.
2. **Room load & intro cutscene:** transitions through `Loading`/`AreaChanging` -> `Cutscene` (`PrivateRoom+Cutscene`) -> controllable room (`UI state: busy flags=PrivateRoom+StayPrivateRoom`).
3. **Figures -> Nightmare Battles menu:** Boss Battle menu accept (`0x30ee860`) writes `D+0x20 = D+0x30 (row) + 0x1f` into `D = *(*(image+0x7c00128)+0x318)` and calls `0x307a4f0(D)`. (Rows shown are filtered by facts `0x33ad060(S, 7..11)` in `0x30f8660`; ranking rows use `0x24..0x2b`.)
4. **Blackboard hand-off (`0x27672c0`, state `+0x138 == 3`):** reads `code = D+0x20`; unless `0x63` (cancel), calls `0x273fe10(*(logic+0x30), 0x1a, 1, 0)` (sets entry `0x1a` under `obj+0x58` via `0x284a990`), then writes `GF+0x80 = code`, `GF+0x8c = 1`.
5. **Room script -> mission start:** script polls `GetPrivateRoomBlackBoardFromCpp` (`0x33c9fe0`, active only while `GF+0x58` bit 25 is set) -> calls `RequestMissionStart` (`0x33c9c30` -> `0x333b890(S+0xa8, resource)` -> `0x33b80a0(S, record+0x38, 0, 0)` -> checked by `0x33b0bc0`). Loading screen pauses at 100% on `<mouse> Resume Game` (the second live run); optional intro cutscene -> boss arena (`fact 12 == 1`).

### Required state & key open questions
- **Confirmed required for `writeReplayCode(code, true)`:** `GF+0x58` bit 25 == 1, `PrivateRoom` (bit 3) + `StayPrivateRoom` (bit 39) set, `Cutscene` (bit 6) clear, and `0x273fe10(porterEntity, 0x1a, 1, 0)` called before writing `GF+0x80`/`GF+0x8c`.
- **Unknown 1 (Figures UI):** the second live run pressed `4 Examine Figures` before `replaycode 287`. We did not open the Nightmare Battles submenu, so `D+0x20` / `0x30ee860` are *not* needed; it is **unknown** whether the room script polls `GetPrivateRoomBlackBoardFromCpp` in general `PrivateRoom+StayPrivateRoom` (before `4`) or only while examining the figures.
- **Unknown 2 (Remote room entry):** Whether `0x3411950(GF, 0x3a1bb216, -1, validFacility)` loads the room from anywhere in the open world, or whether `0x27919e9` passes a specific `id != -1`, sets `DirectIntoPrivateRoom` (bit 30) / `player+0xfeb0`, or calls a facility-prep helper.
- **Unknown 3 (Save independence):** Because `writeReplayCode` bypasses the menu UI (`0x30f8660` / facts `7..11`), it is **unknown** whether `GF+0x80` directly selects a fixed boss on an early save (`ep3-28h`) or whether the room script / `0x33b0bc0` still checks unlock facts `7..11`.

### Returning from a replay
- **Victory:** `AfterBeatBoss` (bit 16; `AfterBeatBossForTimer` 58 if ranked) and `Result` (bit 11) rise, `fact 12` falls (`groupreplay.cpp:60`, `storyboss.cpp:560`), and the game returns Sam to the Private Room (`PrivateRoom+StayPrivateRoom`; inferred from Director's Cut behaviour, **unverified live**).
- **Defeat / Pause Abort:** `GameOver` (13) / `PlayerDied` (42) / `CancelMission` (37) use the `AllDream` in-memory checkpoint (`DSCreateSaveGameForRetry` `0x365c5c0`, restore `0x362d750` slot `0xfe` reason `5`) to retry or return to the Private Room (**unverified live**). Programmatic cancel (`0x33b75e0` / `0x33c9bb0`) is **unverified** — let players finish or use the Pause menu.
- **Leaving the Private Room:** normal door exit (or `0x3411950(GF, 0x303767f9, -1, 0)`, **unverified live**) puts Sam outside the **facility** whose object was passed to `0x3411950`, *not* his prior open-world coordinates.

---

## 3. Player-Facing Design (Chat `/boss` + Group Menu `P`)

Back both entry points with one pure, unit-tested state machine (`mod::bossdemand::Controller`, gated behind opt-in config `group_boss_demand`, requiring `group_bosses` + `group_boss_replays`, broadcast relay, `online_server`, `strand_token`).

### Entry points
1. **Chat command (`/boss`, via `mod/chat.h` / `tickChat`):**
   - Intercept lines starting with `/boss` in `tickChat` (`mod/mod.cpp:3406`) *before* `chatLink->say`:
     - `/boss` or `/boss list` — prints available verified BT bosses and their short names/numbers to the local info log.
     - `/boss <name|N>` (e.g., `/boss catcher`, `/boss whale`, `/boss titan`) — starts the local sequence and posts a group invite (`replay` event on `groupCourier()` + info-log notice).
     - `/boss join` — starts the most recently announced group boss (within 5 min, reusing `groupreplay::KeepMs`).
     - `/boss cancel` — cancels a pending start before the arena loads.
   - Note: `tickChat` currently requires `inWorldNow()` (`mod.cpp:3423`), which is false inside `PrivateRoom`. Allow local `/boss` commands when `PrivateRoom+StayPrivateRoom` is active with no menu/cutscene so players already in a room can use it too.
2. **Group Menu (`P` -> `mod/serverinfo.h`, gamepad-friendly):**
   - `dialog::MaxRows == 3` (`mod/dialog.h:12`), and page 0 is already full when `travel` is enabled (`Next page`, `Close`, `Go to player`).
   - Add `"Boss battle"` as the 3rd button on **page 1** (or replace page-0's 3rd button with `"Actions"` -> `{Go to player, Boss battle, Close}`).
   - Selecting `"Boss battle"` opens a paginated 3-button picker modelled on `mod::travel::Menu` (`mod/travel.h:47`): one boss per page (with active group invite on page 0), buttons **`Next`**, **`Fight`**, **`Close`**. The body explicitly warns: *"Enters nearest Private Room (may autosave) and starts Boss Battle."*

### Call sequence (game-thread state machine)
1. **Guard check (`Idle -> EnteringRoom`):**
   - Refuse with info-log reason if: `Loading`/`Cutscene`/`BossBattle`/`TerminalOperation`/`GameOver`/`PlayerDied`/`PlayerFainted`, riding a vehicle (`vehicle::Reader`), downed/caught (`vitals`), already in a replay (`fact 12 == 1`), or carrying a corpse bag (unverified reader; fallback: game refuses entry).
   - If **already in controllable Private Room** (`GF+0x58` bit 25 == 1 and `StayPrivateRoom` set): skip straight to step 3 (`TriggeringReplay`).
2. **Enter Private Room (`EnteringRoom -> WaitingRoom`, timeout 90 s):**
   - Pick a valid facility from construction manager `M = *(image+0x7bf4960)` (`M+0x56a258` count, `M+0x56a260` pointers): nearest `DSConstructionPoint` on the current map (`obj+0x38`) with `type == 0` (delivery base) and `owner == 0` (fallback: built Safe House `type 2/3/4`).
   - Resolve via `0x2c57350(M, obj->+0x30)` (or pass `obj` directly) and call `0x3411950(GF, 0x3a1bb216, id, facility)`.
   - Poll `ui::read` + `inPrivateRoom()` until `GF+0x58` bit 25 == 1, `PrivateRoom` (3) + `StayPrivateRoom` (39) set, `Cutscene` (6) & `Loading` (22) clear. (Player skips entry cutscene normally; if room fails to load within 30 s, abort cleanly and notify: *"Enter any Private Room and run /boss join"* — graceful fallback.)
3. **Trigger Replay (`WaitingRoom -> TriggeringReplay -> LoadingArena`, timeout 30 s):**
   - If Step 2 of the live test shows `4 Examine Figures` is required, prompt *"Press 4 (Examine Figures) to start"* and fire as soon as figures state activates; otherwise fire immediately.
   - Verify 8-byte prologue of `0x273fe10`, call `0x273fe10(porterEntity, 0x1a, 1, 0)`, then write `*(int32_t*)(GF+0x80) = code` and `*(uint8_t*)(GF+0x8c) = 1`.
   - Wait for `fact 12 == 1` (or `Loading`). On timeout, reset to `Idle` and notify.
4. **Group sync (`InFight`):**
   - Starter announces `{"kind":"replay","key":startKey(mission,fight),"value":code}` on existing `POST .../coop/events` (no server protocol change; `world/api.cpp:386`, 5 min TTL, policy `enemies=on`). Groupmates are **never** forcefully yanked — they get an info-log notice and opt in via `/boss join` or `P`.
   - In the arena, `storyboss.h` (`group_bosses` + `group_boss_replays`) elects the nearest player as owner and syncs boss health (`110`/`111`/`112`). `group_replays` leaves health writes to `group_bosses` (`settings.lives = !config.groupBossReplays`).

---

## 4. Addresses, Offsets & Verification Status (Build 13300582)

| Symbol / Role | RVA / Offset | Status | Evidence |
|---|---|---|---|
| GameFlow manager `GF` | `*(image+0x7c0d6c0)` | **Verified live** | `mod.cpp:5105`, earlier live runs |
| Private room active flag | `GF+0x58` bit 25 | **Verified live** | `mod.cpp:5106`, `bosses_smoke.py:294` |
| Room blackboard code / flag | `GF+0x80` (`i32`), `GF+0x8c` (`u8`) | **Verified live** | `mod.cpp:5116`, earlier live runs |
| Porter blackboard trigger call | `0x273fe10(porter, 0x1a, 1, 0)` | **Verified live** | `mod.cpp:5113-5115`, the second live run (`287` works, `31` does not); `*(logic+0x30)==porter` inferred |
| Game-state flags word | `*(image+0x7bf6e88) + 0x8` | **Verified live** | `mod/ui.h:20`, `group_features_read.py:94` (bits 3, 6, 13, 15, 16, 22, 30, 39, 42, 43) |
| Mission system `S` & fact 12 | `*(image+0x7c0aff8)`, `0x33acd40(S, 12)` | **Verified live** | `mod.cpp:5084-5097`, earlier live runs |
| Replay mission list (17 IDs) | `0x33cb020(id)` | **Established (static)** | `game_offsets.md:7492`, `groupreplay.cpp:10` |
| Mission start & guard | `0x33b80a0(S,id,0,rank)`, `0x33b0bc0` | **Verified live (refusal)** | `game_offsets.md:7494`; refused open-world replay IDs live 2026-11-20 |
| Room script blackboard / start | `0x33c9fe0`, `0x33c9c30`, `0x333b890` | **Established (static)** | `game_offsets.md:7507-7509`, `replayhooks.cpp:52` |
| Boss Battle menu data & accept | `*(*(image+0x7c00128)+0x318)`, `0x30ee860`, `0x307a4f0` | **Established (static)** | `game_offsets.md:7497-7500`, `replayhooks.cpp:50` |
| Menu unlock facts (7..11) | `0x30f8660` -> `0x33ad060(S, 7..11)` | **Established (static)** | `game_offsets.md:7500, 8336` (save-bypass effect **unverified**) |
| Private room request | `0x3411950(GF, hash, id, facility)` | **Partially verified** | `mod.cpp:5127-5135`; `0x3a1bb216` entered mode 1 with `facility=NULL` (first live run), **unverified with real facility**; exit `0x303767f9` **unverified** |
| Mode 1 gate / enter | `0x34090a0`, `0x341eeb0` (vt `0x3ed5140`) | **Established (static)** | `game_offsets.md:7503, 7514` |
| Terminal vs direct room callers | `0x27919e9` (`+0xfeb0`), `0x2839640` (`+0xfeb4`) | **Established (static)** | `game_offsets.md:7514-7518`; extra prep / `id` arg at `0x27919e9` **unknown** |
| Construction manager & lookups | `*(image+0x7bf4960)`, `0x2c57350(M, cid)`, `0x2c57cf0(M, h, 0)` | **Established / Live read** | Table `M+0x56a258/+0x56a260` & `obj+0x30/+0x34/+0x38/+0xb2` verified live (`lockers_read.py`, `structures.h`); `0x2c57350` established static (`game_offsets.md:6445, 6774, 7517, 7656`) |
| Catcher manager & life sync | `*(image+0x7bee060)`, vt `0x3daf340`, `+0x13c` | **Verified live** | `storyboss.cpp:608`, the third live run (kind 110); Whale/Titan codes **unmapped** |
| Code -> Boss mapping (`0x1f..0x2b`) | `0x1f` (`31`) -> Catcher (`kind 110`) | **1 of 13 verified live** | the third live run (`287` = kind 110); `32..43` **unverified** |

---

## 5. Risks (Save Writes, Story Flags & Edge Cases)

- **Autosaves & open-world disruption:** Entering/leaving a Private Room normally writes an autosave at that facility (`DSCreateSaveGame`, `game_offsets.md:7258`), restores vitals/BB, and leaves Sam outside that facility on exit. Running `/boss` mid-delivery can strand vehicles/cargo or overwrite the player's latest autosave slot. *Mitigation:* explicit confirmation in `P` (or warning on `/boss`), refuse while riding/in-event/in-combat, and verify actual save writes in Step 4 below.
- **Story cutscenes on room entry:** On mid-story saves, entering a private room can trigger queued story/BB cutscenes before `StayPrivateRoom` is reached. *Mitigation:* wait up to 90 s while `Cutscene` is set; never fire `writeReplayCode` until `StayPrivateRoom` is active and `Cutscene` is clear.
- **Story flags & replay mission IDs:** Never mutate unlock facts `7..11` in memory (would persist on next save). The 17 replay IDs in `0x33cb020` include 4 low IDs (`320, 500, 615, 630`), 5 normal `20xxx` IDs, and 8 ranked `25xxx` IDs. *Mitigation:* allowlist only normal BT replay codes (expected `0x1f..0x23`) once mapped; exclude ranked codes `0x24..0x2b` by default (prevents `putRankingRecords` crashes when `rankings=off` or bogus leaderboard entries) and exclude human bosses (Cliff/Higgs) until `storyboss.h` supports their health reader.
- **Cross-save code mismatch:** If `GF+0x80` indexes unlocked rows rather than fixed bosses, players on different saves could spawn different bosses. *Mitigation:* `storyboss.h` already refuses to merge mismatched `FightInfo::kind`, and Step 4 tests `ep3-28h` vs `autosave6` explicitly.
- **Corpse bag & presence visibility:** Carrying a corpse bag makes the game refuse room entry (`Cannot enter to the privateroom : CorpseBag`). Also confirm live that `ds::PrivateRoom` clears on entering the boss arena so other players' bodies render there.

---

## 6. Live Test Plan (For Main Session with Kit)

Run in order; stop and pivot to the fallback (in-room trigger + `mod.cpp:5220` fix) if Step 3 proves remote `0x3411950` cannot load the room without a terminal.

0. **Static `ds.exe` pass (5 min, no game):** Disassemble `0x27919e9` (exact `id` arg and any state/field writes before `0x3411950`), `0x341eeb0` (mode 1 enter), `0x27672c0` (whether state `+0x138 == 3` is required for `GF+0x80`/`+0x8c`), and `0x33b0bc0` (exact rejection condition on open-world replay IDs).
1. **Map codes (`autosave6`, 1 copy):** Run `BOSSES_MAP=1 BOSSES_MAP_CODES=31,32,33,34,35` with `bosses_smoke.py` (`replaylog 1` already enabled). Record from log + memory: `code -> missionId -> catcherType -> storyKind`, verify `REPLAYLOG` confirms `object == porterEntity`, and record which codes are Catcher (`110`), Whale (`111`), Titan (`112`), or human.
2. **Figures-UI check (`autosave6`, 1 copy):** Run `BOSSES_MAP=1 BOSSES_MAP_CODES=31 BOSSES_ROOM_STEPS=''` (skips `tap 4` after `05-controllable`). **Pass:** `replaycode 287` raises `fact 12 == 1` directly from `PrivateRoom+StayPrivateRoom` without opening figures.
3. **Remote room entry with valid facility (`autosave6`, 1 copy):** Add a lab variant of `privateroom` (e.g. `privateroom <cid>`) calling `0x3411950(GF, 0x3a1bb216, id, 0x2c57350(M, cid))` with a delivery base (`type 0`, `owner 0`) from the open world away from a terminal. **Pass:** game loads the Private Room (`PrivateRoom+StayPrivateRoom`, not stuck outside as in an earlier run), and `replaycode 287` starts the replay.
4. **Story-save independence & save/return audit (`ep3-28h`, 1 copy):** From Step 3 on `ep3-28h` (mid-story save where Whale/Titan are not yet beaten), trigger the Whale/Titan codes found in Step 1. Check:
   - Do Whale/Titan start and produce the *same* `missionId` and `catcherType` as on `autosave6`?
   - Defeat (or `catcher` hit to floor + final hit) and abort via Pause: does the game return cleanly to Private Room (`fact 12 -> 0`, `PrivateRoom+StayPrivateRoom`), and does leaving the room return Sam cleanly to the world?
   - Diff `redirect-data` checkpoint files, mission table (`S+0x108`), and episode hash before vs after: record whether any autosave or story flag changed.
5. **Group fight end-to-end (2 copies, mixed saves `ep3-28h` + `autosave6`):** Both copies start the same Whale/Titan code (via `BOSSES_REPLAY=<code+256>` or `/boss`), assert: `replay_fact_12_both`, `SHOWN` (bodies visible in arena, `ds::PrivateRoom` clear), `one_owner_one_visitor` (`kind 111`/`112`), `first_lives_equal`, owner + visitor hits converge once (`hit_once_s0`/`s1`), clean return on end, zero crash records, real saves unchanged.
