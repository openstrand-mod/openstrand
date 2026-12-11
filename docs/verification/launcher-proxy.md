# Verification log: core, launcher, voice and proxy

Dated verification records, game-free measurements, live incidents and open acceptance checks moved from `core/CORE.md`,
`launcher/README.md`, `launcher/VOICE.md` and `redirect/README.md`. For contributors and reviewers auditing
[STATUS.md](../../STATUS.md) and [docs/VERIFICATION.md](../VERIFICATION.md).

- [Core wire protocol](#core-wire-protocol)
- [Launcher](#launcher)
- [Proximity voice chat](#proximity-voice-chat)
- [Proxy and isolation](#proxy-and-isolation)

## Core wire protocol

Engineering specification: [docs/reference/wire-protocol.md](../reference/wire-protocol.md).

### Protocol 1 simulation and mutant suite

**Game-free, Linux.** `make -C core test mingw` and `ASAN_OPTIONS=detect_leaks=0 make -C core sanitize`:

- 500/500 seeded lossy-link sessions passed; 27/27 core mutants killed.
- Over 390,000 pose samples (compared against analytic trajectory at `now - 120 ms`): p50 `0.092159 m`, p95
  `0.276197 m`, p99 `0.373698 m`, max `1.058198 m`, final stopped-pose max `0.006430 m`.
- Loss model counted 19,465 lost and 8,705 duplicated datagrams.
- Runtimes (excluding compilation): clean simulation `0.499 s`, full normal suite with mutants `0.534 s`, ASan/UBSan
  suite `3.666 s`.
- MinGW cross-compilation produced an AMD64 COFF object (`core-win64.o`).
- Safety fixture suite passed 56 tests in `67.081 s`.
- Initial iterations caught a yaw boundary acceptance bug and an unconfigured handshake mutant; both were fixed before
  these runs. LeakSanitizer failed process inspection under tracing, so leak checking was disabled with
  `ASAN_OPTIONS=detect_leaks=0`; no leak result is claimed.

### Protocol fixes from live runs

- **2026-11-02, live, outdoor terrain (height snapping).** Before 2026-11-02, any vertical change over 5 mm snapped
  instead of interpolating, which snapped 25–30% of live samples on outdoor terrain. Height now blends on slopes and
  steps up to 1 m per interval and 8 m/s vertical.
- **Live (undated), out-of-order monotonic timestamps (`clockOrder`).** Unsigned timestamp subtraction caused an
  adapter that read the monotonic clock twice in one pass to end the session immediately when a datagram was stamped
  1 ms after `tick`. Fixed so earlier `tick` timestamps do not count as silence and earlier teleport timestamps stay
  inside the 5 s cooldown; covered by mutant `clockOrder`.
- **Live (undated), cargo event ID overflow (`cargo_id_fits_random_nonce`).** The initial implementation shifted the
  full 64-bit nonce above the event counter, exceeding the 2^53 time-field cap for real random nonces and causing live
  cargo events to be refused. Fixed to 33 bits mixed from the nonce above a 20-bit counter.

### Broadcast mode link-model and crowd measurements

- **Game-free, link model (`tests/broadcast.cpp`).** Circular walk sampled every 50 ms with 20..120 ms `FRAME` delay
  (reordering) and 5% duplication (worst of 40 runs): at full rate with 10% loss, p99 position error was `0.007 m`. At
  one sample per 200 ms (default beyond 30 m), p99 error was `0.007 m` at 0% loss, `0.20 m` at 3% loss and `0.89 m` at
  10% loss (a lost 5 Hz sample hits the 150 ms extrapolation cap). The `BCAST_CLIENT_DELAY` mutant failed the lossless
  200 ms case with p95 `0.06 m` and showed poses past the newest sample 81% of the time.
- **Game-free, crowd bandwidth (`world/broadcast_test.cpp`).** 24 players walking in one area at 20 Hz presence and
  small animation samples: each received ~60 datagrams/s (`FRAME` average 7.7 entries, max 1,186 bytes) and 50 kB/s,
  versus 460 presence datagrams/s of 144 bytes plus up to 460 animation datagrams/s in pairs mode.
- **Game-free, loopback (`world/test_broadcast.py`).** 16 nearby players plus 8 players beyond 30 m with a 600-byte
  `FRAME` budget: ~67 datagrams/s and 32 kB/s per player.
- **Game-free, loopback (`coop-swarm`).** 100 stand-ins in one area: 40 datagrams/s and 25 kB/s per player when capped
  at 16 shown, versus 140 datagrams/s and 157 kB/s when shown all 99.

### Original protocol open live checks

Open questions recorded when designing `core/` (several are since verified for `mod/` in
[docs/VERIFICATION.md](../VERIFICATION.md), while multi-region and full-crowd live behaviour remain partly open):
actual Decima coordinate range and cross-region identity, collision-safe placement and support/streaming detection,
reliable animation/phase reads and writes across all states, and multi-instance frame rate and VRAM limits.

## Launcher

### Connection status

**2026-12-11, game-free, Windows.** The launcher read a synthetic link-state file while an isolated
process fixture was running. Its status control displayed the plain-language full-server reason and
the connection checklist after 65 seconds. The launcher cleared the checklist when the fixture
timestamp became stale.

### Backup retention

**2026-12-11, game-free, Windows.** Compiled and ran `launcher/backups_test.cpp` as a native Windows
executable on synthetic save folders. The fixture passed sequence ordering, retention of the newest
five managed backups, preservation of foreign partial folders, and removal of owned incomplete copies.
A failed copy pruned no existing backups. The launcher button remains unverified.


Engineering specification: [docs/reference/launcher.md](../reference/launcher.md).

### First live run of the Steam player path

**2026-11-17, live, second PC with its own Steam account and real Steam install.** The launcher started from an
extracted package installed `avrt.dll` (the only file added to the game folder). **Play solo** wrote the single-use
launcher ticket, Steam launched the registered `ds.exe`, `avrt.dll` consumed the ticket (`READY allowlist`), and after
the fix below the mod started (`MOD_STARTED guarded game-thread dispatch`). **Continue** loaded a co-op save seeded
into the co-op data folder and the mod logged `POSE available`. The publisher's online service was refused
(`NET_DENY ... wwsga.me`).

Two issues found and fixed:

1. The launcher ticket did not enable the game-thread observer hooks required by `game_thread: true`, causing the proxy
   to refuse the mod (`game_thread requires observer hooks`). A valid ticket now enables the observer.
2. When Steam already considers app 1850570 running (any copy), `steam://run` launches nothing (`WaitingPrevProcess` in
   Steam's log). The launcher now refuses Play while any `ds.exe` of the app is running, not only the selected copy.

### Windows headless checks of group join and Server owner

**2026-11-17, game-free on Windows (headless CLI against `coop-world.exe` on loopback).**

- **Group join (`--group-join`):** verified unreachable server (`fetched: unreachable`, exit `3`) and a full solo world
  (rules read, choices refused, exit `3`, choices still persisted in `launcher.ini`). Not yet run on Windows: a group
  join proceeding to launch the game, and joining an older server without the launcher API.
- **Server owner (`--owner-*`, public rules, launcher key as `--owner`):** verified no-server refusal (exit `3`),
  `--owner-list`, `--owner-set limit=7` (JSON report written to file), `--owner-member` for a nonexistent player
  (refused in the server's words, exit `3`), and two invalid flag combinations (exit `3`, no dialog).

### Jobs tab

**2026-11-23, live (reported check), two copies.** The launcher listed jobs, liked a job, copied and imported
`DSJ1-` paste strings, and gated choices by server policy. A queued job loaded once in the mod after launch.
Result: passed. Sorting, filtering, unlike after refresh and queue persistence across a launcher restart are
not established by this record. Player steps: [Launcher Jobs tab](../players/jobs.md#launcher-jobs-tab).

### Built game-free, not yet verified on a Windows screen

- **Group play UI windows (2026-11-16/17):** join rules/choices screen, **My strand on this server** (including
  collection buttons), **Who I see**, **Import a collection**, **Server owner** window, **Settings** rules list and
  `build_received` checkbox were built and cross-compiled with MinGW; not yet viewed or clicked on screen.
- **Challenges tab (2026-11-18):** built and tested game-free (`make -C launcher challenges-test`, 3 mutants); not seen
  on screen.
- **New group-play features setting (2026-11-21):** built and tested game-free (`core_test.cpp`, `mod::parseConfig`
  checks and 9 mutants); not run live.
- **Quick chat launcher setting (2026-11-21):** `quick_chat=1` in `launcher.ini` built and tested game-free
  (`core_test.cpp`, 2 mutants); not run live.
- **Your colour selector:** built and tested game-free; not run live (native tint rendering in the game is not yet
  implemented).
- **`net-fixture.exe` group route probe:** added to the Windows network fixture; not yet re-run on Windows since being
  added.

## Proximity voice chat

Engineering specification: [docs/reference/voice.md](../reference/voice.md).

### Game-free verification

**2026-11-21, game-free, Linux + MinGW cross-build.** All pure, socket and mutant checks pass on Linux:

- `world/`: `voice_test.cpp`, `test_voice.py` (real UDP stand-ins), policy text and default-off checks, and 10 voice
  relay mutants.
- `launcher/`: `voice_test.cpp` (5 mutants), `voice_client_test.cpp` (9 mutants), `test_voice_client.py` (two real
  `ds::voice::Client` and resampler instances over UDP loopback against built `coop-world` verifying RMS attenuation at
  0 m, 15 m and 31 m), `STRAND_VOICE` in `test_mutants.py`, and MinGW cross-compilation of `voice.o`, `voice_client.o`,
  `voice_wasapi_win.o` and `deathstranding-coop.exe`.

Not run on Windows or with a real game. Audio quality, WASAPI device compatibility, Settings UI layout, CPU/latency
under game load, area semantics and distance scaling are unknown until run live.

### Live Windows acceptance checklist

To verify proximity voice chat live on Windows:

1. Run two group games from their own saves connected to an OpenStrand server with `voice=on` and two opted-in
   launchers. Record each game's broadcast area/position and each launcher's `VOICE stop ...` counters (capture, encode,
   send, receive, render, gain, queue depth, drops; no audio payloads).
2. Drive both games with `pad.script` to 0 m, 15 m, 29 m and 31 m separation, including vertical separation. Confirm
   near-full, half, faint and silent loopback RMS output respectively, and confirm zero self output.
3. Verify no receive counter increase from a third far player, a player in another area, an unshown player, or with
   voice disabled locally or on the server.
4. Confirm PTT release stops new sends immediately and VAD releases after 200 ms.
5. Introduce packet loss and reordering, then recover from a device or network interruption: verify no stale speech
   burst, bounded queues and no game input or focus changes.
6. Close one game: confirm its microphone stops and other listeners' queues expire.
7. Disable `voice` in server policy while speaking and confirm delivery stops; re-enable it and confirm fresh
   reattachment is required.

## Proxy and isolation

Engineering specification: [docs/reference/proxy.md](../reference/proxy.md).

### Save redirection and network enforcement

**Live (undated), Steam build 13300582, one copy and two copies on one PC.** Both one-copy and two-copy runs reached
the menu and gameplay under the `allowlist` module policy with isolated saves (profile, settings and checkpoints written
only inside each copy). Real saves were byte-identical after every run, re-checked after a settle wait. Under
`COOP_NETWORK_POLICY=enforce`, the game's calls to the publisher's configuration and online servers were refused and
the game displayed "switching to offline mode", while loopback co-op traffic was unaffected.

### Background frame cap

**Live (undated), two copies on one PC and GPU.** Running two uncapped copies on one GPU halved frame rates or worse
even with the GPU half idle. Holding the unfocused copy with `COOP_BACKGROUND_FPS` recovered about 2x frame rate on the
focused copy when held below 1 fps, and about 1.2x when held to a quarter of its speed.

### Virtual gamepad and scripted keyboard and mouse

- **Live (undated), virtual gamepad (`virtual_pad.h`).** The game resolved the wrapped `XInputGetState` function but
  never polled it: on a PC with a connected controller, pad slot 0 used type 4 (Windows.Gaming.Input) and slots 1–3
  were unassigned; XInput detection ran only for unassigned/type-4 slots while the wrapper served user 0. Live
  automation therefore uses scripted keyboard and mouse input.
- **2026-11-10, live, one unfocused copy, scripted keyboard and mouse (`virtual_kbm.h`).** With another window in the
  foreground throughout, `key W` walked the porter 6.9 m, a `mouse` step rotated the camera so the next walk moved in
  the new direction, and the porter stopped cleanly when the script ended, with no fault.
- **Live (undated), menu pointer clicks (`point`).** Clicking on the first frame the synthetic cursor appeared and
  releasing after it disappeared highlighted a cargo menu's Confirm button (`point 0.234 0.80 1500 LMB`) without
  activating it. Adding a 4-frame hover settle before pressing and a 4-frame linger after release resolved menu clicks.

### Module snapshot and unload races

- **Live (undated), startup snapshot race.** A concurrent module load returned `ERROR_BAD_LENGTH` from toolhelp
  snapshot enumeration and aborted a copy at startup; fixed by retrying on `ERROR_BAD_LENGTH`.
- **Live (undated), late unload access violation.** About 10 minutes into a session, another thread unloaded a DLL
  between snapshot enumeration and IAT patching, causing an access violation in the proxy; fixed by pinning each module
  with `module_hold.h` (`MODULE_GONE` if already unloaded) and covered by `make -C redirect module-hold-test`.
