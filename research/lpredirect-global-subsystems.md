# The global subsystems of the DS AI manager tick that read the local player (static, build 13300582)

All addresses are RVAs. Nothing was launched or edited. [dis] means read from disassembly; [inf] means inferred.
Parts A to E (appended below) hold the per-subsystem detail.

## Verdict

- No subsystem in `0x2e10800`/`0x2e108b0` decides that a MULE engages the porter, and none gives it a chase destination.
  - None keeps a per-AI "player position or entity" that MULE movement or HTN code reads instead of the lookup [dis].
  - The ones that do feed MULE or DS-AI code feed per-camp alert state or a shared combat signal (table below).
- The ~15 player readers are mostly non-AI [dis]:
  - map markers, rain, the road manager, the terrain rebaker, environment and tar effects;
  - bullet audio, lock-on, BT gazers and catchers, delivery, stats, clocks, the camera cache.
- **The likely cause of the unchanged chase is a third "who is the porter" path that no hook covers** [dis]:
  - `GameActorManager` (`*(0x7bbb8c0)`, vtable `0x3e1b408`) vt+0x40 = `0x2f0fe20`. It is a 12-byte leaf:
    `mov eax,[rip→0x7bfcfc8]; mov [rdx],eax; mov rax,rdx; ret`.
  - It returns the porter's GameActorID (0). `0x7bfcfc8` has exactly one reader [dis, verified].
  - Callers: 34 sites in 30 MULE-range functions, and 7 in DS AI, two of them in the visual filter `0x2e5fa40` [dis].
  - The resolver hook catches `resolve(id 0)`, but every stored or compared raw id still names the porter [dis]. Examples:
    - request `+0x68` (`0x2e9fe20`);
    - messages sent to id 0 (`0x22fb870`);
    - the CP combat requests;
    - the stimulus-id test in the visual filter.
  - Per-AI knowledge, keyed by GameActorID, then keeps the fight on the porter [inf].
  - Fix: swap vtable slot `0x3e1b448` for a context-aware getter that writes the stand-in's id in a puppet context [inf].
- Lead not yet traced [dis/inf]:
  - `AIManagerGame` keeps 8 per-player awareness records at `*(0x7c2abc8)+0xca820` (stride 0x108), keyed by the `Player*`
    at `+0x38`. The `GetPlayer*` exports (`0x367e0d0`, `0x367e640`, ...) return seen, heard, threat and identified.
  - A redirected `P` (a stand-in) finds no record there. Who fills these records, and whether MULE or HTN code reads
    them, is the next static question.

## Per-subsystem results that AI or MULE code reads

| Subsystem | What it is | Player fields | Stored result | AI/MULE readers |
|---|---|---|---|---|
| `0x2e19fb0` (from `0x2e10800`) | global "porter situation" bytes | `P+0x520` | bytes `G+0x60d..0x613` (G also `*(0x7bf83c0)`); "porter inside a MULE territory" from `0x2afde50`/`0x2af5110` | only `0x2aac310` (a MULE "porter is away" timer to `MuleMgr+0x7b0`; finds the porter by vt+0x40) [dis]; not engagement [inf] |
| `0x2b21640` MULE manager (`M=*(0x7bf09d8)`) | MULE manager update (the join is `0x2b11bd0`) | `B` flags, `P+0x520` via `0x2b299f0` | `M+0x774` porter-state code 0..4; `M+0x778` the ground point under the porter; `M+0x750` the MULE nearest the porter | `M+0x778` goes to camp alert points (`0x2b62f39`, below); `M+0x750` has non-AI readers only [dis] |
| `DSMuleCPGameActor` vt+0xe8 `0x2b60cc0` (per camp, worker) | camp sensing | `B` bits, the porter's id via vt+0x40 | `CP+0x214` camp alert (3 = alert, 5 = combat) from the pole-scan hit `0x2b62aa0`→`0x2b63680`; alert point `&M+0x778` appended to `(CP+0x158)+0x20`; in combat, `0x2b5fa00` fills the DS AI requests `CP+0x370`/`+0x3f0` with the porter's position and id (`+0x68`) | `DSAIHTNPlannerDaemonGroupMuleCP` `0x2ea3dd0` copies `CP+0x214` into each camp MULE's HTN world state [dis] |
| `0x2e41ca0` (`*(0x7bf9a48)`) | camp phase to mission BGM | none | `+0x48` = max of the registered `CP+0x248` phase bytes | `0x2b614d0` (CP vt+0xe8), `0x2afd1a0`, `0x2afde50`, `0x2e19fb0` [dis]; a shared "in combat" signal [inf] |
| `0x2e168b0` (`*(0x7bf83b0)`) | map and HUD marker registry | `E+0xc8` (and `E+0x54e0` via `0x2e1b460`: crash on a body) | `+0x1208..0x1218` player-position cache; `+0x1220/+0x1228` list of markers within 200 m | HUD `0x3088ab0` only [dis] |
| `0x2e17cf0` (`*(0x7bf83b8)`) | rain and timefall map | position, `B+4` bit 0x40 | `+0x69c8..0x69d8`, `+0x6508` | weather only [dis] |
| `0x2e82cc0` (`*(0x7bfa148)`) | `DSRoadManager` | `B+0x270`(=`P+0x520`), `B+0x390`, `B+4` bit 7 | `+0x5e8` position; list of roads the porter used (`+0x618`) | none in AI [dis] |
| `0x2e834b0` (`*(0x7bfa140)`) | `DSTopographyRebaker` (footpaths) | `E+0xc8`; its typed selector is **`0x4b1acd0`** (`{3,2}`), not `0x4b1acb8` | tile streaming | none [dis] |
| `0x2e41fd0` (`*(0x7bf9a30)`) | `DSEnvironmentManager` (tar, terrain FX) | position at `+0x69d0` | shader params, tar FX | none read `+0x69d0` [dis] |
| `0x2e428a0` (`*(0x7bf9a40)`) | spatial hash grid streaming | none; centred on the camera via `*(0x7bbb8c0)` [inf] | grid cells queried by DS AI (`0x2e87e10`) | AIs near a far remote Sam may lack loaded cells [inf] |
| others (part E) | bullet system (it reports every bullet to the DS AI manager), lock-on, BT gazer and catcher, delivery (chiral bridge), stats, clocks, camera cache, marker distances | camera, `B`, `P+0x520` | non-AI | none [dis] |

The crashes explained [dis]:
- `0x283eaa5` lies in a wrapper the doc's table missed, `0x283ea50`. It dereferences `*(E+0x330)` and then `+0x54d0`.
- Two more missed wrappers: `0x283eac0` (the same dereference) and `0x283eb30` (a world transform).
- The chiral bridge `0x2d03b10` reads `E+0x54c0`, and `0x2e1b460` reads `E+0x54e0`.

## Q2: what makes a MULE engage or chase

- Engagement at camp level comes from `DSMuleCPGameActor` vt+0xe8 (`0x2b60cc0`). That is the per-camp actor update,
  which the lab already wraps [dis].
  - Even inside the wrapped context, its pole-scan alert uses `&M+0x778`, the manager's cached real porter ground point
    (patch site `0x2b62f39`) [dis].
  - Its combat requests carry the porter's id from vt+0x40 [dis].
- There is no manager-level per-frame player-entity cache read by MULE movement [dis].
- The chase follows per-AI knowledge and targets keyed by GameActorID 0, fed by vt+0x40 (the stimulus id test, request
  `+0x68`) [inf]. The resolver hook alone cannot change ids that are stored and compared.

## Q3: wrap or rewrite points

- No subsystem in the manager tick has a per-AI or per-group loop worth wrapping. Their loops run over markers, roads,
  tiles, grid cells or effect positions, with inline bodies [dis].
- Usable points [inf], all of them [dis] locations:
  1. **vt+0x40 slot `0x3e1b448`**. In a puppet context, write the stand-in's GameActorID (or a sentinel that the
     resolver hook maps to the stand-in). This covers all 41 AI and MULE sites.
  2. **CP actor vt+0xe8** (`this` = CP, already a wrapped entry). In it, either:
     - present `M+0x774`/`M+0x778` as the stand-in's state and ground point (one load at `0x2b62f39`: `mov rdx,[M]; add rdx,0x778`); or
     - after it returns, rewrite `CP+0x214`, the `(CP+0x158)+0x20` alert points and the `CP+0x370`/`+0x3f0` requests (`+0x68` id).
  3. **`0x2e41ca0`**: keep puppet camps' `CP+0x248` out of the phase list (registration `0x2e3e130` from CP vt+0xb8 `0x2b3fbf0`).
  4. **`0x2b144c0`** sends message `0x2686633b` to MULEs whose spawn area is more than 750 m from the porter. A puppet camp
     far from the local porter may be despawned or reset [inf]. Gate it for puppet camps.

