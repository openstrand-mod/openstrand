# Testing

How the mod is tested without the game and with it: the sandbox, the Windows verifier, stand-in players, test reloads
and the per-process live test commands. For contributors.

- [Hot reload (test only)](#hot-reload-test-only)
- [Reproduce in the sandbox](#reproduce-in-the-sandbox)
- [Ordered Windows verifier commands](#ordered-windows-verifier-commands)
- [Many stand-in players for a relay (`coop-swarm`)](#many-stand-in-players-for-a-relay-coop-swarm)
- [A stand-in partner for one game copy (`coop-partner`)](#a-stand-in-partner-for-one-game-copy-coop-partner)
- [Many bodies (`crowd N`)](#many-bodies-crowd-n)
- [Live test commands (per process, stamp-guarded)](#live-test-commands-per-process-stamp-guarded)

## Hot reload (test only)

**Experimental, game-free coverage only. This is a partial reload path for the read-only game adapter, not yet a
replacement for restarting full group-play sessions.** Native `puppet_probe` and `online_server` profiles are refused
before initialization. Their process-lifetime callbacks and queued engine work have no proven drain/uninstall
contract. Removing a jump while another game job is inside it is not enough to permit `FreeLibrary`.

Build the separate test artifacts, with a maximum of three build jobs:

```sh
make -C redirect -j3 build/avrt-hot-reload.dll
make -C mod -j3 build/mod-hot-reload.dll
make -C redirect -j3 hot-reload-test
make -C mod -j3 hot-reload-test
```

In a disposable copy only, install the test proxy as `avrt.dll` and the test mod as
`redirect-data/mod/mod.dll`. A test compiler proxy is also available as
`redirect/build/d3dcompiler-hot-reload.dll` (install as `d3dcompiler_47.dll` using the ordinary compiler-proxy setup).
Set `COOP_MOD_HOT_RELOAD=1` **in that process's launch environment**, in addition to the ordinary isolated-copy
environment, `COOP_THREAD_TRACE=1` and `COOP_NETWORK_POLICY=enforce`. Use a game-provider config with
`game_thread:true`, `required:true`, the reviewed executable hash, `puppet_probe:false`, no `online_server`, no
automatic continue/catch-up, no time/weather sharing and no `test_mode`. The test flag is absent/off by default;
ordinary/release and `NDEBUG` proxies refuse it, and ordinary mod DLLs do not export the reload ABI. Neither test
artifact is in `make all` or release packaging. Changing the proxy itself still requires restarting the process.

The proxy copies the source DLL to `mod-hot-<process>-<generation>.dll` even for the initial load, so `mod.dll` stays
unlocked. The source must be completely deployed before requesting a reload; a read-only handle denies writes and
replacement during staging. The exact staged path gets the same narrow loader exception as the original mod;
dependencies still pass the existing module policy and network enforcement stays in force. Use matching builds on
both copies: run `python3 mod/build_id.py --write` deliberately after source changes, deploy that same DLL to both,
then request each reload. The ABI probe checks reload support and the profile; it does not certify arbitrary new
code or make different wire identities compatible.

After the first accepted game-thread tick, read `redirect-data/mod/hot-reload.status`. It contains `process`
(`<pid>-<creation time>`), `sequence`, `generation` and `result`. To request a reload, atomically rename a completed
ASCII file to `hot-reload.request` in the same directory, containing exactly:

```text
reload <process from status> <increasing positive sequence number>
```

Stop pad scripts and wait for their input releases before requesting reload; busy input is refused. Include a final
LF (not CRLF). For example, in PowerShell after setting `$modDir` to that copy's mod directory:

```powershell
$s = Get-Content "$modDir/hot-reload.status" -Raw | ConvertFrom-Json
$request = "reload $($s.process) $($s.sequence + 1)`n"
[IO.File]::WriteAllText("$modDir/hot-reload.next", $request, [Text.Encoding]::ASCII)
Move-Item "$modDir/hot-reload.next" "$modDir/hot-reload.request"
```

Polling runs at most twice a second, only from the reviewed game-thread frame stack. Requests stay pending if that
seam is not running. A stale process stamp, malformed request or replayed sequence cannot unload the module. Config
bytes must equal those at initial bootstrap: changing identity, policies, flags, tokens or the server requires a
restart. The controller preflights a fully copied candidate while the old mod runs, stops accepting API calls,
drains every tick/frame/pad caller, clears their function pointers, then calls the test module's explicit shutdown
(`mod_reload_stop`). Only after shutdown returns does it unload the old DLL, require that the image actually left
the process, initialize the candidate and publish fresh callbacks. Init reopens and hashes the game executable,
resolves signatures and binds the game thread again; no cached game addresses cross the DLL boundary.

`reloaded` acknowledges completion. `stage-failed-old-running` leaves the old module working (for example, a partial
deployment, wrong ABI or changed config); retry with a larger sequence after correcting the source. A failure after
callbacks are detached reports `*-restart-required`, leaves callbacks detached and retains any potentially unsafe
module until process exit. There is no automatic rollback or second initialization after a partial shutdown.

Lifetime audit and current limits:

| State/owner | Treatment |
|---|---|
| Proxy IAT hooks, observer, network/save policies, crash recorder, forwarding stubs | Stay in the process-lifetime proxy. Their mod-facing tick/frame and both pad call sites use a drained API lease. The proxy itself is never unloaded. |
| Runtime, Core, transport, receive/reliable queues, progress caches, addresses, dispatch gate | Destroyed and rebuilt; shutdown disconnects, joins worker/ticker and closes sockets. Config/player identity stays unchanged; connection nonces and protocol state start fresh. Native relay rejoin remains blocked because `others` requires the unsupported puppet profile. |
| Discovery and background signature jobs, HTTP readers/couriers, futures | All joined/reset before the sampler, logs and Winsock are released. This includes server-world, live-build, cargo, hand-over, map, roster map, delivery board, enemy and delivery workers as well as the original shutdown list. Reads can delay shutdown until their existing timeouts expire. |
| DLL globals/statics: pad player, controls, UI/chat/spectate flags, run stamp, TLS error strings, random generators, API caches | Recreated by the new image. Shutdown stops the pad and clears held UI flags. Per-generation log/command stamps (`<process>-r<N>`) avoid exclusive-log collisions and reject old scripted commands. Recreate scripts with the new stamp. Reload requires idle pad input and a drained raw-input release queue; only then does the proxy reset its pointer, movement and wheel-step counters. |
| Map/HUD boards and hooks; server-world filter/save hooks; replay hooks; repguard/reptrace; online body detours and URL buffer; received/free-build/social patches | Process-lifetime state with no safe native uninstall/drain API. Entire native puppet/online profiles refused; no attempt to unload these hooks or free their boards/buffers. The legacy `mod_shutdown` alone does **not** make these profiles unloadable. |
| Sam probe, resident double, own/group/crowd bodies, name labels, gear mirrors, carried meshes, vehicle/carrier displays, markers | Fake-world reload shutdown releases labels/meshes/gear before bodies, returns the resident double, removes own and group bodies, clears displays and markers, and cancels the probe. Native puppet profiles remain refused: queued engine removals, animation networks, rep callbacks and vehicle pool allocations still need a proven completion boundary. Fake cleanup does not establish that boundary. |
| Real cargo/structures/signs/parked vehicles, construction requests, server-only save filtering, fights/replays, carried/riding holds, cameras and common dialogue | Native features that can own these require the refused puppet/online profiles. `test_mode`, automatic load/move and environment sharing are also refused. No adoption/reconstruction of their ownership is implemented. |
| Saved game/server state, identity/config and source DLL | Kept outside the replaceable DLL. No reset of save or server state. This implementation does not change rules for writes to either. |

Game-free checks use a fake loader for two successful reloads, exact shutdown/unload/init ordering, failed stage,
shutdown, unload and init, duplicate requests, process stamps, default-off/release/network gates and concurrent API
leases; the default-on mutant must fail. The real test mod is also loaded through its C ABI over fake memory,
creates an own body, explicitly shuts it down, unloads the shared object and starts a new version three times.
Those checks assert no remaining tracked world objects, no mapped old image, no leaked OS threads/file descriptors
and fresh log namespaces. The fake loader's hook count goes back to zero before unload; native hook teardown is
deliberately excluded, not proven by that model.

**First live trial (still required):** use one disposable warm session with the supported read-only profile. Deploy
the matching test artifacts once, load a save through `pad.script`, wait for a valid pose and `ready`, deploy a new
source DLL and request sequence 1. Require `reloaded`, unchanged process identity, fresh generation/presence logs,
resumed pose sampling and scripted input. Repeat with sequence 2. Verify process modules show only the current
version, then repeat on both copies and confirm their presence connection recovers. Check ordinary saves before
and after as for every lab run. Finally try a full group config as a **refusal test**: it must fail preflight before
any hot instance starts; restart with the ordinary build for the existing group smoke. Successful full group
reload is still pending native hook/job teardown work and must not be claimed from the fake-world checks.

## Reproduce in the sandbox

From the repository root, with the existing compiler installations:

```sh
make -C mod test all
python3 -B -m unittest discover -s tests
make -C core test
make -C redirect test all
```

The MinGW **posix** compiler variant is required for std::thread/std::mutex:
`x86_64-w64-mingw32-g++-posix`. The system default win32-thread compiler does not
provide these C++17 types. No compiler or package is installed by these commands.
Ignored build/ contains production Windows DLL/probe, two Windows mutants,
host libraries/probe, and test-only fake-network libraries. No Windows binary is
executed by `make test`, Python discover or core test. Core test also invokes the
mod tests. Test-only exports exist only with MOD_FAKE_NETWORK; production has no
packet-injection/protection-disabling API.

The sandbox denies socket creation, so T0 runs two separately loaded adapters
with their actual network threads, C API, providers and core over an in-memory
datagram boundary. It exercises good pairing plus wrong build/protocol/session,
then requires the build-check mutant to fail the same refusal assertion and the
interpolation mutant to fail the same position bound. This is adapter/thread
coverage, not Winsock or endpoint-filter execution evidence. Unit tests cover
strict config, explicit unknown provider behavior and synthetic signature scans.
`make -C mod test-udp` is an additional host real-UDP test
for an environment that permits sockets; it is expected to fail in this sandbox.

## Ordered Windows verifier commands

No game is required.

Cross-build in WSL, then use **native Windows Python in PowerShell** for the
probe runner so Popen retains each actual Windows process handle. WSL interop
process launching is refused by the runner. No command launches Steam or ds.exe.
Reserve loopback ports 49000/49001 exclusively for these short probes; stop on a
bind failure, never kill an unrelated process. Instance directories must be
trusted, private, disposable and outside protected roots. Fresh random probe,
DLL and config copies are exclusively staged below redirect-data/mod, preserving
logs; deployed mod files and linked game files are never overwritten.

The commands below assume the verifier sets `$repo` to this checkout's Windows
path (a drive path or accessible WSL UNC path), and has Python 3 available as
`py -3`. Build commands run in WSL from repository root; remaining commands run
in PowerShell. Use fresh evidence names; the native profile helper translates
only explicit /mnt/<drive> paths to native syntax, including the actual save
roots. Review its output before continuing.

1. Cross-build in WSL:

   ```sh
   make -C mod all
   make -C redirect all
   ```

2. In PowerShell, set the checkout path and capture the real save/config baseline
   (the profile is new evidence outside originals; snapshot reads originals):

> Note: `windows_profile.py`, `snapshot_saves.py` and the Windows runner `run_mod_probe.py` are workstation helpers (test-copy profile and a hash
> snapshot of the real save folders) kept outside this repository. Use your own equivalent: the point is that the
> real saves are hashed before and after and must not change.

   ```powershell
   $repo = (Get-Location).Path # run from the checkout, or set its Windows/UNC path
   py -3 -B "$repo/mod/windows_profile.py" --output <test dir>/mod-profile.json
   Get-Content <test dir>/mod-profile.json
   py -3 -B "$repo/snapshot_saves.py" --profile <test dir>/mod-profile.json --output <test dir>/mod-before.json
   ```

   Then run the production network path in two separate Windows processes:

   ```sh
   py -3 -B "$repo/mod/run_mod_probe.py" --profile <test dir>/mod-profile.json --instance0 <test dir>/s0 --instance1 <test dir>/s1 --dll "$repo/mod/build/mod.dll" --exe "$repo/mod/build/mod_probe.exe" --baseline <test dir>/mod-before.json --seconds 5 --repeat 5
   ```

   Expected exit 0; JSON `ok:true`, `saves_unchanged:true`, five good runs (two process reports per run), plus all three refusal cases.
   `good_summary` prints min/median/max across both peers and all repeats for
   p50/p95/p99/max error and RTT. Every repeat must pass, so the maximum p95 and
   p99 across N=5 must meet the bounds; a median pass cannot hide a bad run. Good case: handshake true, >20 accepted presences,
   >50 samples, 0<=RTT<250 ms, first valid pong before 1000 ms, p95<0.30 m, p99<0.45 m. Every report includes
   sent/received/dropped, accepted, wrong_accepted and refusal counters. Refusal
   cases have handshake false, accepted=0, wrong_accepted=0 on both sides and at
   least one explicit matching refusal. Only one partner transmits the bad field,
   so the refusing host need not receive a refusal acknowledgment from client.

3. Repeat with each deliberately broken DLL. **Each command must fail nonzero**:

   ```sh
   py -3 -B "$repo/mod/run_mod_probe.py" --profile <test dir>/mod-profile.json --instance0 <test dir>/s0 --instance1 <test dir>/s1 --dll "$repo/mod/build/mod-no-build.dll" --exe "$repo/mod/build/mod_probe.exe" --baseline <test dir>/mod-before.json --seconds 5 --repeat 5
   py -3 -B "$repo/mod/run_mod_probe.py" --profile <test dir>/mod-profile.json --instance0 <test dir>/s0 --instance1 <test dir>/s1 --dll "$repo/mod/build/mod-no-interpolation.dll" --exe "$repo/mod/build/mod_probe.exe" --baseline <test dir>/mod-before.json --seconds 5 --repeat 5
   ```

   Build mutant must fail `build: refusal assertion failed`; interpolation mutant
   must fail `good: handshake/error bounds failed`. A crash, bind or loader error
   is not a killed mutant. Both must reach their named assertion. Synthetic-only
   impairment adds a deterministic 15..65 ms presence delivery delay in the DLL.
   Compare the rendered puppet to analytic ground truth at now-120 ms, excluding
   first-second warmup, with unchanged Y. No interpolation mutant samples at now,
   causing approximately 1–1.8 m of error on this curve. The bounds below are unchanged. Inspect timing histograms as well as errors.

4. Recompare the original baseline after all processes exit and Steam settles:

   ```sh
   py -3 -B "$repo/snapshot_saves.py" --profile <test dir>/mod-profile.json --compare <test dir>/mod-before.json --settle-seconds 30
   ```

   Expected `ok:true` and no immediate/settled changes. 30 seconds is an example,
   not a proven Cloud interval. The runner compares before and in finally after
   success, assertion failure, timeout or startup failure. It kills only Popen
   children it created, using their retained handles on Windows, never names.
   The runner refuses WSL interop for Windows children rather than guessing their
   process identities.

## Many stand-in players for a relay (`coop-swarm`)

`swarm.cpp` (`build/coop-swarm`, `build/coop-swarm.exe`) is K stand-in players in one process for the server's relay:
each says HELLO, walks a circle around a given point and runs the real protocol core, with this mod's wire identity,
with every player the relay says is near (`--mode pairs`, the default), or runs the real broadcast client and posts
its name as the mod does (`--mode broadcast`, the mod's `relay_mode`). Each second it prints, in both modes alike, the
datagrams and bytes each stand-in received and sent on average and how many stand-in and player pairs it heard from,
so the two modes can be compared under the same crowd. With `--replay FILE [--with-animation]` the stand-ins walk their circle
at the speed of a recorded player and send his recorded animation samples (a presence log made with the lab option
`record_animation`, the file `coop-partner --replay` reads), each stand-in a share of the recording further on, so a
game shows many differently animated Sams instead of gliding ones; that has not been run against a game. The
stand-ins also read the animation frames a game sends them and count them. With `--names` (broadcast) it prints at the
end every player near a stand-in with the name he shows, read from his name state as `Crowd` reads it. Usage and what it prints:
[`world/README.md`](../../world/README.md), "A swarm of stand-in players"; every option is in the comment at the top of
`swarm.cpp`. `world`'s `make test` runs it against the built server. The pure parts (`CircleWalker`,
`AnimationCursor`, `controlsOnly`, `fromWireLong` in `partner.h`) are pinned by `partner_test.cpp` with the mutants
CIRCLE_SPEED, CURSOR_ONCE, CONTROLS_ONLY and WIRE_LONG_ANY.

## A stand-in partner for one game copy (`coop-partner`)

Two copies of the game on one GPU cost each other about half their frame rate even with the GPU half idle, so playing
against a second copy on the same PC is not a fair test. `build/coop-partner.exe` stands in for the second copy: it
binds that copy's loopback slot and runs the real protocol core, so the game cannot tell it from a partner.

```
coop-partner --slot 1 --peer-slot 0 --role client --session <the game copy's mod.json session> --follow
coop-partner ... --replay presence-<pid>-<start>.jsonl [--where-recorded]
coop-partner ... --drop 10 125983117      # place one cargo item where the partner stands, 10 s after connecting
coop-partner ... --carry 125983117:1:2,7:7 [--carry-drop-after 30]   # the partner carries this (see below)
```

`--follow` keeps a place 3 m to the porter's right and 1 m behind, walking, running or sprinting to it with a person's
acceleration and facing where it goes; a gap over 60 m is a jump. `--replay` plays a recorded walk (the `local` rows of
a presence log) from beside the porter, or where it was recorded. It prints a status line a second and every cargo
event the game sends, so cargo put down in the game is seen arriving. The movement rules live in `partner.h` and are
pinned by `partner_test.cpp` and two mutants. Two partners run against each other on Linux (`build/coop-partner`, one as
slot 0 host replaying, one as slot 1 client following) as an end-to-end check of the protocol without any game.

## Many bodies (`crowd N`)

A lab command.

`crowd <0..200>` in `puppet.double` makes that many more bodies beside the partner's own body (rings of 6, 12, 18 ...,
2 m apart, at his height, or around this porter while no partner is shown), each with its own `OwnBody` and `Double`
and the partner's animation sample; `crowd 0` removes them. The game is asked for one new body every 300 ms. Every 5 s
the log says `CROWD wanted N made M driving D given up G tick avg .. us worst .. us`. It is an experiment for the
question "how many Sams does one game hold" (STATUS.md, "Many Sams in one game"); nothing of it is on the wire.

Since the others were added (next section) the crowd's bodies are the same `Body` and `Bodies` classes the other
players use (`others.h`); only where they stand and what animates them is the crowd's own. Two things differ from the
code that ran live on 2026-11-16 and have not run live: after a load the bodies are made again one every 300 ms
instead of all in one tick, and a crowd with nowhere to stand (no partner shown and no readable porter) waits hidden.

## Live test commands (per process, stamp-guarded)

Each command is a file in the mod folder. The mod consumes it and accepts it only for this process
(`<run stamp>` = `<pid>-<process creation time, 16 hex digits>`, the stem of the mod log).

- `puppet.double`: `echo <stamp>` (the double replays the local porter 1 s late, 2 m to the right),
  `lead <stamp>` (3 m ahead and 1.5 m right of the porter, in view of the camera),
  `peer <stamp>` (it shows the received partner), `off <stamp>` (hand it back to the game), `still <stamp>` (keep the
  double's own private-room animation network on the next acquire instead of the porter's). Requires `puppet_probe`.
  `own <stamp>` drives a Sam the mod makes (dress mask 8); `own<hex> <stamp>` (one or two lowercase hex digits, e.g.
  `own10 <stamp>`) sets a research dress mask (`double.h`): 10 the engine's model swap, 20 the swap then the apply if
  needed, 40 a read-only report (`BODY report ...` rows), 80 the game's own in-place art-parts replacement with the
  double's art parts, the call that dresses the resident double (runs alone; `ownc0` adds the report). The body is made once per world, so the mask of the first
  `own` command of a process is the one used. The log confirms it with `DOUBLE own dress mask 0x..`.
- `pad.script`: a virtual gamepad, keyboard and mouse script (`pad.h`), requires `virtual_pad` and `COOP_VIRTUAL_PAD=1`.
  The game never polls the gamepad; the keyboard and mouse steps (`key`, `tap`, `mouse`, `click`) drive it without
  the window focus. The mod's own keys (like, ping) follow the script's keys too.
  `waitui STATE MS` waits until the game shows STATE and goes on at once; when it never does, the script stops and
  the log says `PAD script FAILED: waitui STATE not there after MS ms (UI state: ...)`.
- `puppet.ui` (which screen the game shows, `ui.h`, read-only): with `virtual_pad` on the mod logs `UI state: ...` on
  every change (looked at four times a second): a kind (`gameplay paused menu cutscene loading busy frontend unknown`),
  the game's own state flags by name, the open menu page (`slot:name`, `none`, `unknown`) and `item=unknown` (the
  highlighted entry is not found yet). `state <stamp>` writes the line now, `on <stamp>` / `off <stamp>` switch the
  change log without `virtual_pad`, `dump <stamp>` writes the menu objects for research (game_offsets.md, "Which
  screen is up", with the live checklist; nothing there is confirmed in a running game yet).
- `puppet.marker` (map markers, `marker.h`, OFF until armed; needs `puppet_probe` and a partner mode for the partner
  marker): `on <stamp>` shows the partner as a map pin (group 4) and arms pings on V; `off <stamp>` removes the mod's
  markers; `ping <stamp>` pings at the porter's position (group 3, here and, when connected, in the partner's world as a
  CARGO event of type 5); `key <virtual-key code> <stamp>` changes the ping key (0 = none). Log lines start with `MARKER`.
- `puppet.gear`: `on <stamp>` copies the porter's visible gear onto the own body (`own` mode), `off <stamp>` removes
  it (`gear.h`, the `partner_gear` section above).
- `puppet.body`: `create <stamp>` asks the engine for a second Sam from the double's resource, 3 m to the porter's side,
  and logs what the request produces (`BODY ...` lines); `remove <stamp>` removes it (`body.h`, an experiment).
- `puppet.ride` (lab tests of the partner's vehicle, `ride.h`): `on <stamp>` / `off <stamp>` (off removes it);
  `lead K <stamp>` draws vehicle kind K (1 motorbike, 2 truck) 8 m ahead of this porter as if a partner rode it;
  `park <stamp>` stops the lead vehicle where it is; `rider <stamp>` toggles hiding the partner's body while his vehicle is drawn;
  `goto X Y Z <stamp>` moves this porter with the game's player teleport (game axes; it lands on the topmost surface,
  so indoor targets end up on the roof). `partner_vehicle: true` (requires `puppet_probe`) turns the partner's vehicle
  on from the start. `coop-partner --vehicle KIND ON OFF` makes the stand-in ride from ON to OFF seconds after connecting.
- `puppet.vehicle`: `read <stamp>` logs one read-only vehicle observation; `watch <stamp>` logs at most four a second
  for 60 seconds (240 observations); `off <stamp>` stops it. Requires the ordinary `provider:"game"` and `logging:true`,
  with the pinned `discovery_sha256`. It works with either `self_tick` or the guarded `game_thread` callback and needs
  no vehicle config key, environment variable, `puppet_probe`, or partner. It starts disabled and never creates or moves
  anything. `discovery:true` uses the separate discovery worker and does not process this command.

Vehicle observations are `VEHICLE {json}` rows in the process's mod log. The riding/seat interpretation is provisional
live for a truck (2026-11-08): the porter is a child entity of the vehicle; the static ride-component path was refuted. Expected on foot: `available:true`,
`riding:false`, `kind:"none"`, `seat:"none"`, with null vehicle transform and speed. Seated on a bike: `riding:true`,
`kind:"motorbike"`, `seat:"driver"`, `seat_index:0`, and the **bike's** position/rotation in game axes (z up). Trucks
report `kind:"truck"`; raw seat indices 1..4 select passenger helpers, without an established left/right/front/back
mapping. Unsupported seat values stay `seat:"unknown"`, `seat_index:-1`.

`speed` is null on the first sample, then the magnitude of the vehicle's world-position delta per second
(`speed_source:"position_delta"`), in game world units consistent with metres. A stationary mounted vehicle should
report approximately zero; riding should change its transform and produce positive speed. Pauses over 500 ms,
intervals below 10 ms, clock reversal, an unavailable read, mount/seat/vehicle changes, or a speed above 200 units/s
discard the estimate. Missing/type-mismatched/changing pointers or an invalid transform yield `available:false`,
`riding:null` and a reason, with no stale transform. Unknown is never logged as a successful on-foot observation.
Every row has `provisional:true`; repeated reads cannot establish object lifetime or make a snapshot atomic.

Read-only live check for a verifier: one disposable copy, networking enforced, normal loaded gameplay. With
`logging:true`, write `watch <stamp>` plus a newline to `puppet.vehicle` beside `mod.json` using the current process's
log stamp. Stand for five seconds, mount a bike, wait seated for five seconds, ride/turn/brake for ten seconds,
then dismount and stand for five seconds. Record action times independently and compare the reported vehicle address
and transform with query/read process observations; the porter's transform alone is insufficient. The expected
transitions above, a positive ride speed agreeing with an independent position delta, and a return to on-foot state
are the evidence to collect. A few changing-pointer refusals during mounting are inconclusive; sustained refusal,
on-foot while seated, a wrong kind/seat, or a transform that follows the porter instead of the bike refutes the path.
Send `off <stamp>` to finish early. Repeat for a truck and passenger seat when available. About 30 seconds per vehicle,
60 seconds maximum per watch; no second game copy or stand-in is needed. No live vehicle check has run for this provider.

For example, from native Windows Python, with the current log's run stamp substituted (write LF exactly):

```sh
python -c "from pathlib import Path; p=Path(r'<copy>/redirect-data/mod/puppet.vehicle'); t=p.with_name(p.name+'.tmp'); t.write_bytes(b'watch <stamp>\n'); t.replace(p)"
```

Replace `watch` with `read` or `off` for the other commands. The JSON `t_us` is the monotonic sample time; use it
for independent position-delta comparisons rather than assuming the requested sampling rate was achieved.

`auto_continue: true` in `mod.json` (requires `game_thread`) gets a test copy from the title screen into the last save
without menu input or window focus: on the game thread, every 2 s from 5 s after start, the mod calls the game's
`Application_sExportedContinueLastSave`, which the game refuses whenever a continue is not allowed. It stops for good once
the porter is in the world (`AUTO in game after N s` in the log), so it never loads a save during play. Turning off
"Login Upon Launch" in the copy's game settings (`"AutoLogin" "0"` in `game_settings.cfg`) avoids the online login
attempt, and with it the offline notices of an isolated copy.

The mod log records `POSE available|unavailable reason=...` on every change, so an outside driver can wait for gameplay.