## Q4: prologue relocation facts [dis, verified]

- `0x2e82cc0`:
  - instructions: `4c 8b dc` mov r11,rsp; `53` push rbx; `48 81 ec 40 01 00 00` sub rsp,0x140;
  - at +0xb: `48 8b 05 5e e3 0d 02` mov rax,[rip+0x20de35e] → **`0x4f61030`**, the /GS `__security_cookie` (initial value `0x2b992ddfa232`); then xor rax,rsp at +0x12.
  - A 14-byte jmp must move 0x12 bytes, re-targeting that rip-relative load. A 5-byte rel32 jmp needs only +0..+0xb (11 bytes) with nothing to fix.
  - `r11` = the entry `rsp` is used later (`[r11+0x10]`, `[r11-0x10]`), so reach the trampoline with a jmp, keeping `rsp` the same.
  - Another rip-relative load sits at +0x24 (`0x7be6318`).
- `0x2e168b0`:
  - instructions: `40 53` push rbx; `41 56` push r14; `48 83 ec 28` sub rsp,0x28; `4c 8b f1` mov r14,rcx;
  - at +0xb: `e8 20 52 00 00` **call `0x2e1bae0`** (rel32; it returns to `0x2e168c0`). That callee is where the live typed read `0x2e1bb52` sits.
  - Then `e8 c8 56 00 00` call `0x2e1bf90` at +0x10, and `48 8b 05` mov rax,[rip→`0x7be6318`] at +0x15.
  - A 14-byte jmp moves 0x10 bytes, re-targeting the rel32 call. Relocated, its return address is no longer `0x2e168c0` (this matters for return-address-keyed frames). A 5-byte jmp needs +0..+8 only.
- For comparison, `0x2e17cf0` has no relative operand in its first 0x15 bytes (part A).

Side fact: `0x2f92fa0` (`0x23c60b0 < 0x2f91ae7 < 0x2f92fdc`, live 936/45 s) is the vt+0xa0 update of
`VehicleGameActorUnit`, `DSVehicleMotorbikeGameActorUnit` and `DSVehicleTruckGameActorUnit`. It reads `E+0xc8` and is
not AI [dis].

---
# Part A: subsystems 0x2e168b0 and 0x2e17cf0 (static, build 13300582)

Tags: [dis] from disassembly, [inf] inferred. RVAs throughout.

## 0x2e168b0: map-object / marker registry tick (singleton *(0x7bf83b0), ctor 0x2e04950)

### Identity
- The ctor 0x2e04950 sets no vtable [dis]. The object is a plain struct about 0x14c0 bytes, guarded by a lock at +0x11f0 (0x1a03f20 = enter, 0x1943a30 = leave) [dis].
- It holds an array of 0x70-byte records: count is the dword at +0x0, the pointer at +0x8 [dis]. Record layout:
  - +0x0 id (dword)
  - +0x4 group/owner (dword)
  - +0x8 qword whose high dword is the kind byte (0x14, 0x0c, ...)
  - +0x10/+0x14 counters
  - +0x1c flags (bit 1 active, bit 2 "always near", bit 3, 0x20/0x40 expire after 3600 or 300 ticks via +0x20/+0x22)
  - +0x28..+0x3f world position, 3 doubles
- Its API, used from about 148 functions across the binary (most of them UI, 0x34a.., 0x30..):
  - add/update record `0x2e09600`/`0x2e138e0` (kind in `r9b`)
  - remove by id `0x2e13bd0`
  - plus `0x2e15d40`, `0x2e09570`, `0x2e07140`, `0x2e0bdf0` [dis]
- The near-player list built below is consumed by `0x3088ab0`, called from `0x3096960`, which is `DSUIMarkerHUDLogic` vtable `0x3e53b50` slot 11 (`0x3e53ba8`) [dis]. So this is the map-marker / HUD-marker registry [inf, strong].

### What it does with the local player
- 0x2e168b0 -> 0x2e1bae0 (typed lookup at 0x2e1bb4d, return 0x2e1bb52) [dis]:
  - Reads `P+0x70` = E, then `E+0xc8..0xdf` (position, 3 doubles).
  - Decrements a timer at +0x1200 by dt. When it expires (reset to 5.0 s) **or** the player has moved more than 10 m (squared distance > 100.0, constant 0x3b93074) from the cached position, it does the following:
    - Caches the player position at **+0x1208/+0x1210/+0x1218** (3 doubles).
    - Rebuilds the **near-player list**: count at **+0x1220**, capacity at +0x1224, pointer at **+0x1228**, 0x28-byte entries `{pos 3 doubles, id @+0x18, 3 @+0x1c, kind byte @+0x20}`, previous count at +0x1230. An entry is added for every active record (flag bit 1) with kind 0x14, or with flag bit 2 and any kind other than 0x0c, that lies within 200 m (squared distance <= 40000.0, constant 0x3e09980) [dis].
- 0x2e168b0 -> 0x2e1bf90 -> 0x2e1a690 -> `0x283ec30` at 0x2e1b460 (entity wrapper) [dis]:
  - This reads `E+0x54e0` (a `DSPlayerEntity`-only part; the `0x7a0`-byte body has none) and then may call 0x2735300.
  - It is a conditional event path inside marker processing.
  - **It would read past the end of a remote body if run in a redirected context**, and is a likely contributor to the crashes when the whole 0x2e108b0 tick is forced [inf].
- 0x2e1a690 -> 0x2e12de0 / 0x2e07eb0 read `B+0x100` (== 2) via `0x283ec70` [dis].
- The rest of the tick is time-based expiry of record flags (+0x1488 timestamp, 5000-tick step) and a pending-removal queue (+0x14b0/+0x14b8) [dis].

### Loops
- Two loops, both over **marker records** (0x70 each), not over AIs or groups [dis].
- The near-player filter loop is in 0x2e1bae0 (0x2e1bcc0..0x2e1be31). The per-record body is inline, so there is no function to wrap.
- The player position is read once, before the loop.

### Readers of the results
- The near list (+0x1220/+0x1228) is read only by:
  - the manager itself (0x2e13bd0 remove, 0x2e1bae0, dtor 0x2e0a85a);
  - `0x3088ab0` (DSUIMarkerHUDLogic) [dis].
- No reader in 0x2a9..0x2b7 or 0x2e4..0x2f2 touches +0x1208..+0x1230 of this object. Method: grep of the 0x2900000..0x2f40000 disassembly, plus every function that loads 0x7bf83b0 [dis].
- MULE/DS-AI functions that do load 0x7bf83b0 only call the add/update/remove API, to register or remove markers:
  - MULE: 0x2aadbd0, 0x2aade30, 0x2aadeb0, 0x2ac20e0 (remove), 0x2af61c0, 0x2b144c0, 0x2b25980
  - DS AI: 0x2e4eeb0, 0x2e4f060, 0x2e602d0, 0x2e61360, 0x2e633a0, 0x2e7cbf0
  - These are scanned or marked enemies on the HUD map [inf].
- They write markers; they do not read a player-relative result [dis].

### Verdict
- It does not decide engagement or the chase target, and caches nothing that MULE code reads [dis/inf].
- **Keep it on the real player:** the 0x2e1b460 path dereferences `E+0x54e0`.

## 0x2e17cf0: weather / timefall rain-map tick (singleton *(0x7bf83b8), ctor 0x2e04fd0)

### Identity
- The ctor stores vtable 0x3e09410 (vtname: `StateObject` base) [dis].
- The object is about 0x6a28 bytes. The neighbouring code holds the shader/param strings `RainyMapTexture`, `RainyMapMask`, `WorldBoundUv2RainyMapUv*` and `RainyCloud*` (0x2e0f1f6..0x2e0f4ae) [dis].
- `0x2e0c3f0(this, &pos)` samples a 2D world grid at a position:
  - grid dims at +0x38/+0x3c, origin at +0x8.., transform at +0x70/+0x80;
  - it returns the rain amount there [dis/inf].
- So this is the rain (timefall) map manager [inf, strong].

### What it does with the local player
- 0x2e17cf0 -> 0x2e1d600 (typed lookup at 0x2e1d63c, return 0x2e1d641) [dis]:
  - Copies `E+0xc8..0xdf` to **+0x69c8/+0x69d0/+0x69d8** (cached listener/player position).
  - Sets **+0x6508** ("forced rain") from:
    - the BT/catcher system 0x7bee060 (0x2a15050, 0x2a088d0 <= 2);
    - or `B+4` bit 6 (0x40) via `0x283ec70`;
    - or +0x6518 bit 0.
  - Then samples the rain map at the cached position (`0x2e0c3f0(this, this+0x69c8)`) and drives the global weather/rain render object `*(0x578c150)` (+0x5b0 intensity, +0x5b4 state 4/5, +0x3a0/+0x3a4, +0x274) [dis].
- Other player reads:
  - 0x2e1d600 -> 0x2e19d10 reads `B+0x90` (16 bytes) via `0x283ec70` [dis];
  - 0x2e1c710 (`0x283ec30`, one-time init when the +0x69f0 resource first loads) [dis].
- 0x2e1c460 (called just before 0x2e1d600) uses the cached +0x69c8/+0x69d0 to place rain-map UVs (0x29a2470) [dis].
- The tick ends by queueing a job (+0x6998, magic 0x7111beef, queue 0x577b780) and a call through 0x7bf83c0+0x5a0 [dis].

### Loops
- No per-AI or per-group loop [dis].

### Readers of the results
- +0x69c8..+0x69d8 is read only inside the weather code: 0x2e18544, 0x2e1c570, 0x2e1db55 [dis; whole-binary grep of `+0x69c8`/`+0x69d0`/`+0x69d8`].
- The `0x69c0..0x69e8` hits at 0x2ab701c, 0x3316d2f and 0x2e4b3xx are on another singleton, `*(0x7bf9a30)` (the 0x2e41fd0 object), not this one. That is outside part A; whoever covers 0x2e41fd0 should look there [dis].
- MULE and DS-AI code (0x2addc90, 0x2b2b406, 0x2e87b6d, 0x2edf59c) call the sampler `0x2e0c3f0` with **their own** positions (for example `*(0x7bf83b8)`, or `*(0x4c73850)` with the actor position from vt+0x18). They do not use the cached player position [dis].

### Verdict
- It is environment and rendering only: rain at the player. It does not decide engagement and has no AI loop [dis/inf].
- Forcing it in a redirected context would only move the rain to the body. The live result agrees: forcing it did not change the chase.

## Prologues (overlaps with Q4)
- 0x2e168b0: `40 53` push rbx / `41 56` push r14 / `48 83 ec 28` / `4c 8b f1` mov r14,rcx / **`e8 20 52 00 00` call 0x2e1bae0** (offset +0xb..+0xf) / `49 8b ce` / `e8 c8 56 00 00` call 0x2e1bf90 [dis].
  - A 14-byte hook would split the call at +0xb.
  - Either relocate the rel32 (+0xb) or hook at the call target 0x2e1bae0 instead.
- 0x2e17cf0: `48 89 5c 24 18` / `55 56 57` / `48 83 ec 60` / `48 8b d9` / `c5 f8 29 74 24 50` / **`48 8b 0d` rip-rel load of 0x7bf6e88 at +0x15** [dis].
  - The first 0x15 bytes are position-independent.

## Caveats
- Call-tree scans followed direct `e8` calls only (depth 4); indirect calls were not followed.
- The reader search used offset greps plus the singleton's users. A reader that receives the manager pointer some other way and uses an unusual register form could be missed.

---
# Part B: 0x2e82cc0, 0x2e834b0, 0x2e19fb0 (static, build 13300582)

Tags: [dis] from disassembly, [inf] inferred. All RVAs.

## 0x2e82cc0 = DSRoadManager update (singleton *(0x7bfa148)) - NOT AI

- Class: ctor `0x2e54a50` sets vtable `0x3e11d38` and inits a mutex named by the string at `0x3e11df0`
  "DSRoadManagerMutex" [dis]. So the singleton is the road (auto-paver) manager [inf from the name].
- Player read 1, `0x2e87e10(this, dt)` (call at `0x2e82dd5`, return `0x2e82dda`): `0x23c60b0(PM,0)` at `0x2e87e86`,
  keeps `B = P+0x2b0` at `[rbp-0x70]` [dis]. The only later use is at `0x2e88a87`: `B+0x390` (state enum,
  compared with 1..4) and `B+4 & 0x80` select the road-render or LOD mode, mixed with the camera position at
  `this+0xe8..0xff` [dis]. The rest of `0x2e87e10` walks road records (`this+0x150`, 0x150 bytes each,
  `this+0x168/0x170` index list) and the singleton `*(0x7bf9a40)` (`0x2e3e4f0`, `0x2e2a150`) [dis].
- Player read 2, directly in `0x2e82cc0` (`0x2e82dda: call 0x283ec70`): `B+0x270` (= `P+0x520`, the player
  position) [dis].
  - If `(B+4 bit 7) && B+0x390 == 5` (probably "on a vehicle": inf), it measures movement from the last position
    `this+0x5e8..0x5ff` [dis].
  - When moved, `0x2e674f0(this, &B+0x270, ...)` returns a road id [dis]. After more than 8 such frames
    (`this+0x600`), the id goes into the list `this+0x618/0x620` ({id, 300.0 s timer}) and
    `0x2cacdd0(*(0x7bf4960), id)` is called [dis]. This is "the porter drove on road N", probably for stats or
    online likes [inf].
  - The position is stored at `this+0x5e8` (3 doubles) [dis].
- Loops: over road objects (`this+0x48` count, `this+0x50` 0x40-byte slots: object, id at `+0x10`, flags at
  `+0x18`; object `+0x340` byte, `+0x100` id), over 0x1c-byte records at `this+0xa0/0xa8`, and over the timers at
  `+0x608/+0x610` and `+0x618/+0x620` [dis]. None is per AI.
- Readers of the singleton `0x7bfa148`: 120 rip refs [dis].
  - Clusters: road code `0x2e7f..0x2e8d`; constructions `0x2c33..0x2c35`, `0x2c68`, `0x2c92`, `0x2ca5`, `0x2cec`;
    UI and network `0x33xx..0x366x`.
  - Single refs in `0x298f`, `0x2a1c`, `0x27b1..0x280e`.
  - No ref falls in the MULE range `0x2a9..0x2b7` or in DS AI/HTN `0x2e4..0x2e7e`, apart from the road code
    itself [dis].
- Verdict: road bookkeeping and rendering. It cannot steer a MULE [inf, strong]. Wrapping it is pointless.

## 0x2e834b0 = DSTopographyRebaker update (singleton *(0x7bfa140)) - NOT AI

- Class: the singleton's ctor `0x2e54f80` (called at `0x2e8bf3d`, stored at `0x2e8bf42`) sets vtable `0x3e115b0`
  and the mutex string `0x3e11788` "DSTopographyRebakerMutex" [dis].
  - It loads resources named `Topo_FootPaths` (`0x3e117d0`), `DownScaleFactor`, `InstancingBuffer`, `Texture` and
    `TextureSampler` [dis].
  - It is the terrain and footpath re-bake (the trails worn by walking) [inf].
- Player read: `0x23c5060(PM, 0x4b1acd0)` at `0x2e837bb`. Note the selector is **`0x4b1acd0`** (`{3, 2}`), not
  `0x4b1acb8` [dis].
  - Check that the typed hook treats this selector as "the local player" (it returned `P` live, so it is
    presumably local) [inf].
  - It then takes `E = P+0x70` and copies `E+0xc8..0xdf` (the entity position) into a stack buffer [dis].
  - The position is used by `0x141ddbd20` (a world data or texture query with `r13` from `0x141ddce10`) and by
    `0x2e60e40(this, dt, &pos)`, which streams topography tiles around it (`this+0x8e8` list) [dis].
- Everything else in the function (`0x2e834b0..0x2e846d5`) is textures, instancing buffers and job-queue
  submission [dis]. No AI loop.
- Readers of `0x7bfa140` outside its own code [dis]:
  - `0x2a01695`, `0x2ad618a` (`0x2e59bc0`, registering a footprint source and keeping the handle at `+0x40` /
    `+0x1e0`);
  - `0x2a6bd3d`, `0x2a751e2` (`0x2e63da0`, release);
  - `0x2d07..0x2d0a` (bridges and structures).
  - These deform terrain or footpaths for objects. They are not results that AI reads [inf].
- Verdict: graphics and terrain only. It cannot decide a chase [inf, strong].

## 0x2e19fb0 = per-frame "porter situation" flags on the game object (this of 0x2e10800) - not a chase decider

- `this` is `[rsi+0x38]` at `0x263ea08` (the same object for `0x2e10800` and `0x2e108b0`) [dis].
- Each frame it clears `this+0x60d..0x613`, then (unless `*(0x7be6318)+0x44c != 0` or `0x324f080` says skip) [dis]:
  - `this+0x60d` = `MuleMgr(*(0x7bf09d8))->0x2afde50(0)` [dis].
    - `0x2afde50` reads `B+0x270..0x2ab` (the player position block) and loops the MULE camp actor ids
      (`mgr+0xe0`, count `+0xd8`).
    - It resolves each through `DSGameActorManager` (`*(0x7bbb8c0)`, `0x22fb870` / `0x22fa980`) and tests the
      position against the camp area (shape hash `0x595542ba`).
    - It returns "porter inside some MULE territory" [dis/inf].
    - With `dl=1` and `*(0x7bf9a48)+0x48 == 8` it returns true [dis].
  - `this+0x610` = `this+0x611` = `MuleMgr->0x2af5110(&P+0x520, 0)` (the `P+0x520` read via `0x283ecb0`; the live
    return address is `0x2e1a02c`) [dis].
    - `0x2af5110` -> `0x2af4f50(mgr, pos, 0, 0x595542ba, ...)` is the same territory test on a given point [dis].
    - `+0x611` is cleared again when a streamed object (`*(0x7c0aff8)+0xa8`, id `0x3c`) `+0x2a > 1` or
      `0x33a98a0 != 0x294` (an area or layer check) [dis].
  - `this+0x60e` = `*(0x7bee060)->0x2a15050()` [dis].
  - `this+0x60f` = `B+0x3a0 < k` or `B+4 bit 14` or `*(0x7bf9a48)+0x48 in 1..3` [dis].
  - `this+0x612`, `+0x613` = two flag lookups `0x246f260(0x7bcf6b8, 0x810f951 / 0x46a887f)` [dis].
- These are single global bytes about the porter: "in a MULE territory", "on a road or in a BT area" and so on.
  They are probably consumed by music, HUD or "danger zone" state [inf].
- It does not write per AI or per group, and it does not touch any MULE object (the MULE manager calls are const
  queries that return a bool) [dis].
- Readers of `+0x60d..+0x613`: see the scan result appended below.

## Q2/Q3 for this part

- None of the three decides that a MULE engages or chases, and none caches a player position or entity that MULE
  movement or HTN reads [dis/inf].
  - DSRoadManager caches the player position at `0x7bfa148 -> +0x5e8` (road code only).
  - The topography rebaker keeps it on the stack.
  - `0x2e19fb0` keeps only bool flags on the game object.
- This matches the live result: forcing `0x2e834b0` and `0x2e19fb0` into the redirected context did not change the
  chase.
- No per-AI or per-group loop exists in any of them, so there is nothing to wrap per member.
  - Rewriting the `0x2e19fb0` flags per puppet makes no sense: they are global "porter" bits.
  - `0x2e82cc0` and `0x2e834b0` should stay on the real player. Do not force them (needless risk; the road
    manager's `B+0x390` mode would be the remote's).
- Prologue `0x2e82cc0` (Q4 facts) [dis]:
  - `4c 8b dc` `mov r11,rsp`
  - `53` `push rbx`
  - `48 81 ec 40 01 00 00` `sub rsp,0x140`
  - `0x2e82ccb: 48 8b 05 5e e3 0d 02` `mov rax,[rip+0x20de35e]` -> `0x4f61030` (the `__security_cookie`), ending
    at `0x2e82cd2`
  - `48 33 c4` `xor rax,rsp`
  - A 14-byte patch must relocate `0x2e82cc0..0x2e82cd2` (18 bytes) and re-target the rip-relative load (absolute
    `0x144f61030`).
  - The function also uses `r11` (= entry rsp) for saves at `[r11+0x10]`, `[r11-0x10..-0x48]`. Those are
    rsp-relative, so they are fine in a trampoline as long as rsp at the copied `mov r11,rsp` equals the entry rsp.

## Appendix: readers of the 0x2e19fb0 flags (game object, also global `*(0x7bf83c0)`)

- The object `0x2e19fb0` writes into is also reached through the global `0x7bf83c0` [dis]: `0x2e1fb7c` loads it
  and tests `+0x612`/`+0x613`.
- All 17 readers found go through that global [dis]: a byte-opcode scan of disp32 `0x60d..0x613` in `.text`, plus
  the instructions after each of the 359 refs to `0x7bf83c0`.
- Getters [dis]:

  | getter | returns | callers |
  |---|---|---|
  | `0x339dfa0` | `+0x60d` "porter inside a MULE territory" | `0x2aac428` |
  | `0x339df80` | `+0x60e` | `0x2aac440`, `0x27486c9` |
  | `0x339df50` | `+0x60e \|\| +0x60f` | `0x2aac458`, `0x33fec74`, `0x34056e6`, `0x3405813`, `0x3420145` |
  | `0x329ee40` | `+0x611` | `0x2f3a852` |

- Inline readers [dis]: `0x33cc546` (`+0x60d/e/f`), `0x334b896` (`+0x612/3`), `0x34056fa`/`0x3405826`/`0x3420155`
  (`+0x610`), `0x30356d3` (`+0x612`). The `0x33xx..0x342x` readers are presumably UI, HUD or sound gates [inf].
- **The only MULE-range reader** is `0x2aac310(actor, out float[2])` [dis].
  - It gets the porter's GameActor through `DSGameActorManager` vt+0x40 (local actor id), then `0x22fa980`, and
    measures the distance from `actor` (vt+0x18 position).
  - It returns `FLT_MAX`, i.e. "off", when the porter is in a MULE territory (`+0x60d`), when `+0x60e` or `+0x60f`
    is set, and in several game-state cases. Otherwise it returns two tuning floats.
  - Callers: `0x2aa4d08` (`0x2aa4cd0`) and `0x2ae23f8`. Both first look the actor up in `*(0x7bf4960)`
    (`0x2c57350`), then feed the floats to `MuleMgr+0x7b0` (`0x2afc3e0`) [dis].
  - It looks like a far-from-porter timer for MULE-held cargo or the MULE post (`0x7bf4960` is also the target of
    the road manager's `0x2cacdd0`) [inf].
  - It is not engagement. It gates on the porter being away from MULE territory, so a chase in progress is not
    driven by it [inf].
- Side finding: `0x2aac310` reaches the porter through the GameActor manager's vt+0x40 (local player actor id), not
  through `PM` [dis]. Id 0 in the context resolver already covers it, if vt+0x40 returns 0 [inf].

---
# Part C: MULE manager (*0x7bf09d8) and DSMuleCPGameActor vt+0xe8

Static only, build 13300582, RVAs. [dis] = read from disassembly, [inf] = inferred.

## A third "who is the porter" path: GameActorManager vt+0x40

- `GameActorManager` = `*(0x7bbb8c0)`, ctor `0x2f04680`, vtable `0x3e1b408` [dis].
- vt+0x40 = `0x2f0fe20`: `*out = *(u32*)0x7bfcfc8; return out` [dis].
  - This is "the local player's GameActorID", the porter's id `0`.
  - `0x7bfcfc8` has exactly one rip-relative reader, `0x2f0fe22`. Everyone goes through vt+0x40 [dis].
- It does not touch `PM`, so the `0x23c60b0`/`0x23c5060` hooks never see it [dis].
- Callers in the MULE range: 34 call sites in 30 functions. They include the manager subs `0x2b144c0` and `0x2b22fc0`, the
  CP actor's `0x2b38540`, `0x2b5d850`, `0x2b5fa00`, `0x2b60cc0` and `0x2b61fe0`, `0x2b26320` (4 sites) and
  `0x2afa1c0`. Callers in DS AI: 7 sites, including 2 in the visual filter `0x2e5fa40`, and `0x2e81440`, `0x2e858d0`,
  `0x2ea0ce0` and `0x2ea3100` (2) [dis].
- The usual pattern is `id = vt40(); A = resolver 0x22fa980(id); pos = A->vt+0x18()` [dis].
  - The hooked resolver (id 0 in context) covers the resolve.
  - Every place that keeps or compares the raw id still names the porter. Examples: `0x2e9fe20` stores it at request
    `+0x68`, and messages go to id 0 through `0x22fb870` [dis].
  - To redirect this path, also hook `0x2f0fe20`. It is a 12-byte leaf, best patched through the vtable slot
    `0x3e1b448`. In context it should return a stand-in id [inf].

## 1. MULE manager M = *(0x7bf09d8) (ctor 0x2aedb60, 0xc50 bytes)

The manager's update is `0x2b21640(M, dt)`, called from `0x2e109ee`. Its join is `0x2b11bd0(M)` (from `0x2e10ace`): it
waits for the job started at the top of `0x2b21640` [dis].
- `0x2b21640` first queues a job on `M+0x80`/`M+0x88` (`0x1a06140`, queue `0x577b780`); `0x2b11bd0` waits for it.
- The strings near it are `DSMuleManagerUpdatePickableBaggage::Semaphore`, `GetGameActorByIdJob::Semaphore` and
  `DSMuleManager::GetGameActorByIdParallel` [dis].
- The job body (vtable `0x3dba130` -> `0x2b99370`, `0x2b99e30`) resolves actor ids on a worker. It makes no `PM`
  lookup [dis].
- `0x2b11bd0` has no player read at all [dis].

What `0x2b21640` does, in order [dis]:
1. `0x2b21ca0(M+0x7b0, dt)`, `M+0x1b0` cleanup, an `M+0x770` timer (fires event `0x1897a1a9`), then `0x2b2a0f0(M)`
   and `0x2b224d0(M)`. None of them reads the player (no `PM`, vt+0x40 or id-0 use).
2. **Truck-in-camp loop.**
   - It takes every type-16 actor (VehicleTruck) in the current area (`0x22fa840(GAM,0x10)`, filtered on
     `+0x1a4 == *(0x7ae90e8)+0x48`).
   - For each camp id in `M+0xe0[M+0xd8]` (u32 GameActorIDs, the MULE CP actors), it runs
     `0x2b42ab0(campActor, truckPos)`.
   - It sets truck `+0x198` bit `0x80000` when the truck is inside a camp. No player read.
3. **`0x2b299f0(M, dt)`: the only `PM` read** (`0x23c60b0` at `0x2b29a3c`, return `0x2b29a41`). With `B = P+0x2b0`:
   - It sets `M+0x774` (u8) = 1 when `B+0` bit 24 or `B+4` bit 25 is set, 2 when only `B+4` bit 11 is set, and 3 when
     byte `B+0x3cc` or `B+0x3cd` is set.
   - Otherwise it raycasts (`0x1c20ce0`, filter `0x10`/`0xff`) from `B+0x270..0x280` (= `P+0x520`, the player's
     position) + (0,0,3) to + (0,0,-4).
     - On a hit, it stores the hit point in `M+0x778..0x78f` (3 doubles) and `M+0x774` stays 0.
     - On a miss, `M+0x774` = 4.
   - So `M+0x774` is "the porter's state for camp scans" and `M+0x778` is "the ground point under the porter" [dis/inf].
4. `M+0x740` timers (5 floats) count down.
5. `0x2b144c0(M, 750.0)`, unless `0x3409690(*0x7c0d6c0, 2)` returns true. **Far-from-porter cleanup.**
   - It gets the porter's id (vt+0x40), resolves it and takes his position.
   - It walks the MULE records `M+0x38[M+0x30]` (record `+0x70` state in {3,4}, `+0x20` = actor id, actor `+0x124`
     bit 20).
   - Each record's spawn-area centre is `0x2c5ba60(*0x7bf4960, pos)` `+0x40..0x50`. When it lies more than 750 m from
     the porter, the MULE actor gets message `0x2686633b` (`0x22fba80`). The count goes to `0x2e09570(*0x7bf83b0, n, -200n)`.
   - [inf] A puppet camp far from the local porter is retired by this, whoever it fights.
6. **Per-camp loop.**
   - Only when GAM vt+0x50 returns true. For each id in `M+0xe0`, it calls `0x2b5eb50(CP, 0)`.
   - That reads only `CP+0x214`/`+0x220` and calls `0x2b5c4f0(*(CP+0x250))`. No player [dis].
7. The `M+0xc38[M+0xc44]` 0x18-byte timer entries.
8. **`0x2b22fc0(M)`: nearest MULE to the porter.**
   - Porter position via vt+0x40, the resolver and vt+0x18.
   - Over the records `M+0x38[M+0x30]` it keeps the closest MULE actor that passes `0x2aac870()==1`, `!(+0xea4&1)`,
     `+0xea0==1`, `!(+0x128&8)`, `0x2ab1550` and `0x2aac230()==0`. It stores it in `M+0x750` [dis].
   - The only reader is the getter `0x2afa1c0` (it also returns the distance to the porter). Its callers are `0x282c970`,
     `0x289bed0` and `0x28c1690`, all outside the MULE and DS AI ranges, so probably player-side UI or sound [dis/inf].
   - Not chase input.
9. `0x2eefea0(0x7bfbfb8)`, then the debug path `0x2b000b0`.

### Readers of M+0x774 / M+0x778 [dis]
- Byte-pattern and `+0x77x` scans of the code: `M+0x774` is read at `0x2b29d0e` (fn `0x2b29c70`, a sound or announce
  object, bool) and at `0x2b62c6b` (**CP actor `0x2b62aa0`**). `M+0x778` is read only as a pointer, `&M+0x778`, at
  `0x2b62f39` in `0x2b62aa0`.
- Nothing in DS AI or HTN (`0x2e4..0x2f2`) reads them.

## CP actor: DSMuleCPGameActor vt+0xe8 = 0x2b60cc0 (this = CP, the camp)

The sub-object `S = CP+0x158` (`[S] = CP`) holds the camp's scan and intrusion state [dis]:
- `0x2b5d850(S, dt)` (call at `0x2b60d4c`): the **territory test.**
  - Porter position via vt+0x40, the resolver and vt+0x18.
  - `0x2b3bbc0(CP, pos)` is compared with the radius `CP+0xc0`, then with the shapes `CP+0x9b0 -> +0xe0[]`
    (`0x1d71e70`).
  - Inside, it calls `0x2b62700(CP,1)`.
  - `S+0xc` is the intrusion state: 0 outside, 1 inside, 2 cooling, 3 alerted. `CP+0x58c` bit 7 is "porter inside"; it
    drives `0x2becc70` on `*0x7bf3b88` (music or ambience) [dis/inf].
  - With MULEs counted by `0x2ab1490`, it calls `0x2b5af70(S, pos(id 0))` and sets `S+0x54` = 5.0 [dis].
- `0x2b62aa0(S, dt)` (call at `0x2b5dd59`, the `PM` read `0x2b62af1`): the **pole-scan wave.**
  - The waves are `S+0x28[S+0x20]`, 0x80-byte entries updated by `0x2b5df80`. The wave radius is `S+0x30`, the last
    position `S+0x38` and `S+0x60`.
  - When `P+0x520` lies inside the wave and outside the camp skip test `0x2b3abe0`, it branches on **`M+0x774`**:
    - **0**, with `B+0` bits 13 and 26 clear: it messages actor 0 (`0x22fb870`, `0x5fd1c628`/`0x360ddd3e`).
      - It calls **`0x2b63680(S, &M+0x778, 0)`**.
      - It posts a ping effect at `P+0x520` (object vtable `0x3dbef48` -> queue `*0x4f6cf40`), then
        `0x2b5b400(*0x7ae8700, CP+0x520, P+0x520)` and `0x2b5ad20(CP,0)`.
      - It tags type-0x21 actors (`+0x118&1`) with message `0x7e6e662f`.
    - **3**: event `0x2dc4d22f`, `0x2b5ad20(CP,1)`, then **`0x2b38a40(CP, &P+0x520)`**.
    - **1 or 2**: `0x2b5ad20(CP,1)` and the ping at `CP+0x530`.
    - **4**: the event only.
  - It then scans type-9 actors and the `*0x7bf4960` type-0xf objects (`0x2d039a0`) inside the wave
    (`0x2b5a870`) into the "detected" set `CP+0x510` (cargo) [dis].
- `0x2b63680(S, pos, f)`: the **camp alert.**
  - It sets `S+0xc` = 3 and moves the camp alert level `CP+0x214` (and `+0x210`) to 3.
  - It appends an alert point (`pos`, de-duplicated by radius) to the `S+0x20` list (`0x2b378c0`), sets `S+0x84` = 1 and
    broadcasts through `*0x7c0afd8` (`0x33bacf0`) with `CP+0x8` [dis].
  - **The alert point is `M+0x778`, the ground point under the real porter computed outside any context**, even when
    `P` was redirected for the in-wave test [dis].
- `0x2b5fa00(CP, dt)` (call at `0x2b60ef5`): when `CP+0x214 == 5` (combat).
  - It takes the porter's position from `resolver(0)` (a literal 0, not vt+0x40) and the `B` bits 13 and 26 from the
    `PM` lookup, and measures his distance to the camp `CP+0x290` and to the camp MULEs `CP+0x4c8[CP+0x4c0]`.
  - It fills two DS-AI requests with `0x2e9fe20`:
    - `CP+0x370` (kind `0x56`): position = the porter, **target id = vt+0x40 = the porter**;
    - `CP+0x3f0` (kind `0x59`): position from `0x2b564c0`, target id = the porter.
  - These are updated by `0x2ea0ce0`, the same DS AI updater that `CP+0x270` uses [dis]. Their meaning (camp-level
    look, aim or announce) is unknown [inf].
- `0x2b38540` (CP+0xe8 call `0x2b60d58`) and `0x2b61fe0` (`CP+0x208` sub-object): porter position via vt+0x40 for
  distance tests (`0x2b42830`) [dis].

### Who reads camp state
- `DSAIHTNPlannerDaemonGroupMuleCP` (vtable `0x3e14600`, +0x40 = `0x2ea3dd0`): `daemon+0x28` = CP id, `+0x30` = the
  cached CP actor.
  - It reads `CP+0x214` and maps it through the symbol table `0x7bfb2c8..0x7bfb320` into the planner world state
    (`0x25d6a10` on `daemon+0x8`).
  - It also pushes counts of the camp MULEs (`CP+0x4c8`, `0x2ab1490`, `+0x368`) and `CP+0x120`/`+0x124` through
    `*0x7bf29b8` [dis].
  - So the camp alert level is HTN input for every MULE of the camp. No position goes through it [dis].
- `DSAIHTNPlannerDaemonGroupFollowerZone` (vtable `0x3e18ba0`, +0x40 `0x2ef4ad0`) reads `CP+0x214` too (4 and 5) [dis].
- `CP+0x214` is also read at `0x2ab8ed0` (from `0x2ae75e0`) and `0x2afd130` (from `0x2b64307` and the HTN `0x2ed8c77`)
  [dis].

## 2. Does this area decide the chase?

- The manager stores no per-MULE target and no chase position [dis].
- Its only player-derived results are:
  - `M+0x774`/`M+0x778`, the porter's state and ground point, read only by the camp scan;
  - `M+0x750`, the nearest MULE, read only by non-AI code;
  - the 750 m retire messages.
- So forcing `0x2b21640` alone into the context could not move a chase. That matches the live result [inf].
- The camp level does feed the MULEs:
  - Scan hit -> `0x2b63680` -> `CP+0x214` = 3 plus an alert point = `M+0x778` (real porter) -> the GroupMuleCP daemon
    -> HTN.
  - Combat (`CP+0x214 == 5`) -> `0x2b5fa00` writes requests whose target id is the porter, by id.
  - This drives alert, search and investigate, not a GameActorID-keyed fight [inf].
- A MULE already fighting (`CombatID` 1 then 3) most likely keeps its target from per-AI knowledge or a GameActorID
  target. The id comes from the visual filter or stimulus, or from vt+0x40 directly in `0x2e5fa40`, `0x2e81440`,
  `0x2e858d0`, `0x2ea0ce0` and `0x2ea3100`. These are outside part C, but vt+0x40 is the unhooked path [inf].

## 3. Loops and wrap points

- In `0x2b21640` there is no per-MULE loop worth wrapping:
  - the camp loop (`0x2b5eb50`) does not read the player;
  - the MULE-record loops in `0x2b22fc0` and `0x2b144c0` compute single global values.
- **Per-camp wrap.** `DSMuleCPGameActor` vt+0xe8 (`0x2b60cc0`, `this` = the CP actor) already runs per camp and holds
  every player read listed above.
  - In the CP's context, also substitute `M+0x774`/`M+0x778`. Write the stand-in's state and ground point there around
    the call and restore them after, on the same thread, since the manager tick runs on main [inf].
  - Or patch the single use at `0x2b62f39` (`mov rdx,[0x7bf09d8]; add rdx,0x778`) to use a stand-in ground point.
  - And hook vt+0x40 (`0x2f0fe20`): it is the porter-id source in `0x2b5d850`, `0x2b5fa00`, `0x2b38540` and
    `0x2b61fe0` [dis/inf].
- **Rewrite after the fact.** Per camp, `CP+0x214` (alert level), the `S+0x20` alert-point list (entries `+0..0x17` =
  position), and requests `CP+0x370`/`CP+0x3f0` (`+0x20` position, `+0x68` target id) can be rewritten for a puppet camp
  after `0x2b60cc0` returns [dis/inf].

---
# Part D: the DS AI manager singleton updates 0x2e41ca0, 0x2e41fd0, 0x2e428a0 (static, build 13300582)

Tags: [dis] read from disassembly, [inf] inferred. Method: kit `dis.sh`/`callers.py`/`pe.py`/`vtname.py`, `xref`, and a
whole-binary direct-call graph built from `.pdata` with chained unwind fragments merged into their parent
(`scratchpad/D/cg.py`, `D/walk.py`). The walk follows direct calls only (not vtable calls), to depth 5.

## Summary

None of the three makes a MULE engage or chase anything, and none of them keeps a player position or entity that MULE
movement or HTN code reads.
- **0x2e41ca0** is the mission BGM (music) phase aggregator. It never calls a player lookup.
- **0x2e41fd0** is the `DSEnvironmentManager` update (tar or catcher terrain effects). It reads the player for render
  and effect purposes only.
- **0x2e428a0** streams a hashed spatial grid used by DS AI code. It is centred on a camera or streaming-focus
  position, not the player lookup.

One weak global coupling to MULE code exists through the BGM phase (see 0x2e41ca0).

## 0x2e41ca0, this = *(0x7bf9a48): mission BGM phase aggregator

- Object: 0x60 bytes, vtable 0x3e08ce8, built in 0x2e0d7a0 (store at 0x2e0d81d) [dis].
- Work: under a lock (`this+0x20`), takes the **maximum** of a list of `byte*` entries (`this+0x10` count, `+0x18`
  items; each entry's first byte is a phase) [dis]. Some remapping follows: if the maximum is in 6..13 and any entry is
  1..5 or 14, the maximum becomes 14 or 15 [dis].
  - If it differs from `this+0x48`, it posts `MsgMissionBgmPhaseChanged` (vtable 0x3e0e000) to the bus at
    `*(0x7c0afd8)` and stores the new phase in **`this+0x48`** [dis].
  - It also tracks a `DSSdWeatherClearsUpMusicLogoIsPlaying` flag (`this+0x58`) from a time window [dis].
- No local-player read (direct-call walk: 0 paths) [dis].
- Entries come from `DSMuleCPGameActor`:
  - vt+0xb8 (`0x2b3fbf0`) registers `actor+0x248` via `0x2e3e130` at 0x2b3fdad [dis].
  - `0x2b39340` removes it via `0x2e41c20` at 0x2b39373 [dis].
  - So the list holds per-camp (MULE CP) alert phases [inf].
- **MULE readers of the global phase `+0x48`:**
  - `0x2b614d0`, called from `DSMuleCPGameActor` vt+0xe8 at 0x2b60d68, copies it to `[rbx+0x24]` and branches when it
    is in 6..13 [dis].
  - `0x2afd1a0` and `0x2afde50` both read the player position `B+0x270` (= `P+0x520`). They return true at once when
    the phase is 8 [dis].
    - `0x2afd1a0` is called from 0x2b64327 and 0x2ed8c87; `0x2afde50` from 0x2e1a01c (subsystem 0x2e19fb0) and 0x2748697
      [dis].
    - They are probably "is the player in or engaged by a MULE area" tests [inf].
  - `0x2e19fb0` reads `+0x48` at 0x2e1a0f1 (phase 1..3 test) [dis].
- **Meaning for multi-Sam:**
  - The phase is the maximum over all camps and is global [dis].
  - A puppet camp in combat raises it to the combat value for every camp, and so does a real camp fighting the porter.
    Then every caller of `0x2afd1a0`/`0x2afde50` takes the phase-8 short-cut [dis/inf].
  - This is a "some camp is in combat" signal. It does not choose a target [inf].
  - Per-puppet rewrite: the per-camp byte at `actor+0x248` is the input. To isolate puppets, keep puppet camps out of
    the aggregate: skip `0x2e3e130` for a puppet actor, or zero its byte while 0x2e41ca0 runs [inf].

## 0x2e41fd0, this = *(0x7bf9a30): DSEnvironmentManager update (tar or catcher environment)

- Object: 0x6b80 bytes, built by `0x2e25de0` (vtable 0x3e0e0e8; string `DSEnvironmentManager::TarEffect` at 0x2e2624a),
  allocated in 0x2e4dd10 (store at 0x2e4dd4e) [dis].
- The name is [inf] from that string and from the shader-parameter names below.
- Call sequence:
  - `0x2e49f50`
  - when `*(0x7be6318)+0x44c != 0` or `0x324f080()` is true: a tail jump to `0x2e4b2a0` only
  - otherwise: `0x2e45460`, `0x2e4a050`, `0x2e44b00`, `0x2e45010`, `0x2e4a280`, `0x2e4c5c0`, then timer arrays
    (`+0x2f60` ×4, `+0x3070` ×4, each with an effect handle), `0x2e47f00`, `0x2e2fd30`, `0x2e302a0`, `0x2e45e50`,
    `0x2e48e30`, `0x2e43de0`, 128 records at `+0x4ea0` (stride 0x30; flag `+0x88` bit 8 toggles `0x141c6b0e0`/`0x141c6af30`),
    `0x2e4c100`, four fade timers (`+0x66f4..+0x6790`), `0x2e49390`, `0x2e4b2a0`, and eight effect slots `+0x6b78` placed
    at positions from `*(0x7be7980)+0x10348` [dis].
- Local-player reads (direct-call walk, all paths) [dis]:

  | Site | Function | Reads | Writes / uses |
  |---|---|---|---|
  | `0x2e4b329` (`w_B`) | `0x2e4b2a0` (tar terrain effect) | `B+0x270..0x287` = `P+0x520`, player position | **caches it at `this+0x69d0..0x69e7`**. If bit 9 of `*(0x7bf6e88)+8` is set it uses `0x26eb200` instead (typed lookup, then `P+0xd0`: camera or attached transform [inf]). It is blended into the `DS_TerrainEffect0_Position_X/..` shader values (strings at 0x3e0e138..0x3e0e198) and a `DSCatcherTarActive` flag (0x3e0e120), and drives the tar objects `this+0x69c0` and `+0x69c8` (`0x2acf760`, `0x2aceca0`, `0x2acff60`, `0x2ad0420` …) |
  | `0x2ae042a` (typed) | `0x2adff10(this+0x69c0)`, called at 0x2e4b850 | `P+0xd0` → `+0x428` comp → `+0x60` → `+0xa0` position | tar object update [dis] |
  | `0x2e4c201` (`w_ent`) | `0x2e4c100` | `E`, `E+0xc8` position, tested by `0x32d5c40(*(0x7c09770), pos)` (a region test [inf]) | list `this+0x68b0` of `{entity, seconds, seen}`. It holds the player and every item of the **MULE manager list** (`*(0x7bf09d8)+0x30/+0x38`; item `+0x8` = entity+0x20, `+0x28` = position) that is inside the region. Past a threshold it spawns effect id 0x17a (`*(0x7beb0f8)`, `0x298bde0`) at that entity's position [dis] |
  | `0x2e4c959` (`w_ent`) | `0x2e4c890` (from `0x2e4c5c0`) | `E+0xc8..0xdf` | the same pattern with effect 0x17c and list `+0x68c0`. The test is against 16 spheres at `this+0x2660` (stride 0x90, centre, radius `+0x10`, active `+0x40` bit 0), for the player and the MULE manager items [dis] |

- Who reads the cache: a scan for disp32 `0x69d0` finds only environment-manager code (`0x2e344e0` at
  0x2e34569..0x2e345cc, `0x2e4b2a0`, the constructor). The other hits are unrelated structures (byte flags at
  `+0x69d0`). **No MULE or HTN reader** [dis, displacement scan].
- No per-AI decision. The MULE-manager loop in `0x2e4c100`/`0x2e4c890` only spawns environment effects at MULE
  positions [dis].
- The research doc's "+0x6790" is one of the four fade timers here (`+0x6784/+0x678c/+0x6790`) [dis].
- Conclusion: render and effect state only (tar effects follow the local Sam). It does not change engagement [inf].

## 0x2e428a0, this = *(0x7bf9a40): streaming of an AI spatial hash grid

- Object built by `0x2e4e410` (vtable 0x3e0e268; store at 0x2e4e545) [dis].
- Work:
  - Loads a resource (`0x298dcf0`, from `*(0x7c309a8)+0x220`) into `+0x40` on first use [dis].
  - Drops unused cells: list `+0x28/+0x34` of 12-byte keys into a cell array `+0x10`, stride 0x28 [dis].
  - Gets a focus position from `*(0x7bbb8c0)` (vt+0x48, then vt+0x18) [dis]. The same object is ticked with `dt` from
    0x2e10980 (vt+0x10) [dis]. It is a camera or streaming-focus provider [inf].
  - Builds an AABB around that position from constants (0x3bfe370, 0x3e0e710) and streams in the cells it covers
    (`0x299c9d0`, `0x299d5b0`, `0x299de20`, `0x2e49090`) [dis].
- No player lookup (walk: 0 paths) [dis].
- Readers are DS AI code, through accessors `0x2e3e4f0` (cell lookup by a crc32 key) and `0x2e2a150`/`0x2e3ebf0`:
  - `0x2e5ee50` (next to the visual filter);
  - `0x2e6ba00`, `0x2e79a40`, `0x2e80e20`, `0x2e6ff50`, `0x2e5a4e0`;
  - `0x2e87e10`, the function that 0x2e82cc0 calls, which holds the `0x23c60b0` site 0x2e87e8b [dis].
- What the grid holds (cover, navigation or areas) is not identified [inf].
- **Meaning for multi-Sam:** grid data is streamed only around the local focus, so an AI near a far remote Sam may
  query cells that are not loaded [inf]. This is not a target choice. To cover a remote Sam, the grid would need extra
  focus points [inf].

## Q3: loops that could be wrapped

- 0x2e41ca0: the loop is over camp phase bytes (no `this` per member). Rewrite the input instead: keep puppet camps
  out (do not register `DSMuleCPGameActor+0x248` via `0x2e3e130`, or mask it during 0x2e41ca0) [inf].
- 0x2e41fd0: the only member loops are over `*(0x7bf09d8)` items in `0x2e4c100`/`0x2e4c890`. Their bodies are inline
  (no call per member), and they only spawn effects. Nothing to wrap for AI purposes [dis].
- 0x2e428a0: no per-AI loop; the loop is over streaming cells [dis].

## Side findings (outside the three, for the parent)

- **More local-player wrappers missed by the doc's table** [dis]:
  - `0x283ea50` = `*(*(E+0x330)-0x20 + 0x54d0) - 0x20` then `+0x270`;
  - `0x283eac0` = the same component without `+0x270`;
  - `0x283eb30` = `0x23c5e20(P)` world transform (`+0xc8..+0x100`).
  - All three call `0x23c60b0(PM,0)`, so the hook catches them.
  - `0x283ea50`/`0x283eac0` dereference `E+0x330` and then `+0x54d0`, which are DSPlayerEntity-only. **Crash site
    0x283eaa5 is inside 0x283ea50**, which explains the BT crash (`0x283eaa5 < 0x26e0430 < 0x26c1eb0`) when the body
    is handed out [dis].
  - `0x2e42610` (on `*(0x7bf9a58)`, called from 0x2e10d51, not from 0x2e108b0) calls `0x283eac0` twice [dis].
- **AIManagerGame keeps per-player records:** its `GetPlayer*` exports (thunks 0x367dcf0.. → `0x367e0d0`, `0x367e640`…)
  search `*(0x7c2abc8)+0xca820`: 8 records, stride 0x108, keyed by the player pointer at `+0x38`. They return `+0x101`
  and similar (threat or seen state) [dis].
  - These are per-player AI-awareness records ("seen", "heard", "threat level", "identified") and may be the real
    "AIs vs player" store [inf].
  - Worth following (who fills them, keyed by `P`) [inf].

---
# Part E: the remaining player-reading subsystems (static, build 13300582)

Quick classification of the non-DS-AI subsystems seen reading the local player during a MULE fight. RVAs throughout.
Names come from the type descriptors passed to the allocator `0x19f12f0` (name pointer at descriptor+0x40) or from
earlier lab notes (gazer and catcher managers). Tags: [dis] from disassembly, [inf] inferred.

Two player helpers used below [dis]:
- `0x23c5e20(P)` / `0x23c5ea0(P)` lock `P+0xf8`, take the top of the stack `P+0xf0` (count `P+0xe8`, stride 0x18), and
  return `item-0x20`. The returned object has a position at `+0xc8..+0xdf` and a 3x3 at `+0xe0..+0x103`. This is
  almost certainly the player's **active camera** (an entity on a camera stack), not the porter body [inf].
- The typed selector `0x4b1acd0` (`{3,1,2,..}`, used by `0x3460020`) differs from the usual `0x4b1acb8` [dis].

| Subsystem (caller in tick) | What it is | Player read | Writes/keeps | Loop over AIs? | MULE engage/chase? |
|---|---|---|---|---|---|
| `0x29404e0` on `*(0x7beb100)` (`0x2e10baa`) | weapon-area world-object manager: three saved lists (`+0x8/+0x18/+0x28`, saved by `0x294aa50` via the save dispatcher at `0x2e1e45d`), items at `+0x60` stride 0x80 with a kind byte `+1` (0x33, 0x13); uses `DSWeaponSystem` `*(0x7beb0f8)` [dis]. Name not found | `0x29445bb`: `P` -> camera -> `+0xc8..+0x100` (pos + rotation) copied to the stack in `0x2944470` [dis] | camera transform used locally (distance sort / LOD) [inf] | its own items, not AIs [dis] | no [inf] |
| `0x293fcc0` on `*(0x7beb108)` = **`DSBulletSystem`** (descriptor `0x4bded70`, `0x2e10b2a`) | bullets in flight [dis] | `0x2943243..`: caches `P` at `+0x29a88`, entity `P+0x70` at `+0x29a90`, camera at `+0x29a98`, camera pos at `+0x29aa0..+0x29ab7` [dis] | readers: `0x291d8d4` (in `0x291cbc0`) skips a bullet whose shooter (`+0x20`) is the player's entity+0x20, else tests the segment against the camera pos (`0x294df10`) and plays a near-miss (`0x2992420`), once per frame (`+0x29ab8`); then **always** reports the bullet to the DS AI manager `*(0x7bf9a30)` (`0x291d9fd`) independent of the player [dis]. `0x2925794` (in `0x2925630`) has the same owner-compare [dis] | bullets, not AIs | no; AI hearing of bullets is player-independent [inf] |
| `0x297b1e0` on `*(0x7beb870)` = **`DSLockOnSystem`** (descriptor `0x4be7ae0`, `0x2e10b8a`) | the porter's lock-on / aim targets [dis] | `0x297b268`: camera pos -> `+0x238..+0x24f`; `0x295eb40 < 0x297b625` another lookup [dis] | sorts/refreshes target list `+0x10/+0x18`, `+0x228..+0x230` [dis] | targets register themselves: MULE code (`0x2afbb71`, `0x2afc6d5`, `0x2b07dc3`, `0x2b15ba8`, `0x2b26b2b`) and DS AI (`0x2e37a6e`, `0x2e3830f`, `0x2e398f7`, `0x2e3e298`, `0x2e3a3c1`) call `0x2979390(sys, on/off)` / `0x295a0b0` / `0x2975f80` and set a flag at `+0x13c` [dis] | no; player-side targeting (aim assist, lock-on markers). AI only registers into it [inf] |
| `0x29a3f50` on `*(0x7bebec0)` = BT **gazer manager** (`0x2e109fe`) | BT gazers / timefall BT areas [rec, lab notes] | `0x29a44a1`: camera pos -> `G+0x158`, rotation -> `G+0x170`; `B` flags at `0x29a4103/4123/474a`, entity `0x29a4407`; deeper `B` reads `0x299b1e5`, `0x29e116c` [dis] | BT state | gazers (BT) | no (BT only) [inf] |
| `0x29a5ef0` on `*(0x7bebec0)` (`0x2e1097b`) | gazer manager pre-update | **none found** to depth 2 [dis] | - | - | no |
| `0x2a72350` on `*(0x7bee060)` = BT **catcher manager** (`0x2e10a1e`) | catcher (tar) BTs [rec] | `0x2a727ff`: camera (`0x23c5ea0`) then loops territories `+0x88/+0x90` stride 0x110; typed `0x2a72fb3`; `B` flags deeper (`0x2a7730f`, `0x29fb372`, `0x2a88368`, `0x2a76101/61a8`); `lp 0x2fff286 < 0x2a76309` [dis] | BT territory state | BT territories | no (BT only; it does decide BT engagement of the porter) [inf] |
| `0x2cbb750` on `*(0x7bf4958)` = **`DSDeliveryManager`** (descriptor `0x4c35e40`, from `0x2e10892`) | deliveries, structures, cargo; includes the chiral-bridge path that crashed when forced [dis/rec] | many: `lp 0x2cb8180`, `0x2c98739`, `0x2c8b852`; `w_ent`/`w_B`/`w_pos` under `0x2cbb8b5` (-> `0x2cba8e0`) and `0x2cbb8c6` (-> `0x2cb7f10`) [dis] | delivery/structure state | no AI loop seen | no [inf]. Must keep the real player (reads `DSPlayerEntity`-only parts) |
| `0x2f3aad0(this=mgr+0x30)` (`0x2e10938`) | per-frame reset of two 6-slot stat sets and an obfuscated time counter at `*(0x7bfd960)+0x68` [dis] | typed lookup at `0x2f3ab03`; **result discarded** (rax overwritten by `0x33acd40`) [dis] | - | - | no |
| `0x2f3a820` on `*(0x7bfd940)` = marker manager / object registry (`0x2e10b4a`) | map markers [rec] | `0x2f3dd21` in `0x2f3dc70`: typed -> `P+0x70` -> `E+0xc8..0xdf` (marker distance) [dis] | marker state | markers | no |
| `0x2f3da40` (seen as `0x2f3daf6 < 0x2e10ea4`) | called from `0x33c40be` inside the job system tick `0x33c3aa0` (`0x2e10e9f: call 0x33c17b0 -> jmp 0x33c3aa0`, rcx=`*(0x7c0aff8)`) on `*(0x7bfd960)` [dis] | typed -> `P+0x520` (porter position) + region id `0x262a860`; distance moved since last frame from `+0x18560..+0x18580` [dis] | odometer-like stat (distance walked, per region) [inf] | - | no |
| `0x3460020` (`0x2e109c7`) on `*(0x7c0e488)` | camera-position cache: camera pos -> `+0x90..+0xa7`, region id -> `+0x64/+0x66` [dis]. Probably audio/region listener [inf] | typed with selector `0x4b1acd0`, then camera [dis] | camera pos | - | no |
| `0x344e870(this=mgr+0x468)` (`0x2e1096b`) | play-time clocks (`+0x58/+0x60/+0x68` accumulate dt) [dis] | typed -> `B` (`P+0x2b0`); gates on `B+0x390 == 1` and `B+0x104 == 6` [dis] | timers | - | no |
| `0x3580fb0` on `world+0x240` (`0x263ea86`, outside the AI tick) | engine-side (0x358 range) list at `+0x10/+0x1c` driven by the camera [dis] | `0x3580fef`: `P` -> camera (`0x23c5e20`) [dis] | its own list | - | no |

## Conclusion

None of these is an AI-engagement subsystem [inf]. They are player-side (lock-on, bullet near-miss audio, markers,
stats, play time, camera caches), BT systems (gazer, catcher) or delivery/structures. Several read the **camera**
(`P+0xe8` stack) rather than the porter body. None stores per-AI or per-MULE results that MULE or DS-AI code reads
back; the only AI-facing links are: AIs and MULEs register as lock-on targets in `DSLockOnSystem` (player-aim side), and
`DSBulletSystem` reports bullets to the DS AI manager `*(0x7bf9a30)` without reference to the player. All of them
should keep the real player; `DSDeliveryManager` must (it reads `DSPlayerEntity`-only fields).
