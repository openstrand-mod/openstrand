# Design A in-process skeleton (private, game-free milestone)

This implements the adapter, not a playable mod. `mod.dll` exposes the C ABI in
`mod.h`: `mod_init(absolute_config_path)`, `mod_tick(seconds)`, `mod_shutdown`,
`mod_status` and `mod_last_error`. Init/shutdown must run outside the Windows
loader lock. Call tick on one game thread; it reads/applies providers there. A
cache under a mutex separates that thread from the network worker, which calls Core receive/tick. The game thread samples Core frame at the
actual apply time under the same mutex. Shutdown joins that worker before freeing sockets,
providers or the DLL. Call shutdown explicitly before unloading; no detach work,
file IO or threads are started by a custom DllMain. The Runtime has no static
destructor; explicit shutdown performs cleanup, and process exit uses OS reclamation. Never unload while a caller
is inside the API. `mod_last_error` returns a per-calling-thread copy valid until
its next call. One instance per loaded DLL; double init is an error.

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

The Winsock transport binds loopback only, nonblocking, with a 64-datagram budget
per iteration and a bounded 256-entry receive-delay queue. It filters both source
IP and port, rejects truncated/oversized packets and counts drops. This research
skeleton only permits numeric `127.0.0.1`; remote machines/authentication are later
work. Ports are `ds::portForSlot(slot) = 49000 + slot` (0..15), independently for
local and peer; no port is configured separately. No game slot allocation or
research gate is enabled. Slot numbers here select **standalone probe ports**.
Socket, bind, thread and log errors are explicit failures, never dummy success.

`SyntheticProvider` uses a deterministic 6-second horizontal figure eight, with
analytic velocity, yaw and three animation IDs/phases. All processes on one host
use the same boot-relative monotonic epoch (QueryPerformanceCounter on Windows). `GameProvider` reads the local player's pose through guarded copies (see "Pose exchange (read-only)"); it never writes game memory and creates no actor.
There is no game-thread hook. `game_offsets.md` describes the signature seam.

## Config, paths and identity

Player diagnostics are always recorded separately in
`%LOCALAPPDATA%\DeathStrandingCoop\logs\`; `max_log_mb` accepts 5–2000
(default 200). Legacy instance logs and presence JSONL remain available to
existing tools. See [shared diagnostics](../common/README.md)
for the chain format, pruning, crash recorder and platform limitations.
For lab/smoke runs only, `"test_fast_timers": true` shrinks mod polling,
settle, retry, and cooldown intervals (off by default; refused in release
builds and by `avrt.dll`); see [docs/FAST-TIMERS.md](../docs/FAST-TIMERS.md).

### F2 bug marks

F2 writes `BUGMARK <n>` in the game's log and the last 60 seconds of presence/link/state observations in
`<stem>.flight-<n>.txt` beside it. Holding it fires once; F2 is reserved from other mod bindings.

- Two players: the mark goes to the connected partner as a reliable event (type 24); his game writes `BUGMARK <n>`
  and a flight file of its own. `<n>` is the slot in the top 4 bits, then a counter.
- Group play (the relay's broadcast mode, `relay_mode` `broadcast`): the mark goes to the players' server (MARK,
  `../core/CORE.md`, "Bug marks"). The server writes `bugmark <n> from <relay id> (<name>) at <UTC ms>` in its own log,
  so the organiser finds every report of a session in one place, and passes the mark to the players near who are
  shown this porter (the ones his presence goes to). Each of their games writes `BUGMARK <n> from <name>` (the name
  the server's roster gave) and a flight file of its own. Nobody else is told: not a player far away, not one near
  who is not shown him. In group play every player has the same slot, so `<n>` is 12 bits of the player's relay id,
  then a counter: the marks of a group seldom share a number (a flight file whose name is taken is not written).
- At most one mark every 2 s and 30 in an hour leave a game (the server keeps the same limit); a press beyond it is
  marked in the player's own log, with `BUGMARK <n> not sent to the server: ...`. Offline, the same.

Tests: `test_diag.py` (two players through the reliable stream) and `test_bugmark_group.py` (group play: four games
in the fake world through the real `coop-world`, with two `coop-swarm` stand-ins near the first player; one F2 gives
`BUGMARK <n>` in her log, `BUGMARK <n> from Ann` and a flight file in the logs of the two players near her, a line
for each stand-in, nothing for the player far away, one line in the server's log; a second press within 2 s stays in
her log; every log's chain holds), with a mutant build that keeps the group mark in the player's own log
(`fake-mark-group.so`).

Place an exclusively copied (never linked) mod in
`<instance>/redirect-data/mod/mod.dll`, config at `mod.json` beside it:

```json
{"role":"host","peer":"127.0.0.1","slot":0,"peer_slot":1,
 "nickname":"porter0","provider":"synthetic","session":8127391,
 "logging":true,"required":true,"impairment":false,"fault":"none"}
```

The client swaps role and slots and uses the same freshly generated nonzero
session. A cryptographic OS nonce is generated independently per process. The
nickname is local configuration only; protocol 1 has no nickname field. The strict
flat JSON schema rejects duplicate/unknown keys, invalid numbers/types, trailing
content, escapes/non-ASCII strings and configs over 8192 bytes (4096 until route challenges). Config strings
have no path authority. Logging exclusively creates `mod-<pid>.log` beside config;
that directory must already exist, be private, and under redirect-data when
loaded by the proxy. Config/log ancestors reject symlinks/reparse points and files
with multiple links. Logs are flushed, never truncated. Setting logging false
retains stderr/debug diagnostics. Trusted quiescent instance trees are required;
concurrent rename/replace races are not supported.

### Group play: a config without a partner (built 2026-11-16, not run live)

A config **without `peer`** has no partner: the player is in a group that meets on the players' own server. Such a
config names the server instead:

```json
{"server":"100.90.1.2","slot":0,"nickname":"Porter","provider":"game","session":305419896,
 "required":true,"logging":true,"game_thread":true,"puppet_probe":true,"partner_tag":true,"help_page":true,"server_info":true,
 "others":15,"relay":"100.90.1.2:49100","relay_key":"w305419896","player_id":281474976710657,
 "online_server":"http://100.90.1.2:49100/w305419896/auth/ds","discovery_sha256":"<the pinned hash>"}
```

| Key | Rule |
|---|---|
| `peer` | absent: this is what makes it a group config. With `peer` everything is as before |
| `server` | required without `peer`: the server's numeric unicast IPv4 address (`127.0.0.1` for the player who runs it). Also allowed beside `peer`, for a partner and a server on a third PC |
| `relay`, `online_server` | their address must be loopback, the partner's (`peer`) or exactly `server`; anything else is refused when the config is read |
| `session` | the group's number: every player of a group has the same one (each pair's core session is derived from it and the two ids) |
| `player_id` | this player's number on the relay, 1 to 999999999999999 (the parser takes integers of at most 15 digits). It must be stable and say nothing about the player: the launcher makes it once from 49 random bits and keeps it in its settings; it is never the Steam id. On a server that takes player keys it is the number made from the player's key (`world/README.md`, "Identity"). The relay refuses a second game with an id that is in use |
| `relay_key` | the group's key, the one the server was started with; on a server that takes player keys, this player's relay token, which the launcher takes from the server just before the game starts (the same field, at most 32 letters and digits) |
| `online_server` (group) | `http://SERVER:PORT/KEY/auth/ds`; on a server that takes player keys `http://SERVER:PORT/KEY/t/TICKET/auth/ds`, with the sign-in ticket the launcher took (good for 30 minutes until the game signs in). The mod passes the address on as it is |
| `strand_notices`, `strand_token` | with `online_server`: lines in the game's info log about this player's builds on the server, read with the notice token the launcher took ("Strand notices", below); the launcher writes both |
| `build_received` | with `online_server`: other players' structures that server hands the game are built at once, without the game's range, placement and area checks ("Received structures built", below); off by default; the launcher writes it in group play from its setting (on unless the player turns it off); live: served bridges are built straight from the answer; received rain shelters were still removed before the area check was skipped (2026-11-17, not run since) |
| `build_social` | with `build_received` and `game_thread`: the structures built at once carry their builder's name and the server's like count, and the game reads its like history every 3 s, so likes others give reach the builder at once ("Builder names and likes on received structures", below); off by default; the launcher writes it whenever it writes `build_received` on; not run in a game |
| `offer_strand` | with `online_server` and `strand_token`: the structures this player's save already holds are offered to that server through the game's own upload, one at a time, while the server says his older strand may be ("Offering your existing strand", below); off by default; the launcher writes it on in group play with `strand_token`, so the player's `offer_old` on that server decides; live: all 26 own structures of an Episode 3 save offered in about 3 minutes |
| `help_page` | hold F1: the co-op keys on the game's common telop ("The F1 page", below). The launcher turns it on |
| `chat` | Y: text chat through the server ("Text chat", below); requires `online_server` and `strand_token`. The launcher turns it on with the notice token |
| `quick_chat` | hold X: quick-chat wheel of eight fixed lines ("Quick chat in group play", below; Y is taken by text chat); requires `chat`. Off by default; the launcher writes it beside `chat` when the player set `quick_chat=1` in `launcher.ini` |
| `server_info` | P: the server, who is online and its rules on the game's common dialogue ("The server page", below). The launcher turns it on |
| `player_map` | the other players on the game's map ("Players on the map", below); requires `online_server`, `strand_token`, the game provider and `game_thread`. The launcher turns it on with the notice token |
| `group_markers` | the pins each player puts on his map shown on the others' maps ("Map markers shared", below); requires `online_server`, `strand_token`, the game provider, `game_thread` and no `peer`. Off by default; the launcher does not write it yet |
| `server_world` | the server's id: only that server's structures stand in the world ("A world that is the server's", below); requires `online_server`, `strand_token`, the game provider and `game_thread`. The launcher sets it from the server's rule `world` |
| `test_mode` | the launcher writes `{}` when the server's rules say `test_mode` on ("Test mode", below): material crates on U; blood, stamina and battery kept full, switched with F3 |
| `relay_mode` | `"pairs"` (default) or `"broadcast"`: how other players travel through the relay ("Other players", below); requires `relay`. Every player of a group uses the same mode: the server never puts players of different modes near each other |
| `show_others` | `"everyone"` (default), `"friends"` or `"nobody"`: who of the players near this player the server shows him (broadcast only, sent in every HELLO; `world/README.md`, "How many players one player sees"). The server's own record of his choice, set from the launcher, comes first; `friends` needs a server with player keys. Requires `relay_mode` `"broadcast"`. A server from before this refuses a HELLO with anything but everyone |
| `group_pings` | B pings where this porter stands, L likes the nearest other player within 25 m, through the broadcast relay ("Pings and likes in group play", below); requires `relay_mode` `"broadcast"`, `others`, `game_thread` and `puppet_probe`. Off by default; the launcher does not write it yet |
| `group_signals`, `group_shout` | the players near who are down, caught by BTs or calling out, told in the info log by name, and their blood and stamina on their tags; with `group_shout` a call within 80 m voiced on the caller's body ("Signals of the players near in group play", below); `group_signals` has the rule of `group_pings`, `group_shout` needs it. Off by default; the launcher does not write them yet |
| `group_handover`, `handover_key` | H hands the cargo this porter holds to the nearest other player within 4 m, and takes what one offers him, the server deciding each step ("Handing cargo over in group play", below); requires `relay_mode` `"broadcast"`, `others`, `online_server`, `strand_token`, `game_thread` and `puppet_probe`. `handover_key`: another virtual-key code than H (not another co-op key). Off by default; the launcher does not write it yet |
| `group_load` | The hand-over key next to another player's truck, bike or floating carrier loads the cargo held onto it, in its owner's game ("Loading cargo onto another player's vehicle", below); requires `group_handover` and `others_vehicles` or `others_carts`. Off by default; the launcher does not write it |
| `group_rescue` | N gives a downed or caught player within 3 m a quarter of this porter's maximum blood, through the broadcast relay ("Blood for a downed or caught player", below); requires `relay_mode` `"broadcast"`, `others`, `game_thread` and `puppet_probe`. Off by default; the launcher does not write it yet |
| `group_bosses` | story bosses fought together in group play ("Story bosses together", below): players near each other in the same `BossBattle` share one authoritative boss health bar over the broadcast relay's fight channel (kinds 110–114), with nearest-player ownership, hand-off, and safe refusal for unrecognised boss types; requires `relay_mode` `"broadcast"`, `others`, `game_thread` and `puppet_probe`, and no `peer`. Off by default; the launcher does not write it yet |
| `group_boss_replays` | with `group_bosses`: a private-room Boss Battle replay (fact 12) is shared as a story boss too, so a BT boss (whale, titan) can be fought together on demand, without a save at that point of the story ("Story bosses together", "Boss Battle replays as story bosses"). With `group_replays` on as well, that feature still shares the start but leaves the boss's life to `group_bosses`. Off by default; for tests and later for players |
| `group_boss_higgs`, `group_boss_cliff` | experimental human story boss health, separately enabled per kind; require `group_bosses`. Both **false by default**, pending live verification. Higgs covers `HiggsFistfight`, `M650Beach` and a bare `BossBattle` with Higgs's own actor up (the Boss Battle replay 290 sets no arena flag); Cliff covers `MemoriesOfCliff`, `WW1` and a bare `BossBattle` with Cliff's own actor up (replays 293 and 294 set no arena flag; 292 sets `WW1`). No stagger reader yet |
| `group_boss_higgs_unit_rva`, `group_boss_cliff_unit_rva` | exact actor-unit vtable RVAs for the respective human boss, as unsigned decimal JSON numbers (aligned to 8 bytes, at most 32 bits); 0 = unknown, refuse. Higgs defaults to `65190008` (`0x3e2b878`, `DSHiggsGameActorUnit`, measured live in the Boss Battle replay 290); Cliff defaults to `65185968` (`0x3e2a8b0`, `DSCliffGameActorUnit`, measured live in the Boss Battle replays 292-294). Never use an arbitrary nearby NPC's unit |
| `group_ziplines` | a zipline network across players: the links between this world's ziplines checked against the game's own rule and repaired, this player's zipline levels said to the server ("Zipline networks across players", below); requires `build_received`, `strand_token`, `game_thread` and `puppet_probe`, and no `peer`. Off by default; the launcher does not write it yet |
| `gestures` | NumPad 1-5 play one of the game's in-game gestures on this porter, carried to the others by the mirrored animation controls ("Gestures", below); requires `game_thread`, `puppet_probe` and `partner_animation`. Off by default; the launcher does not write it yet |
| `parked_vehicles` | the vehicles this player leaves are told to the server, the others' stand here as real vehicles of the game, the first to get in has one ("Vehicles left for the others", below); requires `online_server`, `strand_token`, `game_thread` and `puppet_probe`. Off by default; the launcher does not write it yet |
| `group_together` | a standard order this porter completes with other players near is said to the server, which credits them with likes; each game tells its own credits in the info log ("Deliveries made together in group play", below); requires `relay_mode` `"broadcast"`, `others`, `game_thread`, `puppet_probe`, `online_server` and `strand_token`, no `peer`. Off by default; the launcher writes it in group play with the notice token |
| `group_roster` | hold O for the players on this server (near and far, distance, direction, state) and, while it is held, ] and [ to watch one ("The player list in group play", below); the rule of `group_pings`. Off by default; the launcher does not write it yet |
| `spectate` | watch another nearby player's delivery through a camera the mod pushes on the game's camera stack (free-follow write on the porter's camera as fallback), local keyboard/mouse held back, Esc to return ("Watching another player", below); requires `others`, `relay`, `game_thread` and `puppet_probe`, and no `peer`. Off by default; the launcher does not write it yet |
| `others_death_pose` | smooth collapse-and-respawn transition for downed other players in group play ("Death animation for other players", below); requires `puppet_probe`, `others`, and no `peer`. Off by default; the launcher does not write it yet |
| `slot` | still required (0..15), but no port is bound from it |
| refused without `peer` | `role` other than `none`, `peer_slot`, `bind`, `partner` other than `off`, `join_at_host` and every `share_*` setting that is on: they need the partner and would silently do nothing |

What the mod does differently: the direct socket is never opened (the log says `NET no partner (group play): the
direct socket is not opened`), and nothing the two-player core asks to send leaves the process. Other players come
through the relay's own connected socket, as in "Other players" below. The other `partner_*` options are accepted
and have nobody to act on, except `partner_tag`.

The proxy reads the same config and refuses to start the mod when `server` is not an address its network policy
reaches (loopback or one listed in `COOP_NETWORK_PEERS`): the config never widens that list
(`redirect/README.md`). So the modded game still talks to loopback and listed addresses only.

Tests: the rules in `unit.cpp` with two mutants (`CONFIG_GROUP`: the partner-only keys accepted and no server
needed; `CONFIG_SERVER_ANY`: any address once a server is listed); `test_probe.py` runs the mod with a group config
on the test transport and counts what reaches the partner's side: nothing, and the core's handshake datagrams from
the mutant build `fake-group-sends.so`. Not run: the Windows socket path in a game (no socket, no bind, the relay alone).

The optional proxy bootstrap is reached on the first D3DCreateBlob/D3DReflect
call, after the Windows loader returns. All 29 names/ordinals are preserved; the
other 27 exports stay forwarded. It reads this config; missing config skips with
an audit record. Malformed config fails closed (exit 125). With required=true,
missing DLL, missing exports or an init failure (a hash mismatch, a signature scan failure, a socket error) exits 125
with `REQUIRED mod failed to load/start; provider or hook unavailable`. Optional
failure is audited. Synthetic mode is for probes only. Game mode cannot claim a
hook exists. The first compiler call must not be made under a loader lock.

The bootstrap has one narrowly scoped, trusted-library loader exception:
`redirect-data/mod/mod.dll`, whose CRT startup must perform no mod IO or thread
creation. Socket/entropy/timer DLLs are preloaded through proxy static imports; C++ and
winpthread are linked statically into the mod. The mod's IAT is patched before
mod_init. The general dynamic-module refusal and all file write/reparse/link
rules remain unchanged. This is not a sandbox for arbitrary third-party DLLs;
DllMain code precedes IAT patching. Only deploy this reviewed artifact. The
original private compiler DLL is also loaded from beside the proxy, and patched
before invoking its export. Driver/native API coverage limits from the redirect
README still apply. No real-game compatibility or loader-lock proof is claimed.

`identity.h` pins a SHA-256/128 manifest over core and adapter production sources.
`build_id.py` checks it, never silently updates it. On deliberate source changes,
review then run `python3 games/death-stranding/mod/build_id.py --write`. The adapter
puts this complete hash on wire and verifies it before translating to the core's
unchanged hash. Checksum failures are preserved. Compiler flags are not in this
source identity: mutant builds deliberately retain identity so only their intended
protection differs. Never deploy mutants as production.

## Pose exchange (read-only)

Real poses over the existing presence transport. **Read-only: no game writes, no actor, no puppet, no hook, nothing beyond
127.0.0.1.** `applyRemote` only logs the interpolated remote pose. This is research evidence code: the object lifetime across
reload/death, vehicles, the slow selection path and the visual cutscene gate are still UNKNOWN (see `game_offsets.md`).

Pieces (all game-free tested with fake memory in `pose_test.cpp`, mutants in `test_pose_mutants.py`):

- `PoseReader` (`pose.h/.cpp`) is built on the discovery `Sampler`: the same hash-gated signature scan, guarded double-read
  copies and chain recheck, and the same `Sampler::selectPlayer` H1 fast path as the discovery log. It returns
  `{available, reason, position[3] f64, rotation[9] f32, coherent}` for: manager global -> selection record (index, mode 1,
  kind 2, null pointer) -> `player = *(manager + 0x48 + 8*index)` -> local-human bytes `player+0x78/0x79 == 01 00` ->
  `entity = *(player + 0x70)` -> position (3 x float64 at `entity+0xc8`) and rotation (3 x 3 float32 row-major at
  `entity+0xe0`). `available` is false, with a reason, for: `manager null` (main menu), `manager unreadable`,
  `slow selection path`, `bad index`, `selection unreadable`, `player null`, `player slot unreadable`, `player unreadable`,
  `not local human`, `entity null`, `pose unreadable`, `non-finite pose`, `incoherent chain` (a pointer changed during the read).
  These are guarded copies off the game thread, not typed game calls, and not an atomic snapshot.
- `GameProvider::readLocal` converts to `ds::State`: `position = (game x, game z, game y)` (the adapter has Y up, the game z up);
  yaw from the forward row (`rotation[3..5]` = m10, m11, m12, called "row 2" in `game_offsets.md`), `phase = 0`, `flags = 0`.
  **Yaw convention** (the same as `SyntheticProvider`, which uses `atan2(vx, vz)`): `yaw = atan2(game fx, game fy)`; yaw 0 faces
  game +y, +90 degrees faces game +x. For a map heading `h = atan2(dy, dx)` this is `yaw = 90 - h`. The core interpolates yaw along
  the shortest arc, so the convention only needs to be consistent, and it makes yaw agree with the velocity direction. Live numbers:
  forward (-0.131, -0.991, 0) gives -172.5 degrees; the measured walk heading of -97.3 degrees gives -172.7 degrees (tested within 0.5).
  Facing straight up or down keeps the previous yaw.
- Velocity is the finite difference of the last two coherent samples, clamped to 20 m/s. It is zero after a gap over 500 ms or a jump
  over 5 m; a jump also sets the core's `Teleport` flag (kept until a presence packet carrying it has been sent, because the core
  drops a fast move without it as impossible motion).
- `isInCutsceneOrLoading()` is true exactly while `readLocal` is unavailable (menu, loading, death). **The visual cutscene gate is
  UNKNOWN**: a cutscene with a valid pose is not gated.
- `self_tick` (bool, default false, **required true with provider "game"**): a thread calls the same tick path as `mod_tick` at a fixed
  20 Hz (absolute deadlines; a stall costs ticks, they are never replayed in a burst) and is joined at shutdown. This is a stand-in until
  a game-thread hook exists. With `self_tick`, an external `mod_tick` is a validated no-op. `mod_status` reports `self_tick.ticks`
  and `pose.available`/`pose.reason`.
- Startup with provider "game": an unavailable pose at init (the main menu) is normal; presence stays gated until a pose is available.
  Startup is still refused for real failures: config errors, a missing or wrong executable pin (`discovery_sha256` is mandatory),
  hash mismatch, signature scan failure, an existing presence log, socket errors, and any non-Windows host library.
- The presence log `redirect-data/mod/presence-<pid>.jsonl` is created exclusively next to the mod log, flushed per line, at most
  4 lines a second, bounded by `presence_log_max_mib` (default 8, hard max 32; the discovery `Budget`). Hitting the cap or a write
  failure stops the log with a message and not the mod. Each line: `t_us` (the monotonic clock all processes on a host share),
  `local` (`available`; if available adapter-axis `x`, `y` up, `z`, `yaw_deg`, `speed`; otherwise `reason`) and `remote`
  (`visible`, `stale`, `snapped`, `delay_ms`, `late`; if visible `x`, `y`, `z`, `yaw_deg` of the interpolated render, `delay_ms` behind real time: 120 ms on a quick link, more on a slow one; `late` = shown past the newest sample).

Config for slot 0 (host) and slot 1 (client); ports are `49000 + slot`; use one freshly generated nonzero `session` for both;
copy `discovery_sha256` from the pinned executable entry in `profile.json`:

```json
{"role":"host","peer":"127.0.0.1","slot":0,"peer_slot":1,"nickname":"porter0","provider":"game",
 "session":8127391,"required":true,"self_tick":true,"presence_log_max_mib":8,
 "discovery_sha256":"9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b"}
```

```json
{"role":"client","peer":"127.0.0.1","slot":1,"peer_slot":0,"nickname":"porter1","provider":"game",
 "session":8127391,"required":true,"self_tick":true,"presence_log_max_mib":8,
 "discovery_sha256":"9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b"}
```

Both go to `instance/redirect-data/mod/mod.json` of their slot. `fault` is synthetic-only; `impairment` (a 15..65 ms presence delivery delay) also works in a real game, for lab runs
of two copies on one PC that stand in for an internet link. `link` (`"none"`, `"internet"`, `"poor"`; `link.h`) is the fuller stand-in: every
received packet of every kind is lost or delayed by the profile (`internet`: 2 %, 40..80 ms; `poor`: 12 %, 100..300 ms), the same way in every
run. The log says `LINK stand-in ...` at the start, `LINK ... lost N of M` every hundred losses, and `LINK partner shown N ms behind`
whenever the presentation delay has moved by more than 30 ms (that line also appears on a real slow link). When the config names no
profile, the environment variable `COOP_LINK` may name one, so a test run can put any setup on the stand-in link.

**Live exit test (the verifier).** Start both instances with these configs and load a game in each. The owner walks Sam in slot 0
(a straight line of at least 20 m, then a turn on the spot) while slot 1 stands still, then the reverse. Slot 1's
`presence-<pid>.jsonl` must show slot 0's track: for every line with `remote.visible` true, `stale` false and `snapped` false,
the remote `x`, `y`, `z` must be within 0.5 m and `yaw_deg` within 10 degrees of slot 0's `local` track at `t_us - 120000`
(interpolate between slot 0's lines; both files use the same clock). Then repeat in the other direction. At the main menu both
logs show `local.available:false, reason:"manager null"` and no presence is sent. Known limitation to look for: the core treats any
quantised height change as a jump (`snapped:true`, no interpolation), so walking on a slope will hold the older sample for up to one
send interval (about 0.2 m at a walk), which still passes the 0.5 m bound but is visible in the log.

Game-free checks: `make -C games/death-stranding/mod pose-test` (PoseReader reasons, conversion, velocity, gate, presence log, schedule
and 33 mutants), `test_probe.py` (the `game_provider_fake` case: two fake-memory game-provider mods, menu startup, gating, both
directions of the track, return to the menu). The fake-memory case lives in the test-only `fake.so`; it is not available in
production libraries and it is **not** a Windows run. `run_mod_probe.py` has no `game-provider-fake` mode: the Windows probe has no
game memory to read, and the fake image is compiled only into the host test library.

## Reproduce in the sandbox

From the repository root, with the existing compiler installations:

```sh
make -C games/death-stranding/mod test all
python3 -B -m unittest discover -s games/death-stranding/tests
make -C games/death-stranding/core test
make -C games/death-stranding/redirect test all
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
`make -C games/death-stranding/mod test-udp` is an additional host real-UDP test
for an environment that permits sockets; it is expected to fail in this sandbox.

## Ordered Windows verifier commands (no game required)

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
   make -C games/death-stranding/mod all
   make -C games/death-stranding/redirect all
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

## Timing design, diagnosis and regression evidence

The original adapter used `GetTickCount64`, relative `sleep_for(2ms)` in the
network worker, and relative `sleep_for(10ms)` in the probe. At the default
Windows timer resolution these can wake on roughly 15.6 ms boundaries; adding
work before each sleep also accumulates drift. More significantly, the worker
stamped the last game-thread cached pose with **send time**, hiding its age,
and the game thread applied a render computed at the previous network wake.
At this trajectory's maximum speed, two extra 15.6 ms ages can contribute
0.462 m. The fake transport's host scheduler did not reproduce those ages.
These are code-level defects; the supplied Windows runs alone cannot tell how
much each contributed to position error.

Run B's 208 samples prove that RTT **was** measured: the old sample collector
required `rttMs()>=0`. There is a concrete end-of-run race in `mod_probe` and the
runner: probes start sequentially; the earlier probe prints status, shuts down,
and sends BYE while the later one can still be ticking. Core receive(BYE) resets
RTT to -1, but the adapter's ever-paired flag and sample history survive. This
explains how a good connection can end with exactly that combination; a timeout
can also reset RTT. Probe metrics now retain the last valid measured `rtt_ms`,
while separate `current_rtt_ms` and `connected` report live core state. `handshake`
continues to mean ever paired. Core BYE/reset semantics are preserved. Error
samples after first-second warmup no longer depend on a successful ping, so an
RTT failure cannot silently remove bad samples. First-pong time proves early
measurement independently of final connection state.

Both DLL and probe now own scoped `timeBeginPeriod(1)` requests, paired with
`timeEndPeriod(1)` on shutdown and exception paths. No persistent settings change
is made. QPC is converted by quotient/remainder to microseconds without a
per-process epoch or multiplication overflow; wire time stays integer milliseconds.
Absolute 2 ms network and 10 ms probe deadlines skip missed periods rather than
catching up in bursts or accumulating drift. Probe dt is measured, not assumed.
Cached local poses carry their **sample** timestamp onto the wire; repeated/stale
samples are not retransmitted with fabricated new timestamps. Rendering happens
at actual game-thread apply time. Real game providers remain unavailable stubs.

The first ping is immediate after ACK, then retries every 100 ms until the first
valid pong; established sessions use 1000 ms. A bounded set of 16 outstanding
ping timestamps permits delayed pongs after a retry, consumes each timestamp once,
and preserves nonce/session/checksum/time validation and the 2000 ms RTT envelope.
Overwriting the single pending timestamp on every fast retry was caught by the
500-session lossy-link fuzzer during development and fixed. Early RTT is a tested
loopback requirement, not a guarantee under indefinite packet loss or process
suspension. The runner asserts the first valid pong is inside the first second.

Always-on `timing` JSON uses allocation-free fixed histograms (microseconds).
`bucket_upper_us` contains inclusive bounds; the final bucket is overflow.
Each histogram has count, mean, maximum and bucket counts:

- `network_tick`, `provider_tick`: actual worker and game/probe tick intervals.
- `presence_send`: presence-only send attempt intervals, excluding control traffic.
- `sample_age`: age of the cached local pose at send time.
- `receive_to_apply`: dequeue from UDP to first subsequent game-thread apply,
  including synthetic impairment. Coalesced accepted packets count as one batch,
  measured from the earliest unapplied packet. This does not measure time waiting
  inside the OS socket queue or assert a snapshot has reached its playout time.
- `delivery_lateness`: pending delivery beyond its scheduled due time, separating
  scheduler overshoot from the deliberate 15..65 ms impairment.

Clock fields report source, frequency, nominal quantum, minimum observed positive
microsecond step in 4096 startup reads (0 means none observed), and the 1000 us
wire quantum. Ping attempt/valid-pong counts and first/last times are milliseconds
relative to init; -1 means no event. Refusal runs normally have no pings/pongs.
Histogram totals and early RTT are exercised in the actual adapter tests.

### Why 120 ms delay and the unchanged bounds

The synthetic path is x=10 sin(wt), z=5 sin(2wt), w=2pi/6 s^-1. Maximum speed
is sqrt(2)*10*w = 14.81 m/s and maximum acceleration is at most
sqrt(10^2+20^2)*w^2 = 24.52 m/s². The 120 ms playout delay covers a normal
50 ms send interval plus up to 65 ms injected delivery jitter with 5 ms margin.
Pose-cache age (normally <=10 ms) can occasionally exhaust that margin; using
its true timestamp lets the existing bounded dead reckoning cover a small gap
rather than shifting the whole trajectory. 120 ms is the least delay. Since 2026-11-12 the core raises it when
samples arrive later than that covers (95th percentile of their lateness plus two send intervals, at most 500 ms,
moved at a tenth of real time; `core.h`), and every comparison here uses the delay of the moment. The core's
150 ms extrapolation cap, horizontal-only motion, freeze/staleness, teleport,
floor, speed, reorder, build and session protections remain active.

At a 50 ms sample spacing the linear interpolation curvature error is bounded
by a*h²/8, about 0.008 m. Residual 1 ms wire quantisation contributes at most
about 0.015 m of time-position error. The 0.30 m p95 and 0.45 m p99 bounds
correspond to about 20.3 ms and 30.4 ms of residual timing error at maximum speed,
well above normal interpolation/quantisation error, but below the old two-wake
age error. These are engineering acceptance budgets for this loopback impairment,
not universal guarantees for arbitrary network loss. A 150 ms extrapolation
can itself incur about a*t²/2 = 0.276 m curvature error; longer outages freeze,
not extrapolate without limit. No-interpolation instead advances the target by
120 ms, up to 1.78 m at maximum speed, so it must fail the same oracle.

`make -C games/death-stranding/mod timing-test` runs 100 fixed seeds using a
fake clock, independent provider/network wakes, random scheduling delays and
15..65 ms packet delay. Legacy mode reinstates 15.6 ms clock quantisation,
coarse relative sleeps, send-time stamping and cached rendering; it must fail
these same bounds. Fixed mode uses QPC-like time, the production deadline
arithmetic, true sample timestamps and apply-time rendering. Across these seeds
fixed worst p95/p99 were 0.0313/0.0344 m; legacy worst p95/p99 were
0.6765/0.7809 m. Dropping the first three pings still yields a valid pong by
319.5 ms; the old 1000 ms retry mutant fails the first-second oracle at about
3020 ms. These are host model results, **not** a Windows stability claim.
The core also tests a delayed pong crossing a retry and rejects its replay;
the pending-history mutant must fail that assertion. All original safety mutants
and both adapter mutants remain required. `make core test` and Python discover
include these timing regressions. The runner collects process/assertion failures,
emits all cases and diagnostics, checks original saves in finally, then exits
nonzero if any case or any repeat failed. Mutant failure messages appear on stderr
and in JSON `failures`; inspect the named oracle rather than any nonzero exit.

## Still unknown

Windows DLL loading, proxy bootstrap and required-mod process exit, Winsock
startup/binding, two-process scheduling, actual UDP mutant results and native Windows
cleanup need the verifier. The standalone probe loads mod.dll directly; it does
not prove proxy policy coverage. Static analysis now identifies six unique signature
candidates and layout hypotheses in `game_offsets.md`; live object semantics, hook
address/thread, actor lifetime, patch compatibility, Steam multi-client behavior and
save redirection in a real game remain unknown. No game was run and no real install,
save, Steam setting or runtime authorization was changed.

## Read-only live discovery (opt-in, runtime still unproven)

A separate discovery worker is selected only by `discovery:true` and
`provider:"game"`. This bypasses the GameProvider, presence and networking (and is exclusive with `self_tick`);
`mod_tick` does no sampling. No game callback, hook, function call, vtable call,
actor creation, game memory write or presence transmission is installed by this
component. The proxy's existing bootstrap and redirect IAT hooks are unchanged.
Init must still occur outside loader lock. Shutdown joins the worker; the caller
must not unload the DLL without shutdown.

Place the strict flat config at `instance/redirect-data/mod/mod.json` (the
proxy's reviewed config location). Add these fields to the ordinary instance
config, retaining role/peer/slot/peer_slot/nickname/session/required:

```json
{"role":"host","peer":"127.0.0.1","slot":0,"peer_slot":1,
 "nickname":"discovery","provider":"game","session":123,"required":true,
 "discovery":true,
 "discovery_sha256":"9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b",
 "discovery_hz":10,"discovery_max_mib":32,"discovery_animation_slots":0}
```

Copy `discovery_sha256` from the pinned executable entry in `profile.json`;
never re-pin automatically. The worker obtains the host executable's actual path
with GetModuleFileNameW, opens that file read-only and hashes it with BCrypt
SHA-256 **before any mapped-image read**. Both the supplied and computed hashes
must equal the reviewed pin. It scans executable sections of the mapped main PE,
requires one match per signature across all sections, validates masked RIP
operands and non-executable mapped-section targets, and requires both manager
references to agree. `generate_discovery_signatures.py` checks exact parity with
`find_signatures.py`; there is no historical-RVA fallback.

Every memory copy checks the full span with VirtualQuery and uses
ReadProcessMemory on this process, checking success and exact length. This is the
MinGW-compatible kernel-guarded equivalent to SEH around a dereference. A page
becoming inaccessible after VirtualQuery yields a failed copy, not a C++ load
through an invalid pointer. Two copies must agree; chains are rechecked after
sampling. **These checks cannot make an asynchronous snapshot atomic or prove
object type/lifetime.** An ABA reuse or stable freed allocation may be readable.
No log alone establishes safe production game reads.

The six signatures supply manager, save-dialog, baggage and sound globals.
The current evidence does **not** supply the manager-to-Player selection layout,
WorldNode/controller/animation/vehicle/BB owners, velocity virtual return storage,
or a cutscene function result. Default discovery logs their regions as null,
logs manager/global bytes, and does not invent links. To test an independently
reviewed pointer slot in this pinned module, optional decimal integer fields
`discovery_player_rva`, `discovery_worldnode_rva`, `discovery_controller_rva`,
`discovery_animation_rva`, `discovery_vehicle_rva`, `discovery_bb_rva`,
`discovery_velocity_rva`, and `discovery_angular_velocity_rva` identify **pointer
slots relative to the module base**, not object addresses or functions. Each
slot must lie in a non-executable section. The header records the supplied RVAs.
These are explicit experimental candidates, not validated owner paths. Do not
supply a guessed RVA. Once a Player candidate exists, +0x70 is followed and the
H3 flags, both 24-byte position windows, 60-byte transform and velocity object
slots are recorded. Other reviewed roots expose H6/H8/H10/H12 candidates.

Animation slots default to **zero** because readable pages do not prove valid
indices. Only set `discovery_animation_slots` after independent metadata bounds
are established; max 32. Records follow manager+0x58 and `records+0x20+24*i`.
H13 uses signed count +0x328, capped at 64, array +0x330, entry+0xc; invalid arrays
are explicit. H11 also follows the speculative Player+0x54d0/+0x50 candidate and logs the
record +0xc8 value; H14 captures global-object bytes only. No cargo ID semantics or
sound/visual gate result is claimed. Calling those exports is forbidden here.

Logs are exclusively created as `redirect-data/mod/discovery-PID.jsonl`, compact
schema-1 JSONL, flushed per record. A header contains actual build hash, base,
signature matches/targets, candidate root RVAs and limits. Samples have monotonic
`t_us`, `coherent`, and `regions`: each readable region contains address, raw
hex, float32/float64/u32 alternatives, and (for >=24 bytes) raw 16+8 and numeric
float32x4+float64 split interpretations. Non-finite numeric interpretations are
null; original bits remain in hex. Unreadable regions are null. Incoherent chain
samples are excluded by the analyser. Default 10 Hz, hard max 20 Hz (no catch-up
bursts); default 32 MiB, hard max 64 MiB. Hitting a limit or failing identity/
scan/read setup stops the worker with a loud debugger/stderr message and bounded
error record; it never falls through to a provider. A stopped worker does not
prove mod shutdown or game exit. A kill file `instance/discovery.stop` stops
sampling within one interval plus any in-progress guarded read/flush. Create it
from the verifier, outside the game; remove it only before a new reviewed run.

```sh
python3 -B games/death-stranding/mod/analyse_discovery.py /path/to/discovery-PID.jsonl \
  --actions open-menu walk run jump crouch enter-vehicle cutscene
```

Pass only actions actually observed. The report covers H1–H14 and lists exact
missing actions for each hypothesis plus remaining semantic evidence. It decodes
raw bytes independently, compares scalar candidates, motion, finite differences,
velocity vector axis permutations, speed, discontinuities, local flag stability,
rotation orthonormality, transform prefix/final word, move bounds, animation
variation, BB value/suppression and the narrow save predicate. Units remain
unknown until a measured 10 m walk. A zero-motion log cannot confirm movement,
even with action annotations; equal speeds with swapped axes are flagged.
All semantic verdicts stay unconfirmed: this mode supplies evidence for review,
not the independent object identity, typed lifetime and action-ground-truth
proof the hypotheses require. Sound/visual cutscene results stay unavailable.
Malformed, wrong-build, ambiguous-signature or error-containing logs are refused.

Game-free checks (no Windows execution):

```sh
make -C games/death-stranding/mod discovery-test test all
python3 -B -m unittest discover -s games/death-stranding/tests -v
```

The production sampler is tested against a fake mapped PE and memory reader,
including null/unmapped/torn reads, identity, zero/duplicate signatures, invalid
RIP targets, section/address bounds, save-array bounds, chain changes, log/rate
caps and stop files. Every such guard has an independently failing mutant oracle.
The analyser has static-log and swapped-axis mutants. These do not establish
Windows API behavior, filesystem isolation or game compatibility.


## Puppet call-point research

`python3 -B mod/find_message_calls.py "<game dir>/ds.exe"` (from the repository
root) inventories the pinned executable's PeekMessageA/GetMessageA import call
candidates and containing exception-directory ranges. It opens the file read-only
and refuses another hash. See `game_offsets.md` for independently disassembled
results and the application callback chain. A message-pump thread and a safe
world-mutation phase are still unverified; no puppet is created by this tool.


## Experimental game-thread dispatch and one-shot actor probe

Defaults retain read-only pose exchange. A game-provider config may select
`game_thread:true` instead of `self_tick:true` (the two are exclusive). It also
requires `COOP_THREAD_TRACE=1` in the disposable process environment and enforced
networking. The proxy waits for an empty PeekMessage return on its startup thread,
non-nested dispatch, and the reviewed main-loop stack. It calls the versioned
`mod_game_thread_tick` ABI at most 20 times a second. The mod independently checks
the real Windows stack, ABI fields, thread identity, caller and network attestation;
its lifecycle try-lock skips bootstrap/shutdown contention. External `mod_tick`
is a no-op in this mode. Hash-gated unique code signatures and reviewed branch
operands are verified before callbacks are accepted. Thread IDs are bound per run,
not taken from a previous observation.

`puppet_probe:true` additionally requires `game_thread:true` and `required:true`.
It validates the resource-getter/creator/transform/removal functions at init but
calls none until an operator arms this process. The native Sam resource is quarantined: arming now records
`resource_rejected` before creation. There is no config bypass. A future resource
backend needs an independently reviewed creation context. Use a disposable copy, normal loaded
gameplay, a stationary Sam and a closed pause menu. A valid pose is not a proven
visual-cutscene or loading gate. The experiment has no supported mid-game DLL
unload/reinitialization path: the proxy retains the module for process lifetime.
Stop the test process when finished.

Example additional config fields (retain role, ports, session and the pinned
`discovery_sha256` from the normal game config):

```json
{"self_tick":false,"game_thread":true,"puppet_probe":true,"required":true}
```

After fresh isolation/module/network probes for the matching production DLLs and
an authorized supervised launch, run from native Windows Python:

```sh
python mod/probe_puppet.py --log "<instance>/redirect-data/redirect-<pid>-<start>.log" --arm
```

The tool requires an enforced-network/armed-dispatch audit record and the explicit
probe config. It validates process creation time, waits for fresh stationary pose
samples, checks the entity-world manager, then atomically publishes a command
containing this process's PID and creation time beside `mod.json`. An old process's
command is ignored. Without `--arm` it only watches an already armed experiment.
It opens the process with query/read access only and independently reads the
actor/local transforms and model/mover pointers. Evidence output belongs outside
the repository.

The game-free backend exercises creation three metres ahead, one transform change,
and deferred removal with independent local-player and actor readbacks. These
operations have **not succeeded in the game**. The first supervised native call
crashed during component activation because the clone lacked DSPlayerController;
no actor returned and no transform setter ran. See `game_offsets.md`.

The reviewed creator ABI uses a non-null C string name, a 48-byte padded rotation,
null instigator/attack-event pointers and a zero-tagged 16-byte value. The transform
setter consumes 60 bytes. Removal takes a second boolean argument: false selects
queued removal. A removal request would not prove deallocation. Camera, input,
BB, cargo, generation ownership and a safe world-mutation phase remain unknown.

Failures stop further probe operations; unexpected engine/ABI failures may stop
the disposable process. Nothing in this mode talks to the online service. The
same source build must be deployed to both peers before another co-op launch.
Game-free coverage includes actual fake-memory C ABI calls and worker threads,
creation/movement readbacks, command stamping, shutdown exclusion, typed creator
and deferred-remove argument transfer (also run on Windows), plus mutants for
dispatch, world/local identity, one-shot behavior, arguments and readbacks.

## Read-only actor resource discovery

`python mod/find_actor_types.py <disposable-copy>/ds.exe` builds a hash-pinned
static catalog of resource types derived from `HumanoidResource`. It follows
bounded class metadata ancestry and the reviewed `lea rax,[rip+...]; ret` getter
form, then reports data-table/factory candidates. Matches are discovery leads;
no catalog entry approves an engine call. The pinned build exposes distinct
`HumanoidResource` and `DSPlayerEntityResource` tables.

For a loaded disposable process with enforced networking and `COOP_THREAD_TRACE=1`,
run from native Windows Python:

```sh
python mod/read_actor_resources.py --log "<copy>/redirect-data/redirect-<pid>-<start>.log" --max-mib 1024 --seconds 20
```

The reader checks process creation time, exact disposable image path, executable
hash, trace identity and loaded table/getter identity. It opens query/read handles
and scans only committed readable private pages, excluding guard pages. Scans
have byte/time/candidate limits. It rechecks candidate headers twice and reports
partial coverage and failed reads; a missing candidate does not prove absence.
Use `--start-address <next_address>` to continue a capped scan. Restart after an
enumeration timeout before the first readable region (`next_address:0x0`).
Output contains addresses and resource type names, never heap contents; keep
reports outside the repository. Concurrent stable reads cannot prove object
lifetime, ownership or a safe spawn contract. The reader never creates an actor
and never changes the native Sam-resource quarantine.

`python -m unittest test_actor_resources` (inside `mod`) exercises synthetic
metadata, ancestry, decoys, hash refusal, torn reads and scan bounds.
`python test_actor_resource_mutants.py` removes nine guards and requires the
unchanged suite to fail. Native Windows `test_actor_reader_windows.py` also
checks process identity, the actual OS-granted query/read rights, region layout
and an independently allocated fixture buffer.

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
[`world/README.md`](../world/README.md), "A swarm of stand-in players"; every option is in the comment at the top of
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

## What the partner carries (`carry_visual`, off by default)

With `"carry_visual": true` in `mod.json` (requires the game provider), the mod reads what its porter carries four
times a second, read-only (`carry_visual.h`; the layout is in `game_offsets.md`, "Carried cargo"), and logs it on every
change: `CARRY porter carries 2 entries; 125983117 BackPack stack 0 level 0 x2; ...`. In partner mode (`peer` or `own`)
it sends that summary to the partner as CARGO events of type 6 (at most 16 entries: item, slot, stack, level, count),
once it has been the same for 0.5 s, at most once a second, and again after every reconnection. The partner's mod
keeps the latest complete summary and logs `CARRY partner shows ...` (or `shows nothing` after a put-down or a
disconnection). It never creates, moves or deletes cargo: a cargo record held by the partner body would be the game's
real cargo, counted as this porter's. Instead the partner body shows what the partner carries on the backpack as plain
cases (`cargo_stack.h`): one of the game's cargo case meshes per item (at most 12), each item's own carried-case model
and appearance (its definition found by the item id; the record's variant bit travels in the summary; a plain case for
anything else; packaged weapons and construction machines in the cases the game draws for them; body bags and carts never), with no record, carrier or collision, packed in two
columns by size on the copy of the backpack the body wears (or on the body without one), moved every tick, removed when the summary shrinks, the body hides or a game event starts, and
forgotten without a call when the world is replaced (`STACK N cases on the partner`, `STACK N cases removed`). Lab
commands in `puppet.ride`: `stack N` draws N cases whatever the partner carries, `stack auto` returns to the summary,
`stack off` draws none, `stack at OX OY OZ UX UY UZ` (offset and stacking direction) and `stack across AX AY AZ
COLUMNS` move them (anchor axes right, forward, up, in metres). Tests: `cargo_stack_test.cpp` (fake engine; mutants
EXTRA, LEAK and COLUMN) and the variant check in `carry_visual_test.cpp` (mutant VARIANT). `coop-partner --carry SPEC` plays the partner's side: SPEC is `hash[:slot[:count]],...` (slots 1 BackPack,
6 LeftHand, 7 RightHand; `none` for nothing); `--carry-drop-after S` puts it all down S seconds after connecting; what the
game's porter carries is printed as `CARRY the porter carries ...`. Tests: `carry_visual_test.cpp` (fake memory, two
copies through the real core with loss and an outage, seven mutants in `test_game_thread_mutants.py`) and
`test_partner_carry.py` (two stand-ins on loopback, one restarted).

## Session notices in the game's info log (`notices`, off by default)

With `"notices": true` (game provider and `game_thread`) the game's own info log, the message feed at the side of the
screen, tells the player what happens to the session (`notice.h`): "<name> joined your session." when the partner
connects and is in the world (a partner whose game is still loading is announced when it has loaded; it waits up
to 3 s for his name, else "Your partner"), "<name> left the session." when the link ends, and
once, after a minute in the world with nobody there since the mod started, "No partner yet. If this lasts, check the
firewall on both PCs." When the partner has been in a cutscene or private room for 2 s
(where his body is hidden) it says "<name> is away (cutscene or private room)." and "<name> is back." when he returns.
With `partner_likes`, a like he sends shows "<name> sent you a like." with the game's like icon. Nothing is shown outside the world (title, loading, game events);
what happened meanwhile is told afterwards, in order, 2.5 s apart; at most four notices wait, and one the HUD does
not take for 30 s is dropped. The name is cleaned like the name tag's.

The mod adds a finished text to the info-log queue with the game's own add function (0x3084d10), under the lock
the game takes, stamped with the UI clock, looking like the game's plain messages; it uses no table item and saves
nothing. The HUD object is found through the UI owner global and checked by its vtable on every call
(`game_offsets.md`, "Info log"). Log lines start with `NOTICE`. `puppet.ride` "notice" shows one test line without
the config. In group play (no `peer`) nobody is expected, so "No partner yet" is never said. Tests: `notice_test.cpp` (mutants BOUND, GROUP_ALONE, LEFT, ALONE_ONCE, NAME_WAIT, WORLD, GAP, AWAY_SETTLE, BACK_PAIRED, LIKE_ICON, JOIN_HOLD). The launcher's play
setup turns it on.

## Test mode (`test_mode`, off by default; built 2026-11-18, live once the same day)

Live (2026-11-18, one real game, Episode 1 save, `"test_mode":{}`): U dropped six crates beside the porter, read back from
the game's cargo records: Chiral Crystals (32), Metals (1000), Ceramics (800), Chemicals (600), Special Alloys (1200),
Resins (800) (the hashes in `testmode.cpp`, taken from the item list with the kit's `listitems.py`).

Live (2026-11-19, one real game): **the gauges of v0.1.0-alpha.1 did nothing.** That build wrote the status block at
player + 0x2b0, which only holds copies the game rewrites every frame (a value written there was gone within a second, the
real one unchanged); its "read full during a sprint" was a porter who had not tired. The mod now writes the real values
and each was checked: with its switch on, a value lowered from outside is back at its maximum within a second, and a
5.5 s sprint leaves stamina at 1000 of 1000; with its switch off (F3) a lowered value stays down.

A sandbox for alpha testers: material crates on a key; blood, stamina and the porter's battery kept full, each switched in the game with F3. The config's one nested object:

```json
"test_mode":{"materials":85,"stamina":true,"blood":true,"battery":true}
```

| Switch | Default (when `test_mode` is there) | What it does |
|---|---|---|
| `materials` | 85 (U) | the virtual-key code that drops a set of material crates; 0: none. Refused: the mod's own keys (F1, F2, Tab, B, L, `passenger_key`, `story_key`), the mouse buttons, Escape, Enter, Shift, Ctrl and Alt. Requires `puppet_probe` (the game's cargo calls) |
| `stamina`, `blood` | true | the gauge kept at its maximum. These three are where the game starts: F3 changes them for the session |
| `battery` | true | the porter's own battery kept at its maximum; a vehicle's is not (below) |

`test_mode` absent: off. Present, even `{}`: on, with every switch at its default. Requires the game provider and
`game_thread`. Unknown or repeated switches, strings and anything nested deeper are refused. The launcher writes
`"test_mode":{}` from the group server's rules (`../world/README.md`, "Server policy", `test_mode`) or, for solo and
two-player games, from the player's Settings box "Test mode (alpha)" (`../launcher/README.md`).

**Materials.** One press asks the game for one crate of each material it has a hash for, with
`CreateBaggage(hash, transform)` on the game thread, as the lab command `puppet.cargo` does: a row across the porter's
back, two metres behind him, 1.2 m apart, half a metre up, upright (`testmode.h` `places`). At most one set every 5 s,
and at most 20 of this player's crates on the ground: a crate counts from its request until 10 s pass without its
record showing up, and then while a record of its item lies in the world within 2 m of where it was last seen (one
record counts for one crate). A crate picked up (carried, location 2), used or gone stops counting. What lies there
is never removed to make room: the press is refused ("20 of your crates are on the ground already", also in the info
log). Of the six materials only resins has a known hash for this build (`game_offsets.md`, "Test mode: material
crates"); the log names the ones left out. In a two-player game with shared cargo the crates are put down by this
porter like any other cargo, so they reach the partner too.

**Blood, stamina and battery.** Ten times a second each switched-on gauge is set to its maximum when it is below it and
both read as sane floats (finite, maximum 0 < m <= 10^6, value >= 0): blood S+0xc0 of S+0xc4 and stamina S+0x110 of S+0x104
in the status component S = *(entity + 0x54e0), and the battery D+0x4810 of D+0x4814 in the component D = *(entity +
0x54c8) (`game_offsets.md`, "Blood, stamina and battery"). A stamina refill also raises its ceiling S+0x108 and a battery
refill clears D+0x47f8, as the game's own recoveries do. Only for the entity that is this porter
(`testmode::statusComponent`).

**F3: the switches in the game.** F3 opens the game's own common dialogue with the three switches and what each is set to.
**Switch** changes the marked one, **Next** marks the next, **Close** or the back button leaves; the dialogue comes back after
each answer with the new state (`debugmenu.h`, `dialog.h`). It opens only with `test_mode` on (a group server's rule), in
the world, outside game events and when no other menu or dialogue is up. The choice lasts until the game closes. The
world goes on running while it is open. `mod_status` `test_mode` has `keep` (what is kept now), `battery_writes` and
`menu` (`ready`, `open`, `opens`, `switches`, `selected`). Live 2026-11-19: opened, every button and Esc.

**F7: the debug menu** (`debugmenu.h` `Panel`, `commands.h`; the full description and the inventory are in
[../docs/debug-menu.md](../docs/debug-menu.md)). With config `debug_menu` (off by default; needs the game provider and
`game_thread`) or test mode, F7 (pad: both sticks) opens a list of categories (players and stand-ins, movement, cargo,
vehicles, enemies, bosses, structures, world, group features, server, diagnostics) and their actions on the common
telop, with a status line and a log. An action is a command for one of the mod's command files, posted to the shared
command path that every command handler now reads before its file (`Runtime::takeCommand`), so it runs the same code a
test driver's file does; a switch (test mode's gauges); or one of the mod's keys pressed after the menu closes. What the
mod cannot do yet (spawning MULEs, BTs, vehicles, cargo by kind, a chosen boss, time and weather) is listed and refused
with its reason. Most commands need `puppet_probe`; without it they say "off here". `puppet.menu` (lab) drives it;
`mod_status` has `debug_menu`. Tests: `debugmenu_test.cpp` (five mutants, the gate's among them) and
`test_testmode.py` `panel` in the fake world. Live once (2026-11-22); what failed there and is fixed is in the doc.

**The gate** (`testmode::refusal`) for every write and every set: the game thread (the feature ticks only from the
game-thread callback), the porter readable, no game event (cutscene, private room, the cargo menu's hand-back), his
state known, and neither down nor caught by BTs (`vitals.h`). The log says when it stops and starts again
(`TESTMODE gauges not kept: a game event runs`, `TESTMODE gauges kept full`).

**What it tells.** The mod log: `TESTMODE on: materials on U (no crate known yet for ...), stamina on, blood on,
battery: not kept full (...)`, `TESTMODE materials dropped: N crates, M of yours on the ground`, `TESTMODE materials
refused: <why>`. The info log (the same queue as the session notices, without needing `notices`): once, in the world,
"Test mode is on: unlimited stamina and blood; U drops material crates."; for each set "Test mode: materials dropped.".
`mod_status` has `test_mode` (`sets`, `crates`, `refused`, `on_ground`, `blood_writes`, `stamina_writes`, `gauges`).

**Left out** (cheap ones that are not known yet, or would need new writes): a vehicle's battery (the vehicle
resource's `+0x130` is the capacity setting, not the charge; the riding vehicle's current charge field is not known:
`game_offsets.md`, "Test mode"), cargo damage (record `+0x30` holds two floats that may be durability, unconfirmed), equipment wear,
timefall, weight and balance, build restrictions.

**Tests.** `testmode_test.cpp` (in `make -C mod game-thread-test`): where a set goes, one set every 5 s, the cap of 20
(a partial set at the cap, nothing at 20, a picked-up crate and one never made stop counting, one record for one
crate, another item or a far crate not his), the refill rule, the gate (each closed: nothing written), only this
porter's block, only the switched-on gauges; mutants `TESTMODE_SHARED_RECORD`, `TESTMODE_FORGET`, `TESTMODE_RATE`,
`TESTMODE_CAP`, `TESTMODE_ABOVE`, `TESTMODE_THREAD`, `TESTMODE_EVENT`, `TESTMODE_DEAD`, `TESTMODE_OWNER`. `unit.cpp`:
the config (defaults, every refused key, malformed objects, the requirements); mutants `CONFIG_TEST_KEYS`,
`CONFIG_TEST_DEFAULTS`, `CONFIG_TEST_NEEDS`. `test_testmode.py` (the fake world, `fake.so`): the gauges written on the
game thread, not in a game event, not while down or caught, again after; nothing without `test_mode`; the info-log
line once; U through the virtual pad asks for a set behind the porter, a second press within 5 s for nothing, one
after 5 s for a set, told each time; a crate taken stops counting. Its mutant builds `fake-testmode-event.so` and
`fake-testmode-rate.so` must fail.

### Live checklist (operator; nothing of this has run)

One test copy, `ep3-28h` baseline, a config with `game_thread`, `puppet_probe`, `virtual_pad` and `"test_mode":{}`:

1. In the world: the info log shows "Test mode is on: ..." once; the mod log has `TESTMODE on` and `TESTMODE gauges
   kept full`.
2. Sprint 20 s: read S+0x110 / S+0x104 from the process each second (the stamina gauge stays at its maximum; the HUD's
   stamina bar should not fall). Jump from about 12 m: blood stays full. Open the cargo menu, sit down to rest, enter a
   private room: `TESTMODE gauges not kept: a game event runs` while it lasts, nothing written (watch S+0xc0).
3. Let BTs catch the porter, or fall to death: `not kept` with the reason; after the respawn, `kept full` again.
4. `pad.script` `tap U`: a resins crate two metres behind him (`list 5 <stamp>` to `puppet.cargo` logs a record `item=0x782598d` there with
   state `0x107`); the info log says "Test mode: materials dropped."; a second tap within 5 s: `refused: one set every
   5 s`. Pick the crate up (E) and walk: `on_ground` in the status goes down.
5. The other five hashes: put a crate of each material from a terminal's storage on the ground (or find one), stand
   beside it and send `list 3 <stamp>` to `puppet.cargo`; note `item=0x...` per material (the largest crate size each),
   enter them in `testmode.cpp` `Materials` and `game_offsets.md`, "Test mode: material crates", rebuild, and repeat step
   4 (every hash must give that material's crate; a hash the game does not know is silently ignored).
6. Ride a vehicle: its charge is not touched (only the porter's own battery is).

## The F1 page (`help_page`, off by default; the launcher turns it on; live 2026-11-19)

While F1 is held in the world the game's common telop (the caption its HUD draws) lists the co-op keys that do something
in this session; it goes on release, or when a game event starts, and comes back if the key is still held after it. No
menu page opens and no input is taken from the game. `help.h`, `game_offsets.md`, "Common telop". The lab's `puppet.help`
takes `at <pivot> <x> <y> <stamp>`, `show <stamp>` and `hide <stamp>`. Showing it ends any caption of the game's on the screen.

In group play it lists **B** (ping; held: where you look), **L** (like the nearest player), **H** (hand the cargo you
hold to the player next to you; with `group_carry` also carry a down or caught player, with `group_load` also load
another player's vehicle), **N** (give blood to a nearby player who is down or caught by BTs), **X** held (quick chat),
**NumPad 1-5** (gestures) and **O** held with **[** and **]** (the player list and watching), each only with its feature
enabled. H follows `handover_key` and is omitted when that key is unavailable, as N is for rescue. Signals, signs, lost cargo,
shared lockers and structure materials use the game's own controls or run automatically, so have no extra co-op key
([playing together](../README.md#playing-together-on-a-server)). The new hand-over and rescue wording is built and
tested without a game; not run live. `help_test.cpp` checks each group key independently, together and disabled, and
the configured hand-over key, and the carry, load and player-list lines; the help mutant family checks missing lines
and lines shown when disabled.

## The server page (`server_info`, off by default; the launcher turns it on; live 2026-11-19)

P in the world opens the game's common dialogue: the server's display name and preset, how many players are connected
now and their names (at most 12, then "and N more"), who is near this porter, then the server's rules in plain words, five
to a page (**Next page**, **Close**, Esc). The page is read when the key is pressed, from `GET .../coop/policy` under the
prefix of `online_server`, on a thread of its own, waiting at most 3 s; if nothing comes it opens and says the server did not
answer. A server older than this page does not report who is connected: the page then gives the number of players it knows.
Without `online_server` it names the partner. Text from the server is stripped of control characters. The key is not taken
when the config gives P to another feature. `serverinfo.h`; `mod_status` has `server_info` (`ready`, `open`, `opens`, `page`,
`pages`, `answered`).

## Free build (`free_build`, off by default; the launcher sets it from the server's rule)

With the server's policy `free_build=on`, the game's rules on where a structure may stand are off for every game that joins
through the launcher: too close to another structure, on each other, slopes, water, footing, obstacles, the chiral network
and the safe house's distance from camps. What is built this way stays where it was put instead of being settled, moved or
taken down. Bridges keep their rules for now. The change is thirteen single bytes of the game's code (`freebuild.h`,
`game_offsets.md`, "Free build"), made before a save is read; if any byte around them differs nothing is changed
(`FREEBUILD differs`). Structures clipped into walls or each other can trap a porter or a vehicle.

## Text chat (`chat`, off by default; the launcher turns it on for group play)

**Y** in the world starts a line. What is typed shows on the game's common telop, **Enter** sends it, **Esc** drops it, and a
game event, a menu or a dialogue ends typing. Lines go to everyone on the server and arrive in the game's info log as
"Name: text", the sender's own included (so seeing it means the server has it). A game sees only what is said after it joined.

While typing, a message hook on the game's window thread takes every key press (raw input and the window messages) away from
the game and turns it into text with the player's keyboard layout; dead keys are not combined. Key releases still reach the
game, so a key held when typing began does not stay down. The mod's own keys do nothing while typing.

The lines travel over HTTP on a thread of their own: `GET`/`POST .../coop/chat` with the `strand_token`
(`../world/README.md`, "Text chat"), read every 2 s, or up to every 10 s when the server asks in a crowd. A line refused is told in the info log (too many lines, chat off). On a
server whose rules say `chat` off, Y only says so. Requires `online_server` and `strand_token`. `chat.h`; `mod_status` has `chat`
(`ready`, `on`, `typing`, `reads`, `sent`, `refused`, `received`). Each change of the line hides the caption and shows it
again in one tick; shown over itself the game would fade the old one out first. The lab's `puppet.chat` takes `open`, `type WORD` (`_` for a
space), `enter` and `esc`, each with the run stamp.

## Quick chat in group play (`quick_chat`, off by default; built 2026-11-21, not run in a game)

A quick-chat wheel of eight fixed lines for players without a keyboard in the moment (`quickchat.h`; requires `chat`):
**Ready**, **Wait for me**, **Over here**, **Come look at this**, **Thanks**, **Need cargo help**, **BTs here**, and
**Going to the next knot**.

- **Hold X** (Y is already taken by text chat; X is free in the game's recorded default bindings and in the mod, checked
  against `keyFree` and refused in `testKeyRefused`) opens the wheel/list on the game's common telop.
- **Pick a line** by moving the mouse, tilting the right stick (read through the game's already-loaded `xinput1_4.dll`),
  or pressing **1–8** (keys 1–8 and Esc are swallowed on Windows while the wheel is open so 1–5 do not open the game's
  tool wheel and Esc does not open the pause menu; pure mouse motion is also swallowed so the camera stays still).
- **Release X** sends the highlighted line through the existing text chat path (`POST .../coop/chat`, so it appears in
  the info log as `"Name: line"`) and, in broadcast group play, sends a ping-like relay signal
  (`SignalKind::QuickChat`, `../core/CORE.md` "Pings and likes") to the players near who are shown this porter so it
  also shows over the sender's head on their name tag (`"Name: line"`) for 5 s (`BubbleMs`).
- Releasing X with nothing picked, pressing **Esc**, or entering a game event, menu, dialogue or text chat cancels
  without sending. At most one quick-chat send per second locally; the server's chat and relay signal rate limits also
  apply. On a server whose rules say `chat` off, holding X only tells the player. F1 lists `X (hold)  Quick chat`.

Log lines: `QUICKCHAT on: hold X (Y is text chat)`, `QUICKCHAT opened`, `QUICKCHAT closed`, `QUICKCHAT sent: LINE`,
`QUICKCHAT from NAME: LINE`, `QUICKCHAT held: cooldown`, `QUICKCHAT signal not sent: ...`. `mod_status` has
`quick_chat` (`on`, `open`, `selected`, `sent`, `signals_sent`, `signals_shown`, `active_bubbles`).

Tests: `quickchat_test.cpp` (lines, tag formatting, octants and deadzone, mouse/stick/1–8 picks, instant redraw,
cooldown, Esc/event/neutral cancel, 5 s name-tag bubbles and dedupe) with twelve mutants in `test_game_thread_mutants.py`
(`QUICKCHAT_EVENT`, `_CANCEL`, `_DIGIT`, `_MOUSE`, `_STICK`, `_DEADZONE`, `_COOLDOWN`, `_REDRAW`, `_RANGE`, `_DEDUPE`,
`_EXPIRE`, `_FORGET`); the config rule and `testKeyRefused(0x58)` in `unit.cpp` (`CONFIG_QUICK_CHAT`); the F1 line in
`help_test.cpp`; the wire and relay in `core/tests/broadcast.cpp` and `world/broadcast_test.cpp`; and `test_quickchat.py`
(four fake-world games through the real `coop-world`: 1–8 and mouse picks reach everyone's info log and nearby players'
name tags for 5 s, then expire back to plain names, nothing on the far player's tag, Esc and neutral release send
nothing, `chat=off` refuses and tells; the mutant `fake-quickchat.so` fails it).

Not run in a game. A live run must check: that holding X opens the telop cleanly and does not trigger any game action,
that moving the mouse or right stick or pressing 1–5 selects without moving the camera or opening the game's tool wheel,
that releasing X sends the line to both info logs and shows it on the sender's name tag for 5 s before reverting, and
that Esc cancels without opening the pause menu.

## Players on the map (`player_map`, off by default; the launcher turns it on for group play)

On a server whose rules say `map` on, the game's own map shows the other players with its "Porter" icon, and the icon's
label under the cursor is the player's name. The list comes from `GET .../coop/map` with the `strand_token`
(`../world/README.md`, "Players on the map"), on a thread of its own. The request gives this porter's place and map, so a
crowded server answers with the nearest 128 on that map. The game asks every 2 s, or after the longer wait the server gives
(at most 30 s); after three failed reads in a row it waits 15 s. Under `map` off nobody is listed.

The icons are added to the list the map menu builds at each update, through one retargeted call, and read from a lock-free
copy, so the menu never waits for the network. Each carries a place, a kind and an id of the mod's; no marker, entity or
mission is made, so nothing reaches the save or the world and walking to the place triggers nothing. If the game's code
differs from what is expected the mod logs `MAP unavailable` and the map stays as it was. Selecting an icon does nothing.

`mapicons.h`; `game_offsets.md`, "Icons on the device map". `mod_status` has `player_map` (`ready`, `on`, `reads`, `shown`,
`area`, `updates`, `taken`, `refused`, `shown_area`, `mode`). The lab's `puppet.map` takes `kind N`, `ring METRES COUNT` and
`clear`, each with the run stamp. The mod also tells the relay which map its porter is on, which is what lets a server filter.

## Map markers shared (`group_markers`, off by default; the server's rule `map`; built 2026-11-20, not run in a game)

In group play the pins each player puts on his game's map appear on the other players' maps, labelled "Ann's marker", and
go when he removes them. With `"group_markers": true`, `online_server` and `strand_token` in a group config (no `peer`;
`groupmarkers.h`):

- **His own pins.** About once a second, in the world only, the mod reads the game's 50 user-marker records (the pool the
  map menu's "place marker" writes: five groups of ten points, a group one pin or a route; `marker.h`), read only. The
  pins in use, but for the partner path's own fingerprinted ones, are said whole to the server (`POST .../coop/pins` with
  the notice token; `../world/README.md`, "Map markers shared") when they change, at most once a second, and the same set
  again every 20 s so the server keeps it. A read that is not the whole block (a menu, a load) says nothing.
- **The others' pins.** Read every 3 s (or the longer wait the server asks, at most 30 s) on a thread of its own, with
  this porter's place and map, so a crowded server answers with the nearest players' whole sets first (128 pins at most).
  They are a second set of icons in the map menu's own list, beside the other players (`mapicons.h` `attach`), with the
  map's "Custom Marker" kind (`0xae`), each labelled with its owner's name. Without `player_map` the map's hook is
  installed for them alone.
- **Nothing is made in the game.** The others' pins are never user markers: nothing reaches the save, nothing is
  reached or removed by walking to it, and the player's own pins are never written. The game's paths that treat a
  "Custom Marker" icon look its id up as a user marker first and go on without one when there is none (`game_offsets.md`,
  "Map markers shared").
- **Which map.** The game keeps no map with a user marker (its set routine drops the area it is handed), so the mod tags
  each pin with the map its porter is in when it first sees it, and a pin keeps that tag. A pin placed before this
  session on another region's map is tagged with the map of the moment the game loads (unknown how the game itself keeps
  pins across regions).

Log lines: `PINS on: ...`, `PINS own: N`, `PINS shown: N of P players (server on, reads, said, refused, last status)`,
`PINS map open: updates U pins taken T refused R map area A porter area B` (every 5 s while the map updates),
`PINS unavailable: ...`. `mod_status` has `group_markers` (`ready`, `hooked`, `on`, `own`, `reads`, `said`, `refused`,
`shown`, `players`). The lab's `puppet.pins` takes, each with the run stamp, `kind N` (another of the map's icon kinds for
the pins), `place X Y Z GROUP POINT` (a pin of this player's own, game axes, with the game's own set routine: the call the
map menu makes; its signature is checked first, beside the game) and `remove GROUP` (his pins of that group, one at a
time with the game's own remove), so a test needs no hand on the map. The launcher does not turn it on yet (not run in a
game).

Tests: `groupmarkers_test.cpp` (which records are his pins, their map, when the set is said, the answer on the map, the
labels, the ids, the link with a refused post and a server gone) and eleven mutants (`GROUPMARKERS_PARTIAL`, `_UNUSED`,
`_STAMPED`, `_AREA`, `_REFRESH`, `_GAP`, `_SPLIT`, `_IDS`, `_OFF`, `_MANY`, `_STUCK`); the config rule in `unit.cpp`
(`CONFIG_GROUP_MARKERS`); `test_group_markers.py`: two fake-world games through the real `coop-world`: Ann's three pins
on Bob's map with place, map and label, the mod's own pin never, a removed pin gone, a menu changing nothing, all removed
gone, and nothing said or shown under `map=off` (a build with `MUTANT_GROUPMARKERS_STAMPED` fails it); the server's
`pins_test.cpp`. Not done: the others' pins in the world's HUD (as the game draws its own), route lines between a route's
points, and enemies one player tags shown to the players near (`game_offsets.md`, "Map markers shared", what is known).

## Far players on the HUD (`player_hud`, off by default; needs `player_map`; the launcher turns it on for group play)

The players on the map who are not drawn here as bodies get a marker in the game's own HUD marker list, added every frame
through the list's sort call (`hudmarkers.h`; `game_offsets.md`, "HUD markers"). They use the HUD's "last known MULE" kind
(`0x98`), the one drawn at any distance and pinned to the screen's edge. Lab-only options, all off by default, each through
`puppet.map` with the run stamp:

- `hudicon KIND` / `hudicon off`: the markers keep kind `0x98`'s placement but show the icon of another kind. After the game
  assigns a slot to one of the mod's markers, the mod has the game's own slot assignment run once more with that kind; the
  game's markers, its icon resource and real MULE markers are left alone. A slot the game assigns anew shows the MULE icon
  for one frame. `0xaf` (the user marker) and kinds without an item are refused. The pings of group play (`group_pings`), a second set on the
  same hook and kind, get the same icon. The command is read with the map's (`player_map` on).
- `hudicons`: logs every kind's icon item once (address, height, scale, each texture's size and name), read only.
- `hudnames N` (at most 3): the nearest N far players get a name label (the hologram-name records of "Names over heads")
  at the place the server gave, counted in the same limit as the bodies' labels, after them.

The periodic `HUD markers:` log line gives the icon source, the slots restyled and the far names shown.

## A world that is the server's (`server_world`, off by default; the server's rule `world` sets it)

The structures a save holds, the player's and other players', stay out of the world while the game is on such a server. Nothing
is deleted or marked: each stays a record in the game's table, so the game saves it whole, and without the setting it stands
again. The six calls of the test a record must pass to leave the game's Inactive state are led through the mod
(`game_offsets.md`, "Keeping structures out of the world"), so a refused record never gets a body, a collision shape or a map
marker, from the first frame of a load. If the code is not what the mod expects it says `SERVERWORLD unavailable` and changes nothing.

| Record | Stands |
|---|---|
| The game's own (owner 0: delivery terminals, road rebuilders) | always |
| With an id that carries this server's tag (`../world/idtag.h`), or one the server lists | yes |
| Any other with an id: the save's, another server's | no |
| Another player's, no id (the mod's copies in two-player play) | yes |
| The player's, no id | only if built since the save was loaded |

The list is read from `GET .../coop/world-ids` on a thread of its own, at the pace the server asks. A structure built on this
server but saved before the server answered has no id; it stays hidden at the next load. Roads, signs, cairns, shared vehicles
and cargo are other systems and are not covered yet.

What the server handed stays out of the save the other way round: a record of another player (owner Net) with an id of this
server, or one it lists, is left out of every save written while the game is here, so the save played alone later does not
hold the server's world. The player's own records are saved whole, whatever their id. The game's records' save writer
(`0x2ccec10`, one call) skips a record with bit 8 of `+0xad`; the mod sets that bit on those records only while the writer
runs and clears it after (`game_offsets.md`).

Live once (2026-11-19, two games on one server under public rules, Episode 3 save): the save's 76 structures stayed Inactive
and the game's 144 places stood; the server's bridge and rain shelter stood in both games; a save asked in each game left
exactly those two out (`SERVERWORLD save: left out 2`), and the visitor's game opened later with the server out of reach held
neither; a generator built there was saved with this server's id and stood once at the next load. What another player builds
reaches a game only when it loads that area, and only for the kinds the game asks for there (`../world/README.md`, "Which
objects a game is handed"): a generator never does.

`serverworld.h`; `mod_status` has `server_world` (`on`, `listed`, `reads`, `asked`, `refused`, `loads`, `saves`,
`left_out`: records left out of the last save); the log says `SERVERWORLD on`, after each save how many records were left out
(`SERVERWORLD save: left out N`), and, each minute it changed, how many were kept out.

## What others build, at once (with `build_received`; live once, 2026-11-19)

The game asks the server for other players' structures only when it loads an area, and only for some kinds, so in group
play what another player builds would appear at your next load of that area, or never (a generator). With
`build_received`, with the notice token (whether or not the game's own sign-in holds), the mod reads `…/coop/built` (`../world/README.md`, "What
others build, at once") with the notice token on a thread of its own, at the server's pace (3 s), and once a second on
the game thread asks the game's construction queue for each structure it lacks within 2 km of the porter, nearest
first, four at a time: the Net variant at the server's place and rotation, with the server's online id on the record and
the area check counted as done, as received structures are made (`received.h`). A structure already there with that
online id (the game's own copy, or the player's) is left alone. One that does not appear within 10 s is asked again,
and given up after three asks. What the server lists as removed, or what a full read no longer lists, is taken down:
the Net copies only, a 3 m box around it. Under a world that is the server's the copies carry this server's id, so they
stand, the save leaves them out, and the next load builds them again.

The log says `LIVEBUILD on`, `LIVEBUILD read …`, `LIVEBUILD built ID type T record R at …`, `LIVEBUILD removed …` and
`LIVEBUILD given up: …`. Not covered: upgrades and materials put into another player's structure (names and likes:
`build_social`, next section), and a second record if the game later makes its own from
`findQpidObjects` (counted: `LIVEBUILD records with one online id twice`). `livebuild.h`; tests `livebuild_test.cpp`,
mutants `BRIDGE`, `ROTATION`, `FULL_KEEPS`, `REMOVED_KEPT`, `REMOVE_OWN`, `FAR`, `RETRY_AT_ONCE`.

## Signs at once (`group_signs`, off by default; built 2026-11-20, not run in a game)

Signs (the game's signboards: warnings, directions, rest and speed signs and the rest of `EDSSignboardType`) are ordinary
uploads of kind `t` with the sign's kind in `st` and its comment in `c`; the game asks the server for other players'
signs only when it loads an area, and `…/coop/built` leaves them out, so in group play a sign another player put up would
stand at your next load of that area. With `group_signs` (needs `online_server`, `strand_token` and `game_thread`), the mod
reads `…/coop/signs` (`../world/README.md`, "Signs, at once") with the notice token on a thread of its own, at the
server's pace (3 s), and once a second on the game thread:

- **Puts up** each sign it lacks within 2 km of the porter, nearest first, four at a time, through the game's own steps for
  a served sign (`game_offsets.md`, "Signs at once"): its phrases looked up in the game's tables (a phrase the tables lack
  refuses the sign, as the game does), its kind parsed from the name, a sign record with the server's id, the builder's
  user, the area, the place and the rotation, made by the sign manager, then each comment with its phrases, writer and
  likes. The manager refuses a sign within 10 m of one of the same kind (5 m of another kind, 15 m within one set of
  kinds), and in a place signs may not stand; such a sign is not tried again unless the server lists it moved. A sign
  that does not appear within 10 s is tried again, and given up after three tries. The mod stops at 120 other players'
  signs in the game (the game holds 150 and drops its oldest for a new one past that).
- **Takes down** a sign the server lists as removed, or a full read no longer lists: only another player's sign (Net)
  under that id, never the player's own or the game's.
- **Shows likes** again when the server lists a sign again with other likes (a like lists it again): its comments' likes
  and deleted flags, as a new answer does.

A sign the game was handed itself (its own area load) under the same id is left standing and gets the server's likes;
a later area load does not make it twice (the manager refuses a second sign at the same place). The log says `SIGNS on`,
`SIGNS read …`, `SIGNS put up ID kind K comments N at …`, `SIGNS refused ID: why`, `SIGNS taken down ID`, `SIGNS likes
ID: N` and `SIGNS given up: …`. Unknown until a live run: whether a sign made this way is drawn, shows its comment and
likes, and is saved; whether liking it in the game sends `sendLike` (the game keeps no online element for it); and whether
the player's own signs placed through the game's menu are uploaded. `groupsigns.h`; tests `groupsigns_test.cpp`
(mutants `PHRASES`, `EXP`, `FULL_KEEPS`, `REMOVED_KEPT`, `REMOVE_OWN`, `LIKES_STALE`, `FAR`, `RETRY_AT_ONCE`, `CAP`),
`test_signs_group.py` (the fake world through the real server; mutant build `fake-signs-token.so`), config mutant
`CONFIG_SIGNS`. Not in the launcher's group config yet.

## Builder names and likes on received structures (`build_social`, off by default; built 2026-11-21, not run in a game)

The game's own copies of other players' structures show the builder's name and likes on their hologram; the copies
`build_received` makes at once had neither, as the game makes them with an online id and no creator. With
`build_social` (needs `build_received`; the launcher writes both), on the game thread at the live build's step (once a
second), for each copy the server listed: the mod checks the record again (a Net copy, built or under construction,
the same record id and exactly the server's online id; never the player's own or the game's), gives it the server's
builder (`c`, the game's own user lookup, the same as for a structure the game asks for itself) with the name the
server says (`builder_name`: the player's name, "Name · Home" for a linked server's, "Name · collection"), makes the
game's like record for it, and sets its like total to the server's `lp`. Each copy is done once and again only when
the server's name or likes change or the game rebuilt the record (a load), so a quiet world makes no calls.
`../world/README.md` "What others build, at once": a like changes the object's version, so the next read (3 s) brings
the new count to every game.

Likes given to a player's structures reach him through the game's own path: the server keeps each like in his like
history and his game asks for it (`getLikeHistory`), awards it with the counter popup and writes the named "received
likes" line in the info log, as with the official servers. The game asks at a pace from its settings; with
`build_social` the mod changes that one instruction, before the game signs in, to every 3 s (`game_offsets.md`,
"Builder names and likes on live-built copies"; ten bytes compared first, and put back if a write stops part way). The award is the game's own, so it is
never counted twice and his save keeps it.

The log says `STRUCTURE SOCIAL native like history every 3 s`, `STRUCTURE SOCIAL native builder names and likes on`,
`STRUCTURE SOCIAL ID record R builder C "NAME" likes N user U key K` when one is given or its likes change, and
`STRUCTURE SOCIAL not applied to ID …` once per copy refused. Not covered: the likes of a copy that is the game's own
(it reads those from the server itself), and likes when the game's own sign-in is down (the history is read by the
game's online code; the copies and their names do not need it). `structure_social.h`; tests
`structure_social_test.cpp` (the identity checks, the memo, the instruction change interpreted), the `livebuild_test.cpp`
answer, mutants `CODE`, `PACE`, `HALF`, `OWN`, `ID`, `BIND`, `LIKES`, `STALE`, `REPEAT`, `PARSE` and the config mutant
`CONFIG_BUILD_SOCIAL`.

## Zipline networks across players (`group_ziplines`, off by default; built 2026-11-20, not run in a game)

In the game a zipline joins every zipline within its reach, other players' included, so the late game's networks
span players. Read statically (`game_offsets.md`, "Ziplines: how the game links them"): **a link is not data**. No
server message carries one (the upload and the answer hold a zipline's place, rotation and kind only), and nothing of
it is a record of its own. Each game links a zipline when the zipline is made: its construction queue calls the
zipline's set-up, which asks the construction manager for every zipline of the same world closer than the reach
(`PassableRadiusLv2` of the zipline's config; its value in the game's data was not read), whoever
built either and whatever state it is in, and puts each into the other's list both ways (weak handles, so a zipline
that goes leaves a null entry, which the game skips). Taking a zipline down removes it from every list it is in. So:

- **Others' ziplines can be linked to and ridden across** as soon as they stand in this game: `build_received` makes
  them as the game's own Net ziplines, the variant it makes for other players' (live for other kinds; not for a
  zipline yet), and the game links them like any other.
- **A link one player makes between his zipline and another's reaches the others** without being sent: every game
  that holds both ziplines links them itself. What has to travel is the ziplines (livebuild, at once) and their levels,
  because the reach follows the level.
- **Removing one end breaks the link everywhere**: the server lists it as removed, each game's livebuild takes its copy
  down, and the game's own removal takes it out of every list.

What `group_ziplines` adds, on the game thread every 5 s (`ziplines.h`):

- It reads every zipline (both class pointers checked: `DSZiplineConstructionPoint`) with its list, and checks them
  against the game's rule: two standing ziplines of one world closer than the reach of both must be linked both ways
  (one end made while the other's record was not in the table yet is the case the game misses), and none may stay
  linked to a zipline that does not stand. The second matters under a world that is the server's (`server_world`):
  the save's own ziplines are kept in state 0, and the game's range query looks at no state, so a server zipline built
  next to one of them is linked to a zipline nobody can see.
- What it finds at two checks running it repairs with the game's own pieces of its link routine, the ones the
  zipline's set-up and removal call (weak handle, the list's append, release and move; each checked by its first bytes
  and by the call sites in the zipline's own code before first use): at most eight a step, a pair at most three times.
- This player's own ziplines on the server (owner 1, level 2 and up) are said once per level to `…/coop/events` as
  `level` (key the hash of the online id, as structure levels are), so the others' games raise their copies with the
  game's own routine, independently of `group_enemies`, and the zipline reaches
  as far there. A level reached before this session is said too; a copy's level is never said by a game that does not
  own the zipline.
- Received levels are kept until the matching Net zipline streams in, including through a load or game event. Only
  levels 2 and 3 can raise a standing Net zipline; a save's own zipline and a newer local level stay as they are.
  At most eight upgrades are asked per check, each target at most three times until it changes or leaves the table.

Nothing new on the server: links are each game's, and levels use the world events it already keeps (30 days). The log
says `ZIPLINES on`, a line `ZIPLINES N here (… this player's, … other players'), L links (C between players), M
missing, G to ziplines not standing` when it changes, `ZIPLINES repaired: …`, `ZIPLINES ID is level N here -> server`;
the lab command `puppet.zipline` with `links STAMP` lists every zipline (`ZIPLINE …`). Tests: `ziplines_test.cpp` (a
fake construction table), `zipline_levels_test.cpp` (late arrivals, ownership, level bounds and retries), and
`test_ziplines_world.py` (three fake games through the real server with enemies off, late copies, the game-event gate,
no echo, reciprocal links and removal). Mutants: the `ziplines` and `ziplevel` families in
`test_game_thread_mutants.py`, plus the config's `CONFIG_GROUP_ZIPLINES`. Not run in a game: whether a Net zipline built by
livebuild is linked and ridden (the set-up call is read statically), the repair calls, and riding across.

Live check for an operator (not run):

1. Use two disposable copies on the supported build with the same mod wire identity and enforced network policy.
   Join the same private server on separate saves with ziplines unlocked. Add `group_ziplines: true` to both configs
   with `build_received`, `strand_token`, `game_thread` and `puppet_probe`; omit `peer`. Leave `group_enemies` off and
   set the server's `enemies` rule off. The launcher does not write `group_ziplines` yet.
2. Through each copy's `pad.script`, build one zipline per player in the same area within 200 m of the other.
   Write `links STAMP` to each process's `puppet.zipline` (`STAMP` is its run stamp). Read the actual construction
   table and weak-handle lists in both processes: type 22 for its own, 23 for a Net copy; both class pointers as in
   `game_offsets.md`; state 1, 2 or 4; equal world words; reciprocal record pointers at object `+0x528`. The `ZIPLINE`
   lines report those same fields. Within two checks (up to 10 s), expect no missing links or links to inactive targets.
3. Upgrade one player's zipline to level 2, then 3, through its menu and `pad.script`. Read record `+0x6c` in both
   games and the server's `level` event: the Net copy must reach that level, with one announcement per owned level
   and no echoed announcement. Keep the receiver away until after the announcement, then load the area: it must
   still receive the level. Repeat after restarting the receiver. Keep a save's own inactive zipline nearby under
   `server_world`; a standing zipline must have no link to it after two checks.
4. Drive each player onto the other player's zipline through `pad.script`, select the other endpoint and ride both
   ways. Read the player's position from each process before and after: it must travel from one endpoint to the
   other. Read `PassableRadius` and `PassableRadiusLv2` at config `+0x4a8` and `+0x4ac`; add an endpoint between
   those distances and verify that upgrading to level 2 permits the longer ride. Native collision/visibility checks may still refuse a link:
   whether these repair calls alone make every geometric connection rideable is unknown.
5. Dismantle one endpoint through its menu. Read its removal on the server, its disappearance from both construction
   tables and the surviving endpoint's weak-handle list: neither game may retain a live handle to the removed end.
   Load the saves without the server's world afterwards to verify their original ziplines are present again.

## Cargo in group play (`group_cargo`; the server's rule `cargo`; live once, 2026-11-20)

Two-player cargo goes over the partner link; in group play it goes through the server (`../world/README.md`, "Cargo set
down for the others"). The same detection (`cargo.h` Sync, on a Sync of its own): what this porter sets down is told
(`op place`, the server's id back), what he picks up or sees vanish of a crate the server knows is told (`op take`; one
picked up before the server answered is told when it does). The others' crates are read every 3 s and made within 1.5 km
of the porter, eight at a time (CreateBaggage, registered with the Sync first so they are never told back); one the
server lists as taken is removed here (DeleteBaggage). An order's case is never told. Messages and reads go through one
thread of their own (`Courier`), never the game thread. Requires `online_server`, `strand_token`, `game_thread` and
`puppet_probe`, and no `peer`; the launcher's group play sets it whenever it has the notice token. It needs that token only,
not the game's own sign-in.

The log says `CARGOSRV on`, `CARGOSRV set down item …`, `CARGOSRV set-down N is ID on the server`, `CARGOSRV made another
player's item …`, `CARGOSRV another player took it: removed record …`. Not covered: two players taking the same crate
within the 3 s between reads (each keeps one), cargo of a world that is the server's going into the save (no way to
leave it out is known yet), a crate's heading. `groupcargo.h`; tests `groupcargo_test.cpp`, mutants `LOSE_EARLY_TAKE`,
`KEEP_TAKEN`, `FAR`; config mutant `CONFIG_GROUP_CARGO`; launcher mutant `GROUP_NO_CARGO`.

## Loading cargo onto another player's vehicle (`group_load`, off by default; built 2026-11-21, not run in a game)

A porter standing next to another player's truck, bike or floating carrier puts one of his cases onto it. The case
leaves his load and is made in the owner's game, on the owner's real vehicle, once. With `"group_load": true` beside
`group_handover` and `others_vehicles` or `others_carts` (`vehicleload.h`; the server's side `../world/README.md`,
"Cargo handed over", loads):

- **H** within 1.5 m of the outline of another player's vehicle as this game shows it (riding, parked where he got off,
  or a cart he tows; within 2.5 m of its height): the case he holds (the same choice as a hand-over: a hand, the top of
  the back, any case; never an order's case) is offered to be loaded onto it. "You load your cargo onto Bob's truck. H
  again takes it back."; H again before it is taken withdraws it. The key is the hand-over key: an offer shown to him or
  his own open hand-over comes first, then his open load or a vehicle next to him, then the nearest player (a hand-over;
  another feature may route H to a downed player there).
- The owner's game takes it without a key ("Ann loads cargo onto your vehicle."), naming his own carrier: for a truck or
  bike first the carrier of the vehicle he rides, or of the one he last rode when it stands within 15 m of the offer's
  place (the vehicle entity's own carrier component, listed by the game's cargo manager: live 2026-11-22 the truck he
  sat in was not found by place), else his carrier of that kind nearest the offer's place within 15 m (never one his
  game draws for another player), else his own place. When none is found the log says what was read:
  `LOAD no carrier of his found: N carriers listed (...); the vehicle ridden has K carriers 0xADDR (id I type T slots
  ...) | (not listed)`.
- The server's steps are the hand-over's: the giver's game takes the case out of his load (DeleteBaggage) and says
  `released`; the owner's game makes it with CreateBaggage where the giver stood, beside the vehicle, says `received`
  once the record is there, then asks the game to load it (game_offsets.md, "Loading another player's vehicle": the
  game's own fit test first, then a kind-1 request with the record's index, the carrier's id and its slot type; never
  the repacking flag, so none of the owner's cases is moved).
- Loaded only when the record says so: its holder slot's carrier is the vehicle's (read back within 4 s). "Ann's cargo
  is on your vehicle." Otherwise (does not fit, no carrier found, the load call differs from the pinned build, or the
  record does not show it) the case stays beside the vehicle, an ordinary crate he loads himself: "Ann's cargo did not
  fit: it is beside your vehicle." This is the hand-over's lesson (2026-11-21): a call that seems to work is not counted
  until the record is read.

Timeouts, drop-outs and restarts are the hand-over's table above (a void after the removal puts the case back at the
giver's feet; a released load waits a week on the server and is made at the owner's next start, onto the carrier named
at the accept). Not covered: loading onto a vehicle whose owner is not shown here (his presence carries the vehicle);
taking cargo off another player's vehicle; the case's condition (a new case of the same item); which slot of a truck the
mod picks (the first that is not a passenger seat: a truck's bed is slot type 0, `Default`; logged as `LOAD own
carrier ID type T slots ... -> slot S`; slot 255 in a log line means none).

Log lines: `LOAD on: ...`, `LOAD offer REF item HASH (record N) onto RELAYID's vehicle|cart kind K (NAME)`, `LOAD offer
REF is ID`, `LOAD accept ID from NAME onto vehicle|cart carrier C slot S`, `LOAD own carrier ... [(the vehicle he rides | last
rode)]`, `LOAD no carrier of his found: ...`, `LOAD ID: removing
record N`, `LOAD ID: removed, released`, `LOAD handed ID`, `LOAD ID: making item HASH beside the vehicle|cart`, `LOAD
ID: made as record N, received`, `LOAD ID: loading record N onto carrier C slot S`, `LOAD record N carrier C slot S:
load asked | does not fit (the game's own test), left beside it | the carrier or its slot is gone`, `LOAD ID: record N
is on carrier C`, `LOAD ID: record N not on carrier C, left beside it`, `LOAD the game's load call is not used (...)`.
The status has `group_load` (`on`, `offered`, `handed`, `kept`, `restored`, `refused`, `accepted`, `received`,
`loaded`, `beside`, `under_way`; in the fake world also `onto`, the fake records on a carrier).

Tests: `vehicleload_test.cpp`: the outline (beside, behind, turned, height, the nearest, a bike's smaller one), the
owner's carrier, the request's bytes, and whole loads of stand-in games against the server's own `world/handover.h`
(loaded once and read back; a carrier that refuses it; none found; a removal that never happens; a make that makes
nothing, then the owner's game started again; the giver gone; taken back; an offer not his or with cargo off), mutants
`LOAD_REACH`, `LOAD_BLIND`, `LOAD_RECEIVED_EARLY`, `LOAD_RELEASE_EARLY`, `LOAD_ACCEPT_ANY`; the config rule in `unit.cpp`
(`CONFIG_GROUP_LOAD`); and `test_vehicleload_group.py`: four fake-world games through the real `coop-world`: Bob rides
a truck, Ann beside it loads a crate onto it (not handed to Bob 2.5 m away), it is on his carrier once; his truck full,
her second crate is beside it; Cee near is never part of it; Dee's H with no vehicle near reaches the hand-over. The
mutant build `fake-vehicleload-group.so` (a load counted without reading the record) fails it. Not run in a game.

## Handing cargo over in group play (`group_handover`, off by default; built 2026-11-20, not run in a game)

Two porters standing together pass cargo by hand: the item leaves one porter's load and enters the other's, with the
game's own calls, exactly once. With `"group_handover": true` in a group config over the broadcast relay, with the
server's notice token (`handover.h`; the server's side `../world/README.md`, "Cargo handed over"):

- **H** with nothing offered to him: this porter offers the cargo he holds (the case in a hand first, else the top
  case of his back, else any case on him) to the nearest other player shown here within 4 m. His info log says "You
  offer Bob your cargo. H again takes it back."; H again before Bob takes it withdraws the offer ("You keep your cargo.").
- **H** with an offer shown to him (named to him, or to anyone and within 8 m of its place): he takes it. Bob's info
  log said "Ann offers you cargo: press H to take it.".
- The server decides each step, first come first served: an accept takes the offer (a second taker, or the giver's
  withdrawal after it, is refused); then the giver's game takes the item out of his load (DeleteBaggage on its record)
  and says so (`released`); then the taker's game makes it in his load (CreateAndAddBaggageToPlayer; when no new record
  of that item appears within 8 s, CreateBaggage at his feet, once) and says so (`received`). "You handed your cargo to
  Bob.", "You took Ann's cargo.".
- Only ordinary cargo (record kind 7) is handed over. **An order's case stays with its porter** ("An order's cargo
  stays with its porter: deliver it, or set it down for others to deliver."): the order is in his save, not the
  taker's, and a case without its order in the taker's world could not be delivered for either of them. The game's own
  way to have another porter deliver an order's cargo is lost cargo: set it down. Story cargo is refused too.
- **His own gear of four kinds** goes too (2026-11-21, not run in a game): a weapon, a PCC, a ladder or a climbing anchor
  (the record's kind 0, Private, and its item's case type Weapon, ConstractionMachine, Ladder or Rope; `game_offsets.md`,
  "Handing equipment over"), carried on the back, an arm, the waist or a carrier (not in a hand: "Put the equipment on
  your back first, then hand it over."; not when the carrier chain cannot be read). Only the record offered is taken out
  (another of the same item may be worn or in a weapon slot); after a restart of the giver's mod that record is not
  known, so the hand-over ends and he keeps it. The taker gets a new one at his feet the same way as a case, with the
  game's initial values: wear and ammunition do not travel. Other gear (boots, suits and the like, items such as blood
  bags, equipment) is refused: "This item stays with you: weapons, PCCs, ladders and climbing anchors can be handed
  over." The server's side does not change (it holds the item's hash). Log line `HANDOVER gear chosen: item H record I
  case type T`. Tests: `handover_test.cpp` (the choice; the offered record taken, never another; a moved record; a
  restart), mutants `HANDOVER_EQUIPMENT_ANY`, `_EQUIPMENT_HAND`, `_GEAR_OTHER`, `_GEAR_ADOPTED`; `test_handover_group.py`
  `equipment` (a ladder handed over through the real `coop-world`, an item kept; the fake load spec `HASHgCASE@SLOT`).

The taker gets the case set down at his feet, an ordinary crate he picks up (E): the game's give, tried first, made the
item somewhere off the porter in a late save (live, 2026-11-21), so it is not used; a case given back to the giver is set
down the same way. Exactly once, whoever drops out: the item is out of the giver's load before it is made at the taker's feet, and the server
holds each hand-over (in the world file) until both have said their part.

| What happens | Result |
|---|---|
| both keys at the same moment (Ann takes it back, Bob takes it) | whichever reaches the server first; the other is told ("Bob took it first." or the offer has ended) |
| nobody takes it within 60 s | it expires; Ann keeps it |
| Ann puts it down, delivers it or uses it up while it is offered | the offer ends (`cannot`) |
| Ann's game drops out after Bob took it | after 2 minutes the hand-over is void; Bob is told; Ann keeps her item |
| Ann's game took it out of her load but her release reached the server after the 2 minutes | the release is refused and her game gives the item back to her porter |
| Bob's game drops out after he took it | the server keeps it released for a week; his game makes it at its next start (the mod reads its hand-overs first thing) |
| the game makes nothing for Bob (load full?) | set down at his feet once; if that makes nothing too, it waits on the server ("it waits for you on the server") |
| the game never takes it out of Ann's load | after 5 s nothing is handed over (`cannot`), Bob gets nothing |
| Ann's or Bob's mod starts again with a hand-over under way | an open offer of his is taken back (which item is not known any more); an accepted one is finished (the item found on his porter by kind) |

What is not covered: a game that crashes after making or removing the item but before its save, the save then being
older or newer than the server (a game that saved the removal and lost the release counts as handed; one that saved the
item made and crashed before `received` makes it again at its start); the case's condition and look (the taker's is a new
case of the same item); handing a vehicle's or cart's load; a prompt other than the info log line.

Log lines: `HANDOVER on: ...`, `HANDOVER offer REF item HASH (record N) to RELAYID (NAME)`, `HANDOVER offer REF is ID`,
`HANDOVER offer ID from NAME shown`, `HANDOVER accept ID from NAME`, `HANDOVER ID: removing record N (item HASH)`,
`HANDOVER ID: removed, released`, `HANDOVER handed ID`, `HANDOVER ID: making item HASH on the porter`, `HANDOVER ID: the
item is here, received`, `HANDOVER received ID`, `HANDOVER ID went void`, `HANDOVER nothing offered: ...`, `HANDOVER found
STATE ID from before`. The status has `group_handover` (`on`, `offered`, `handed`, `kept`, `received`, `restored`,
`refused`, `dropped`, `under_way`; in the fake world also `load` and `ground`, the fake porter's cases).

Tests: `handover_test.cpp`: which item and whom, the messages, and whole hand-overs of two or three stand-in games
against the server's own `world/handover.h` (once; both keys at once in either order; the giver gone; the release too
late; the taker gone and started again; a Give that makes nothing; a removal that never happens; a released hand-over
read twice), six mutants (`HANDOVER_ORDER`, `_REACH`, `_KEEP_VOID`, `_RELEASE_EARLY`, `_RECEIVED_BLIND`, `_GIVE_AGAIN`);
the config rule in `unit.cpp` (`CONFIG_GROUP_HANDOVER`); and `test_handover_group.py`: four fake-world games through the
real `coop-world`: Ann's crate offered to Bob (3 m) and not Cee (6 m), taken by Bob, out of her load and in his once,
her order's case kept, the far player's H reaching nobody; the mutant build `fake-handover-group.so` (the giver's game
never takes the item out) fails it. Not run in a game: whether CreateAndAddBaggageToPlayer puts the case on the back or
in a hand, what it does with a full load, and DeleteBaggage on a carried record (static: the queue takes location 2).
## Lost cargo through the server (the game's own calls; `lost_cargo_notices`, off by default; not run in a game)

The game shares lost cargo by itself while it is signed in to the players' own server (`online_server`): what its porter
loses (left lying, swept away, dropped when he died) is sent as missions, other players' lost cargo is asked for per
pot and delivered with the game's own mission calls, and `coop-world` answers them (`../world/README.md`, "Lost cargo";
the game's side: `game_offsets.md`, "Lost cargo (missions)"). No mod code takes part in that: it needs no key here.

**Not the same as cargo set down** (`group_cargo`, above): that is every crate a porter sets down, at once, through the
mod, and the first to take it has it; lost cargo is what the game itself counts as lost, made by the game, delivered to
a terminal for its owner's likes. A crate shared both ways would be in the others' worlds twice: the server never hands
as lost cargo a mission whose cases are its owner's crates already set down there (same item, within 3 m).

With `lost_cargo_notices` the owner is told in the game's info log when another player delivered his lost cargo:
"Sam delivered your lost cargo: 2 cases, 10 likes." (one line per porter per read; "Sam delivered 3 of your lost cargo:
..." for several). The mod reads `GET [/PREFIX]/coop/lost` with the notice token (`strand_token`) every 10 s on a thread
of its own; what was delivered before the game started is not told, each delivery once; a refused token stops the
reads. The lines go through the notices' queue as the strand notices' do. Requires `online_server` (with its path) and
`strand_token`. Log lines `LOST notices on`, `LOST first answer: ...`, `LOST told N line(s)`. Not in the launcher's
group play yet (not run in a game). `lostcargo.h`; tests `lostcargo_test.cpp` (mutants `LOSTCARGO_PARSE`,
`LOSTCARGO_TWICE`, `LOSTCARGO_FIRST`) and `test_lostcargo.py` in the fake world through `coop-world` (mutant build
`fake-lost-first.so`); config mutant `CONFIG_LOST_CARGO`.

## Vehicles in group play (`others_vehicles`; on in the launcher's group play)

Every presence sample through the relay carries the vehicle its player sits on (kind, offset, angles, variant, paint).
For each other player drawn here who rides, this world shows a truck or bike of that kind under him, made and moved as
the partner's is in two-player play (`ride.h`): one per player, each with a pool of its own, at most 16 at once; it
stays parked where he got off and goes with him when he leaves. **Riding along:** next to another player's truck or
bike while he drives, J (`passenger_key`) holds this porter on it, as on the partner's truck; the nearest one being
driven within 4.5 m; he is let go when the driver gets out or leaves. Log lines `VEHICLES`, `PASSENGER`.
**Height:** the vehicle is chosen across the ground, and the game's hold does not bring a porter down from a roof
(live: held 9.5 m above a carrier's seat). Within 1.5 m of the seat's height he is held as before; up to 20 m above or
below he is first moved to the vehicle with the game's teleport and its ground placement (onto a place seat, or beside
a truck), then held (`PASSENGER moved to the vehicle first`); further, or with the teleport unavailable, the key is
refused (`PASSENGER key: not now (... m above the seat ...)`). **Set down:** a rider let go by the key, a game event,
the driver getting out or the vehicle going is put beside the vehicle's place, or its last known place when the event
or the fleet took it in the same tick, at the vehicle's height plus 1 m with the ground placement, never at the height
he hung (`PASSENGER set down beside the vehicle`). Tests: `passenger_test.cpp` (mutants HIGH, CLIMB, DROP, FORGET).
The partner's truck and bike in two-player play keep their own rules (their reach is measured in 3D).
Whether he is above or below is measured from the vehicle's own height (its wheels' ground), not the seat's.
**Set down on the ground:** each place is tried with the game's ground placement (2 m up and down) and read back: one
left at the asked height found no ground. Beside the vehicle on his side, then the other side, behind and in front;
the first that stands within 2.5 m below to 2 m above the vehicle's height is kept, else he is put beside it at the
vehicle's own height exactly (`PASSENGER set down beside the vehicle (place N of 4) ... on the ground`). The partner's
truck and bike in two-player play are set down the same way now (before, at the height he hung).
**Solid:** none of these vehicles has collision of its own, so a porter on foot found inside the box of any of them,
driven or parked, is put just outside its nearest side, as by the partner's truck (`PASSENGER kept out of another
player's vehicle`). **Driving into one** (`vehicle_push`, off by default, not run live): this porter's own vehicle is
moved out of the box it overlaps most deeply, across the ground, with the game's entity placement
(`Entity_ExportedPlaceOnWorldTransform`, no ground placement; its velocity is left to the game, so it may stop at
the side with a jitter; deeper than 2 m: left alone) (`VEHICLES this porter's vehicle pushed out ...`).
**Seated (`rider_pose`, off by default, not run live):** a rider gets the game's own riding pose: the mod makes the
mount's own calls on his animation records (`Is_Vehicle`, the two entry pulses, `Vehicle_Type` 1 for a truck, 0 for
a bike, 10 for a floating carrier, `Vehicle_Seat` and `Turn_Heading` 0) and clears `Is_Vehicle` when he gets off;
the truck's rider sits in the cab's other seat (0.43 m right, 0.82 m ahead, 1.94 m up, where the driver's game shows
him) instead of hanging on its side (`PASSENGER seated: ...`, `PASSENGER stands again`). **Kept at the seat's
height:** a rider found more than 0.75 m off his seat's height three ticks running once held is moved onto it exactly
and held again, at most every 2 s and five times a ride (`PASSENGER back on the seat: ...`). game_offsets.md, "A
seated rider and solid vehicles". Tests: `passenger_test.cpp` (mutants CAB, POSE, DRIFT, RESEAT_GAP, ONE_SIDE,
LANDED, DEEP, INWARD), `othervehicles_test.cpp` (PARKED_GHOST, FIRST_ONLY, NO_PUSH, SHALLOWEST), config mutants
CONFIG_RIDER_POSE and CONFIG_VEHICLE_PUSH, and `test_vehicles_group.py` (two fake games through the real
`coop-world`: kept out, seated in the cab and carried, put back on the seat under a roof, set down on the ground on
the side that has some, a driven bike pushed out; mutant builds `fake-rider-stands.so`, `fake-vehicles-ghosts.so`).
The launcher does not write `rider_pose` or `vehicle_push` yet.
`othervehicles.h`; tests `othervehicles_test.cpp` (mutants UNCAPPED, NO_REUSE, KEEP_GONE, ANY_DISTANCE), config
mutant CONFIG_OTHERS_VEHICLES, launcher mutant GROUP_NO_VEHICLES. Live: the host's truck was shown in the visitor's
game and followed the real one (2026-11-20); riding along live the same day: held on the host's truck with J and
carried 24 m. The copy is placed where the mod last put it: its entity's own pose lags tens of metres while driven.

## Vehicles left for the others (`parked_vehicles`, off by default; the server's rule `cargo`; built without a game, 2026-11-20)

As in the game's own online play, a truck or bike another player left behind stands in this world as a real vehicle of
the game that anyone may drive away, and whoever gets in first has it (`parked.h`; the server's side:
`../world/README.md`, "Vehicles left for the others").

- **Leaving one.** When this porter gets out of a truck or bike and stays out 3 s, the mod tells `…/coop/vehicles`
  (op `park`: kind, variant, paint, where it stands now and its rotation, the area, his relay id) and keeps the
  server's id. When he gets into it again, op `back`: it goes from the others' worlds. Nothing changes in his own
  world. A vehicle gone from his world before he leaves it (stored at a garage, destroyed) is never told.
- **The others'.** Every 3 s the server's list is read; the vehicles on the same map within 800 m of the porter are asked of the game,
  nearest first, one a step (every 250 ms), at most 8 at once, with the game's own request for an online vehicle
  (`0x2f654e0` with the online path's flags; `game_offsets.md`, "Vehicles left by other players"): an ordinary vehicle
  of the game, not the display vehicle other players ride on, made empty (the request carries no cargo) and marked as
  an online vehicle with the server's id. One the game has not made within 6 s is asked again, three asks at most. A
  copy beyond 1200 m goes, and is made again when he comes near.
- **Taking one.** Getting into a copy sends op `take`: the server lists it as gone to everyone else, and the copy stays
  in this world, his from then on (left again, it is told as his). Two players getting in within the 3 s between reads
  each keep theirs (the second take is answered 409, logged).
- **Gone.** A copy whose vehicle the server lists as gone (taken by someone else, driven back by its owner, a week old,
  the rule `cargo` off) is released with the game's own routine (`0x2f69a70`), never while this porter sits in it.
- **The owner's display.** While a copy of a player's vehicle stands here, his display vehicle parked where he got off
  (`others_vehicles`) goes, never while he drives; it comes back under him when he rides again (`othervehicles.h`
  `Fleet::hide`; mutant `OTHERVEHICLES_HIDE_DRIVEN`).
- **The save.** The game keeps an online vehicle out of the save unless the player has driven it or it stands within
  150 m of him when the game saves (static, `0x2f70020`); then it is written as an online vehicle, not as his own, as
  the game does with its own online vehicles. A copy the save kept and that comes back with the next load is found again
  by its id: still on the server, it is followed again; no longer there and never driven by this porter, it is released;
  driven by him, it stays his.

Requires `online_server`, `strand_token`, `game_thread` and `puppet_probe`, and no `peer`. The launcher does not write
it yet (not run in a game). Log lines `PARKED on`, `PARKED this porter left his vehicle: told to the server`, `PARKED left
vehicle E is ID on the server`, `PARKED asked the game for another player's truck ID at X,Y,Z`, `PARKED this porter took
the vehicle ID`, `PARKED this porter drives his vehicle ID again`, `PARKED removed the copy of ID: …`, `PARKED given up:
…`, `PARKED unavailable: …` (the game's code differs: nothing is made). Status `parked_vehicles` (reads, listed, copies,
parked_here, made, removed, parks, takes, backs, lost). Tests: `parked_test.cpp` (mutants `AT_ONCE`, `NO_BACK`,
`TAKE_LOST`, `KEEP_REMOVED`, `FAR`, `AREA`, `UNCAPPED`, `RETRY_FOREVER`, `HIDE_EARLY`, `OWN`, `REMOVE_USED`), config mutant
`CONFIG_PARKED_VEHICLES`, and in the fake world with the real server `test_parked_group.py` (park after the wait, the
copy at its place, back removes it, a take is the taker's, a vehicle he leaves reaches its first owner as his, nothing
with `cargo=off`). Not known until a live run: that the request makes a drivable vehicle at the place asked, the "Use"
prompt, its battery, and whether a load keeps the copy's id.

## Floating carriers in group play (`others_carts`; on in the launcher's group play)

The carts a player tows (at most two) go in his animation samples to the others, as to the partner in two-player
play, and each other player's are made here at his body and moved with him (`carts.h`: one display per player). A
copy this porter attaches is taken back and made again at its owner. **Riding on one:** J next to another player's
cart while he pulls it holds this porter standing on it (a place seat 0.85 m up, `passenger.h` CartKind), and
carries him. Lab: `cartlink 0|1|2|3` (the game's link routine 0x265a260 on the nearest cart: let go, to this porter,
to the vehicle he rides; 3 lists the carts with mode and puller), the start of towing a cart behind a vehicle. Not
run live yet.

## The world's enemies in group play (`group_enemies`; the server's rule `enemies`)

What two-player play shares about MULEs and BTs goes through the server in group play (`../world/README.md`, "What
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
porters' walks near him (`../world/README.md`, "Footpaths walked together"), but only once after it signs in or loads and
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
section), and campaign story bosses with `group_bosses` ("Story bosses together", below).

## Story bosses together (`group_bosses`; built without a game, 2026-11-21)

With `"group_bosses": true` (needs `relay_mode` `"broadcast"`, `others`, `game_thread`, `puppet_probe` and no `peer`;
off by default), players near each other on the broadcast relay who are in the same campaign story boss fight
(`BossBattle` bit 15 set, not a private-room replay where fact 12 is set) share one authoritative boss health bar while
seeing each other fight through normal presence (`others`). Each player fights the boss in his own save: the mod never
spawns a boss into a bystander's game and never ends a scripted boss with a catcher command.

- **Relay fight kinds (110–114 only).** Uses the broadcast relay's existing fight channel (`core/broadcast.h` types
  11–16) with `FightInfo::kind` 110 (`StoryBossCatcher`: octopus/quad/ghost under `BossBattle`), 111 (`StoryBossWhale`:
  catcher type 2), 112 (`StoryBossTitan`: catcher type 3), 113 (`StoryBossHiggs`), 114 (`StoryBossCliff`). Players in
  different boss kinds never join each other, and `world/relay.cpp` still delivers `Offer`s between two simultaneous
  owners of the same story boss kind so they merge onto one owner.
- **Authoritative owner, nearest player and hand-off.** When multiple players enter the same boss fight, a short
  distance-weighted election delay plus simultaneous-owner tie-breaking elects the player nearest the boss (entity
  position at `entity+0xc8` for BT catchers; lowest player id on ties). If a joined participant stays at least 15 m
  nearer to the boss than the owner for 2 s (after a 5 s cooldown), the owner sends a `HandOff` state naming that
  participant and steps down to visitor while the successor takes over at the current health. If the owner dies, leaves
  or disconnects, the nearest surviving participant takes over at the synced health.
- **Health and damage mirroring.** Other players send cumulative damage (and optional stagger) reports (`ReportFormat`
  111, every 250 ms on change or 1 s keep-alive) to the owner; the owner applies incremental deltas (`>= 0.05 %`, never
  below `Floor = 0.05 %` so BT catchers stay killable). The owner broadcasts authoritative health (`StateFormat` 110,
  every 250 ms on change or 1 s keep-alive); participants mirror it only downward (never healing), clamped to `Floor`,
  with a write rate limit (`MirrorEveryMs = 200 ms`) and threshold (`MirrorThreshold = 0.25 %`), updating their own
  baseline so mirrored drops are never echoed back.
- **The titan (catcher type 3).** It has no catcher base component (live: "active catcher component not found" in the
  Boss Battle replay 289), so the reader looks for its `DSCatcherTitanDamageComponent` (vtable `0x3dac080`, owner
  entity at `+0x48`) and reads the life from that component's state block: `S = *(component+0x880)`, life `S+0x50`,
  full life `S+0x54`. The writer re-reads the same component and state block and writes a lower, nonzero life at
  `S+0x50` (the titan dies when its update sees life <= 0, so the floor matters). **Static, not verified live**
  (`game_offsets.md`, "Titan and Higgs health").
- **Human health (experimental, off by default).** `group_boss_higgs` and `group_boss_cliff` independently enable
  the human readers. Each also needs its `group_boss_<kind>_unit_rva` (both measured live and the defaults). The reader uses the actor manager, an exact unit-vtable match, and exactly one
  live LOD-2 actor in that unit, whose class must be the boss's own (`DSHiggsGameActor` `0x3e2b738`,
  `DSCliffGameActor` `0x3e2c958`). Missing, multiple or unreadable candidates refuse; it never picks a nearby NPC.
  Both keep their life on that actor. Higgs: phase `+0x154` (0..2), life `+0x158`, the phase's full life at
  `+0x160 + 4 * phase`; percent is life over the current phase's full life, as the game computes it, and the writer
  refuses when the phase changed since the read. Cliff: life `+0x160` out of `MaxLife` in his config
  (`*(actor+0xb8)+0x20`). The writer stores a lower, nonzero life. With a flag on, a bare `BossBattle` is read as that
  boss when his unit and actor are up. Health is normalized to percent for the existing owner/visitor protocol;
  position uses `entity+0xc8`; no human stagger/guard/poise writes are enabled. **Static, not verified live**
  (`game_offsets.md`, "Titan and Higgs health", "Cliff health").
- **Safe refusal.** With either human flag off, its original unverified-reader refusal remains, even if another caller
  supplies understood parts. Unknown `BossBattle` states and catcher types outside 0–4 also refuse. The mod logs
  `STORYBOSS refused safely: ...` (plus a one-shot actor-unit summary), notifies once and writes nothing.
  The experimental flags do not identify bosses by themselves: without a unit RVA (Cliff) they still refuse. See
  `game_offsets.md`, "Human story boss readers" and "Titan and Higgs health", for the constants and the live checks.

- **A fight still starting is not refused.** The game sets `BossBattle` through the fight's loading screen and opening
  cutscene before the boss is spawned (seen live in a Boss Battle replay of the first catcher: `BossBattle` with
  `Setup`, `SystemPause`, `WaitCloseLoadingScreen`, then with `Cutscene`, then in gameplay before the catcher was up).
  A bare `BossBattle` (no catcher, no known human-boss flag) is waited out (`STORYBOSS BossBattle without a boss yet:
  waiting for the fight to start`, status `start_waits`) and refused only if it is still unrecognised 30 s
  (`BossStartGraceMs`) after the last look with loading, setup, pause or cutscene flags. A human boss whose
  `group_boss_<name>` flag is on but whose actor is not found yet (live: the Boss Battle replay 292 sets `WW1` before
  Cliff spawns) is waited out the same way (`STORYBOSS Cliff not spawned yet: waiting for the fight to start`,
  `start_waits`) and refused only if still not found after the grace. With the flag off, or an invalid unit RVA, a
  human boss is refused at once, as before (test `humanStartGrace`, mutant `HUMAN_START_REFUSES`).

Log lines: `STORYBOSS ready`, `STORYBOSS owning ...`, `STORYBOSS joining ...`, `STORYBOSS player X dealt ...`,
`STORYBOSS handing off ...`, `STORYBOSS received hand-off ...`, `STORYBOSS refused safely: ...`,
`STORYBOSS BossBattle without a boss yet: ...`, `STORYBOSS <boss> not spawned yet: ...`, `STORYBOSS test: ...` (lab command `puppet.cargo storybosshit 100+N`:
N percent off the story boss as this reader sees it, through the same writer; the titan and Higgs have no other
lab hit). `mod_status` has
`"group_bosses"` (including `higgs`, `cliff` and both unit RVAs; `"fake_boss"` in the fake build). Tests:
`storyboss_test.cpp` (34 mutants: `UNKNOWN_ALLOW`,
`KIND_MIX`, `NO_BOSS_JOINS`, `REPLAY_HOSTS`, `REPLAY_OFF`, `REPLAY_READ`, `HEAL`, `KILL_ZERO`, `ECHO`, `DOUBLE`, `MIRROR_RATE`, `MIRROR_THRESHOLD`,
`NO_HANDOFF`, `HANDOFF_FLAP`, `NO_MERGE`, `HIGGS_OFF`, `CLIFF_OFF`, `HUMAN_UNIT`, `HUMAN_BOUNDS`, `HUMAN_LIVE`,
`HUMAN_AMBIGUOUS`, `HUMAN_HEALTH`, `HUMAN_STALE`, `HUMAN_WRITE_SAFE`, `HUMAN_CONFIG`, `HUMAN_RVA`, `START_REFUSES`, `HUMAN_ACTOR`, `HIGGS_PHASE`, `HIGGS_PHASE_CHANGE`,
`TITAN_VTABLE`, `TITAN_OWNER`, `TITAN_STALE`, `TITAN_WRITE_SAFE`).
The human cases use native-layout fake memory through real relay clients: join, damage both ways, mirrored health,
no echo, floor and disabled-kind refusal. Run just this family with `MUTANT_JOBS=3 make -j3 storyboss-test`.
`test_storyboss_group.py` (seven real mod copies in the fake world against
the real `coop-world`, with mutant builds `fake-storyboss-settings.so`, `fake-storyboss-unknown.so`,
`fake-storyboss-echo.so`), `unit.cpp` (`CONFIG_GROUP_BOSSES`), and `world/fight_test.cpp` (`RELAY_STORYBOSS_MERGE`).
Not run with a game.

### Boss Battle replays as story bosses (`group_boss_replays`; built without a game, 2026-11-22)

A campaign BT boss is reached only from a save at that point of the story. To fight one on demand (for tests, and later
for players), `"group_boss_replays": true` (needs `group_bosses`; off by default) lets the replay of the private room's
Boss Battle menu count as a story boss: each player starts the same replay in his own game (the game loads the arena and
spawns the boss itself), and the players near each other in it share one boss as above (kinds 111 whale, 112 titan,
110 the other catchers; owner, visitors, hand-off, one life). `game_offsets.md`, "A story BT boss on demand", has why
this route and not spawning a whale in the open world.

- A replay is read as a boss fight when `BossBattle` is set, its catchers are up, or a known human arena flag is set
  (human sharing still needs the per-kind opt-in and measured unit RVA; whether a replay sets
  `BossBattle` has not been seen live). Without the option nothing changes: replays stay `group_replays`' alone.
- With `group_replays` on too, a replay one player starts still starts in the private rooms of the others (that
  feature's start), but `group_replays` neither says nor writes the boss's life: `group_bosses` owns it
  (`REPLAY the boss's life is left to group_bosses`), so one game never has two writers.
- Each player's replay is his own game's: a menu row can mean another boss in another player's game, and the fight
  is only shared when the kinds match. A player in a replay near a player in the campaign fight of the same kind (same
  arena) would share it too; nothing marks the two apart.

Status `group_bosses.replays`; log `STORYBOSS ready (...; Boss Battle replays shared as story bosses)`. Tests:
`storyboss_test.cpp` (two replays share a whale, a third player without the option is left alone; the reader with and
without the option; mutants `REPLAY_OFF`, `REPLAY_READ`, and `REPLAY_HOSTS` still holds the default), `groupreplay_test.cpp`
(`LIVES_TWICE`), `unit.cpp` (`CONFIG_GROUP_BOSS_REPLAYS`). Not run with a game.

## MULEs in the same place in group play (`group_enemy_positions`, off by default; built 2026-11-21, run live 2026-11-22)

`group_enemies` shares who is down and which camp is alarmed; each game still walks its own MULEs, so two players raiding
one camp saw its MULEs in different places. With `group_enemy_positions` (needs `group_enemies`, `relay_mode`
`broadcast` and `others`) the two-player experiment "MULEs in the same place" (`share_enemy_positions` with
`enemy_position_goal`, below) is carried over to group play through the relay (`groupmules.h`):

- **Enemy groups.** The MULEs are grouped by the cell of a 128 m grid they stand in (the game's flat axes). Every 200 ms
  the mod samples its standing MULEs within 80 m of its porter (100 m for one already sampled; at most 12, the nearest;
  `enemy_poses.h` Sampler, so riders and fast MULEs are flagged as in two-player play).
- **One authority per group: the nearest porter.** Only the game that holds a group says it: about twice a second a
  STEER (`../core/CORE.md`, "MULEs in the same place", types 106 and 107) with each group it holds, its porter's distance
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
  MULE actor's own teleport from 6 m off while they take the walk (`groupmules::SteerSnapM`; 10 m in run gn126 left the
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
  old (each new destination makes the walk claim it again; 2 m and 2 s in run gn126 gave too few while the holder's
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
  `../world/broadcast_test.cpp` steerBudget; 10 players at one camp: one sender).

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

Live 2026-11-22, two copies 8 m apart about 60 m from the camp at 1437,216 (the smoke's paired reads, eight rounds):
the same MULEs in both games, one holder per group the whole run, the forced destinations taken (6 refusals in 40 s);
the two followed MULEs 0.6 to 14 m apart, median about 5 m, before the edge and snap changes above. With them (run
gn91): paired reads median 4.65 m, max 10.75 m; the follower's own error median 3.3 to 5.5 m; 6 teleports and 29
refusals as not walking; one copy given a new destination at every STEER hardly moved for 12 s. Then aiming ahead,
running and the out-of-view teleport above (not run live yet).

## Boss Battle replays together (`group_replays`, with `group_enemies`; built without a game, 2026-11-20)

The Director's Cut replays story bosses from the private room's Boss Battle menu (`game_offsets.md`, "Boss replays").
With `"group_replays": true` each player still fights in his own game, and the mod shares two things through the
server's world events (`../world/README.md`, kinds `replay` and `bosslife`, kept five minutes):

- **The start.** When a player starts a replay himself (fact 12 rises and the start the game checked last was one of
  the 17 replay missions), the mission, a fight number his game picks and the menu code are said once. Another player
  with the option on is told (the info log); when he is in his own private room and fights nothing, the mod writes the
  same code to the room's blackboard, as the room's own logic does after the menu, and the room's script starts the
  replay. Once per heard start, within five minutes, not within 10 s after a fight of his own; a start that has not
  begun after 30 s is given up. A replay the mod started is never said again.
- **The boss's life,** for a fight shared that way: each game says its boss's life per part in permille, when it
  changes and every 4 s, and takes its own parts down to the lowest life heard for the same fight: never up, never
  below 0.05 % (the game lets a boss die only on its own hit), never from another fight. Built for BT bosses (whale,
  titans: their catchers, `bts.h`); a human boss's life is not read yet.

If the game started another mission than the group's (a menu row can mean another boss in another player's game), the
fight is fought alone. The mod learns the started mission and the accepted code from four call sites it goes through
(`replayhooks.h`; every byte checked first). `groupreplay.h`; tests `groupreplay_test.cpp` (three players and a server
without a game; mutants JOIN_ANYWHERE, JOIN_IN_FIGHT, REJOIN, STALE, UP, ZERO, OTHER_FIGHT, SAY_JOINED, WRONG_MISSION);
config mutant CONFIG_GROUP_REPLAYS. Log lines `REPLAY ...`. Not run with a game.

Test commands in `puppet.cargo` (lab only, each `VERB N <stamp>`): `replay ID` (the game's mission start with that id;
also starts the watcher, which logs fact 12, BossBattle, AfterBeatBoss, GameOver and the private room when they
change), `replaylog 1` (installs the four hooks and logs each record: `REPLAYLOG Boss Battle accepted: code ..., row
...`, `private room hands on code ...` with the object the game passes and whether it is the porter's entity, `room
script asks a mission start ...`, `mission start ID passed the check`), `privateroom 1` / `privateroom 0` (asks the
game-flow manager to enter or leave the private room, `0x3411950`), `replaycode CODE` (in the private room only: the
code to the blackboard, `GF+0x80` and `+0x8c`; CODE+256 first makes the game's own call `0x273fe10(porter, 0x1a, 1,
0)`), `bosslife 1` (read-only, every 2 s: the porter's destructibility floats, the catchers' lives, and the actor
manager's units when they change).

## Materials and repairs on shared structures (`group_materials`, off by default; built without a game, 2026-11-20)

Levels are shared with `group_enemies` (kind `level`, above). With `"group_materials": true` (needs `online_server`,
`strand_token`, `game_thread`, no `peer`) what a porter puts into a structure short of a level, and what he repairs,
reaches the same structure in the other players' games, through the server's world events (`../world/README.md`,
"Materials and repairs on shared structures", kind `supply`). `game_offsets.md`, "Materials and repairs of a
structure", has the fields and routines.

- **What is said.** Every 2 s the mod reads each built structure with an online id: this porter's materials
  (`+0x210`), its contributors list (`+0x228`, what a served object's `mt` brought), other players' materials
  (`+0x248`) and this porter's repair materials (`+0x260`). When this porter's totals for a structure change they are
  said under the hash of its online id (the key the levels use): his own counts, and for his own structure the
  contributors list too (it came with his save). Not before the porter has settled after a load (10 s), at most 16 a
  look, again after the server's full answer (a server that started again). Pavers are left to `group_roads`.
- **Materials heard.** The server keeps one entry per structure and player; the mod sums the others'. What they put
  in, less what this game already counts from others (`+0x248`, and on another player's structure its contributors
  list, which the builder's totals include), is given with the game's routine for other players' materials (`0x2c321a0`), never past the top level's need, nothing at the top level. A rule on the game's
  own state: the same answer read again, a `level` event's raise that came first, or a reloaded save cannot make it
  count anything twice. When a give leaves the next level supplied, the level-up is queued as the menu does after a
  delivery (`0x2c69170`), once per structure and level.
- **Repairs heard.** The others' repair counts not applied here before are turned into durability with the
  structure's own repair values and its repair method (vtable `+0x140`, `0x2ca2d30`: capped at the level's full
  durability), only where the structure wears and is worn. What was applied is kept per server in
  `repairs-applied-<hash>.txt` beside the config, so neither a restart nor a reload repairs twice.
- **Not shared here:** wear itself. Each game's timefall wears its own copy (its own rain and time); sharing the lowest
  durability would undo a repair still on its way. `group_wear` (below) keeps the copies in step.
- **The builder is told:** when another player's materials or repairs reach one of this porter's own structures, the
  info log says "A porter put materials into one of your structures." (or "... repaired one of your structures.").
  Likes are not given (they are real, saved likes; `group_pings` gives those by hand).

The server decides: a player's entries are taken and listed only while what he puts into pavers would be shared there
(he offers his builds, the server takes offers without review, he may build). Log lines `SUPPLY ...`; status
`group_materials` (said, heard, given, repaired, level_ups, credits, players). `groupsupply.h`; tests
`groupsupply_test.cpp` (mutants LIST_ANY, SAY_AGAIN, TOP, ADDS, PAST_TOP, TWICE, CREDIT_ANY, CREDIT_FIRST,
QUEUE_AGAIN; two games through a server, without a game), `test_supply_group.py` (two copies of the real mod in the
fake world through the real `coop-world`; mutant build `fake-supply-adds.so`); config mutant CONFIG_GROUP_MATERIALS.
Not run with a game; not in the launcher yet.

Test commands in `puppet.cargo` (lab only, each `VERB N <stamp>`): `supply 0` lists every structure with an online id
(key, record id, type, owner, level/top, durability, own, listed, net and repair counts); `supply 2000000+ID*10+M`
repairs record ID with 50 of material M as this porter (the repair method, then `0x2c41cb0`; not the menu, so no
`setConstructionMaterials`); `supply 3000000+ID` writes half its level's full durability into record ID (to see a
repair arrive). Materials as this porter: `upgrade 1000000+ID*10+M` (above).

## Timefall wear kept in step (`group_wear`, off by default; built without a game, 2026-11-21)

Repairs are shared (`group_materials`), but each game's timefall wears its own copy of a structure, so the copies'
durability drifts apart. With `"group_wear": true` (needs `online_server`, `strand_token`, `game_thread`, no `peer`;
independent of `group_materials`, which it complements) one game's durability is the one the others follow, through
the server's world events (`../world/README.md`, "Timefall wear kept in step", kind `wear`).

- **What is said.** Every 2 s, outside events, the mod reads each built structure with an online id (as
  `group_materials` does) and, for those within 300 m of the porter that wear (a full durability at their level,
  config `+0xa0`), says its durability (`+0xd8`) and whether this porter built it: when it changed by the threshold
  since it was last said, else every 20 s (the server forgets a say after 60 s). Not before the porter has settled after
  a load (10 s), at most 16 a look. Pavers are left out.
- **Who is followed** is the server's choice, so every game agrees: the builder's game while it says the structure (he
  is near it), else the lowest player number among the games near it that said it in the last minute. The followed
  game hears nothing for it and never changes its own copy.
- **Following.** When the server hands a durability for a structure near the porter and it differs from this copy's
  by more than the threshold (2% of the full durability at its level, at least 1), this copy is set to it: one write of
  the float at `+0xd8` on the game thread (the place the lab's `supply 3000000+ID` writes), after checking that the
  object is a construction object (its table's `+0x140` is the structure repair method `0x2ca2d30`, whose bytes are
  checked first) and through the mod's committed-memory check. Never on this porter's own structures, never past the
  full durability, never below 1 (a structure collapses by its own game's wear), once per durability heard (one heard
  more than 45 s ago is dropped), and no lower value for 60 s after the durability rose here (a repair here, or the
  others' repair that `group_materials` applied, is newer than a durability said before it).

Log lines `WEAR ...`; status `group_wear` (said, heard, set, held). `groupwear.h`; tests `groupwear_test.cpp` (mutants
GRACE, NEAR, READY, OWNER, CLAMP, THRESHOLD; two games through a server, without a game), `test_wear_group.py` (two
copies of the real mod in the fake world through the real `coop-world`; mutant build `fake-wear-threshold.so`); config
mutant CONFIG_GROUP_WEAR. Not run with a game; not in the launcher yet. Unknown: whether the game's own wear or its
structure state reacts to a durability written from outside (the lab's half-durability write was followed by a repair
live, 2026-11-20, so the field is the one the game reads), and how fast timefall wears a structure (so whether 2% is
the right threshold).

## Orders taken together in group play (`group_orders`, off by default; the server's rule `cargo`; not run in a game)

Two-player play shares every standard order with the partner (`share_orders`, `share_order_units`). In a group there is
no partner, so an order is shared by the players who were there when it was taken (`grouporders.h`):

- A standard order (a repeatable delivery or collection; never a main or sub order) this porter takes at a terminal
  starts a **party**: the start is said to the server (`../world/README.md`, "Orders taken together") with a fresh
  party number and where the porter stands. An order under way when the game loads starts none.
- A game whose porter stands within 30 m of that place, within two minutes of the start, with the same order available
  in his own world, takes it on too with the game's own start request (the one `share_orders` uses) and is in that
  party; the game makes his own cargo for it. The info log says "A porter here took this order: it is under way for you
  too. Give it up to go alone." A start the game does not show within 15 s is dropped.
- A unit anyone of the party hands in is marked delivered in the others' games as `share_order_units` does for the
  partner (the row's packed word and the cargo's two condition values, then its state; only a row still not delivered),
  and their copy of that cargo lying in the world is removed (never one on a porter).
- A success said by anyone of the party completes the order in the others' games (the game's success request); a
  give-up by the one who took it gives it up in theirs; a member who gives up leaves the party alone, and is not taken
  back into it.
- Each game decides about its own world only: a start only for an order available there, a unit only for a row of the
  party's order under way there, an end only for the party's order under way there. Nothing done for the party is said
  back. A load leaves every party (they are kept in memory only). Nothing is written to the save but through the game's
  own requests and the unit rows, as in two-player play.

Requires `online_server`, `strand_token`, `game_thread` and `puppet_probe`, and no `peer`. The launcher does not write it
yet. It uses the same courier as `group_enemies` (one read of `…/coop/events` every 2 s). A server whose rule `cargo` is
off refuses the events and the log says so once. Log lines `GROUPORDER`. Tests `grouporders_test.cpp` (leader,
member, who joins and from where, a refused or stuck start, a load; mutants ECHO, FAR, STALE, NOT_MINE, MEMBER_FAIL,
UNIT_ANY, REJOIN, OLD_START, STATE in `test_game_thread_mutants.py grouporders`), `groupevents_test.cpp` (the extra
fields), config mutant CONFIG_GROUP_ORDERS.

What a live run must check: that the start request takes an order on in a second game whose porter stands at the same
terminal (the request worked live from the partner's game, 2026-11-12); what the joiner's game makes of the cases it
lays out; a unit handed in by one player marked delivered in the other's game and that copy gone; the success reaching
the other game; the leader's give-up; and that nothing is told twice.

## Strand notices (`strand_notices`, off by default; live once, 2026-11-17)

The rule behind it: no surprises. A game builds in its own world whatever the server does, uploads the structure and
is answered as always; whether the server shares it is the server's policy and the player's choices
(`../world/README.md`, "Server policy"). With `"strand_notices": true`, `"strand_token": "..."` and `online_server`,
the game's info log says so, naming the server by its display name ("this server" without one):

| What became of an upload | The line |
|---|---|
| held: members only | "Your ladder is not shared on North: only members' builds are shared here." |
| held: nobody's are shared | "Your ladder is not shared on North: no builds are shared here." |
| held: his limit | "Your ladder is not shared on North: you have reached the limit of shared builds here." |
| kept: his choice (`offer_builds` no) | "Your ladder is kept for you on North (your choice)." |
| kept: the owner's review said no | "Your ladder is kept for you on North: the owner did not accept it." |
| kept: the server takes no offers | "Your ladder is kept for you on North: builds are not shared here." |
| waits for the owner | "Your ladder is waiting for the owner's review on North." |
| waits for his answer (`ask`) | "Your ladder is waiting for your answer on North: offer it in the launcher." |
| later shared (made a member, accepted, offered) | "Your ladder is now shared on North." |

Once per object and state; nothing for what is shared at once, for a withdrawal (a remnant), for his own no in the
launcher, or for what he had on the server before the game started. Several of one kind of news in one read are one
line ("3 of your builds are not shared on North: ..."). The lines go through the notices' queue: shown only in the
world, 2.5 s apart, at most four waiting (`notice.h`). They need no partner and turn on no partner notice.

How the mod learns it: it cannot see the game's own upload, so a thread of its own (never the game's) asks the server
every 5 s, `GET [/PREFIX]/coop/notices?since=VERSION` with the header `X-Coop-Token: TOKEN`, at the address and
prefix of `online_server` (`../world/README.md`, "What the game is told"). The first answer lists all of the player's
objects there and is taken as what was there before; after that the server lists only what changed since the version
of the last answer, or everything again after it started again, and the mod compares with what it knows
(`strand_notices.h`, `Tracker`). A read that fails is tried again after 10, 20, then every 30 s; a token the server
refuses (403) ends the reads until the game is started again from the launcher. Log lines start with `STRAND`;
`mod_status` has `"strand": {on, reads, answers, failures, told, known, refused, pending, offer_old}`. Each answer also
says what applies to the player's older strand (`offer_old`, yes or no); `offer_strand` acts on it ("Offering your
existing strand"). With `offer_strand` and without `strand_notices` the same reads are made for that word only, and
none of their lines is told.

Why a token: the game signs in with its own HTTP calls and the mod holds no key (under identity keys only the
launcher has one). The launcher takes a notice token for the player just before the game starts (any identity: on a
server that takes keys by a signed call) and writes it into `mod.json` (`../launcher/README.md`); the token reads
that player's own objects built on that server and nothing else (no sign-in, no session, no API call, no relay). It
travels in a header, never in the address (which the server's `--trace` writes), and plain HTTP like the rest: use a
LAN or a VPN. Why opt-in in the mod and on in the launcher: a hand-written config does only what it says, as for
every feature; the launcher's player has just seen the server's rules, and a build of his that is not shared should
not be a surprise later.

Config: `strand_notices` needs `online_server` of the form `http://ADDRESS:PORT[/PREFIX][/k/NAME|/t/TICKET]/auth/ds`
and `strand_token` (1 to 32 letters and digits); `strand_token` without `strand_notices` or `offer_strand` is refused
(mutant CONFIG_STRAND).

Tests: `strand_notices_test.cpp` (the answer read strictly; every line above and their length; what is told from a
run of answers: nothing first, once per object and state, nothing for shared, remnant or his own no, one line per
kind of news, "now shared"; when to read again; the reads on their thread against a scripted server, from each
version, stopping on a refusal; the server's word on the older strand, read strictly, kept while the server is away and
gone with a refused token or an answer that does not say it; one HTTP read over loopback), mutants PARSE, FIRST, ONCE,
SHARED, CHOICE, GROUP, SINCE, STOP, BACKOFF, OLD_PARSE, OLD_REFUSED (`test_game_thread_mutants.py strand`). `test_strand_notices.py` runs the real mod in the fake
world (`build/fake.so`, its info log recorded and shown in `mod_status` as `notices_shown`) in a group config
against the built `coop-world` named North with members' builds only, the test uploading as the player's game: nothing
for what was there before; a held ladder and a held cairn told once each in the words above; nothing for another
player's upload; after the owner made him a member and accepted the ladder with the server stopped and started again,
"Your ladder is now shared on North." and nothing again for the cairn; nothing for an upload shared at once; and
without `strand_notices` no line and no read of the server; with `offer_strand` alone, the server's yes and then the
player's no (changed through the launcher's API) read, and no line about a held ladder. Four mutant builds must fail
it: `fake-strand-once.so` (told again whenever listed), `fake-strand-partner.so` (lines only beside the partner's
notices), `fake-strand-off.so` (a game reads the server without `strand_notices`), `fake-offer-lines.so` (the lines of
`offer_strand`'s reads told). Not run with a game: the info log is the one
the partner notices use live; whether the game's upload and the server's answer come before the next read (5 s) is
as designed, not measured.

## Shared MULEs, BTs, orders and roads (`share_enemies`, `share_orders`, `share_order_units`, `share_roads`; off by default)

Each game keeps simulating its own world; these settings share the outcome of what a player does in it. They need
`game_thread` and a partner; the launcher's play setup turns the first two on.

- `"share_enemies": true` (`enemies.h`): a MULE one player puts down (knocked out, fainted, asleep, dead) is put
  down in the partner's game with the game's own defeat function, and a camp that comes to know someone is there is
  alarmed in the partner's game. MULEs are matched by the UUID of their locator, which is the same in every game.
  A voidout's crater is shared too (`voidout.h`): the crater a voidout leaves in one world is added to the other's
  list of craters the way the game queues one, already activated, so the hole and its floating debris appear without
  the blast's effects; it is saved with the world like the game's own.
  Where MULEs are and who they chase is not shared. On joining, the MULEs that are down and the BTs that are
  destroyed in each player's world are applied in the other's too.
  The same setting shares BTs (`bts.h`): a BT area is active for both players through the shared rain
  (`share_environment`); a BT one player destroys is gone in the partner's game; when one player is pulled into a
  boss fight, it starts for a partner within 300 m (and for one who comes near while it runs); and when either
  player's fight ends with the area cleared, the partner's ends the same way. The two games' bosses share one health
  bar: the life a player takes off its own boss is taken off the partner's (in percent of full life, so different
  difficulties compare). The mod never takes a boss to zero itself: the game only lets a boss die on a real hit, so
  the player who lands the last hit sees the death and the partner's fight ends with the cleared area. Each game
  still runs its own BTs: where they drift, whom they notice and what the boss does is not shared. For more than
  two players, where one game owns the fight and the others visit it, see "Fights with visitors" below.
- `"share_roads": true` (`roads.h`; on in the launcher's setup): what a player delivers to an auto-paver is counted
  at the partner's paver as delivered by others, through the game's own routine for online contributions, and a road
  one player completes is completed for the partner, so both see it built. Pavers are matched by the game's own
  construction id. On joining (and after a save is loaded) each player's game also tells the other all its pavers
  hold and which roads are built, and each paver is topped up to the larger of the two: both worlds end up with the
  roads of either, and they stay in the save. The partner's cargo is not touched and the partner gets no likes.
- Structure upgrades need no setting (they go with shared structures): a structure that reaches a higher level in one
  game, the builder's own or the partner's copy of it, is raised to that level in the other (`structures.h`,
  `LevelSync`). The other game needs the game's own build time for the level-up (about a minute). Materials are
  shared as they are delivered (`MaterialSync`): what one player puts into a structure, his own or the partner's
  copy, counts in the other game as delivered by others.
- `"share_saved_structures": true` (`structures.h`; on in the launcher's setup): on joining, and after a save is
  loaded, the structures a player's save already has are built in the partner's world too, as the game's structures
  of other players; the partner skips those that already stand there. Without it only structures built while the
  two play together are shared.
- `"share_orders": true` (`orders.h`): a standard order (the repeatable deliveries and collections) one player takes
  on, completes or gives up does the same in the partner's game, through the game's own mission requests. Main and
  sub orders are never shared. Each game has its own cargo for the order; whoever hands it in completes it for both.
- `"share_order_units": true` (with `share_orders`; also on in the launcher's setup): a cargo unit one player hands
  in is delivered in the partner's game too and the partner's copy of that cargo is removed, so two players can
  each carry part of an order.

- `"share_order_load": true` (with `share_orders`, best with `share_order_units`; `orderload.h`; run live with two
  copies, 2026-11-16: the taking of an order, a case put down, picked up by the partner and handed in by him, the
  rest handed in by the taker, the order a success in both): one shared load per order. Only the player who took the order at the terminal keeps its cargo: the game
  that took the order on for the partner removes the cargo it made for it (cases lying in the world only, never one
  on the porter). A case of the order that a porter puts down goes to the partner as shared cargo with a tag naming
  the order, the unit and the item, and the partner's game makes it with the game's own cargo creator, filled as the
  mission system fills it, so the copy is the order's cargo there and either player can pick it up and hand it in.
  When one picks it up the other's copy goes, as with all shared cargo. Orders both games already had under way when
  the players met keep their two loads (the game refuses a second case of a unit it still holds). The copy gets the
  case's two condition values as they were when it was put down. A case that is handed in at a terminal also goes
  from the porter to the world; it is told apart by its unit, which is delivered by then, and is not sent (the first
  live hand-in made the delivered unit again as a new case at the partner's delivery terminal), and a game never
  makes a case of a unit it counts as delivered.

Log lines: `ENEMY ...`, `ORDER ...`, `ORDERLOAD ...`. Test commands in `puppet.cargo` (lab only): `mule <kind>`,
`order <id>`, `unit <id*10+n>`, `unitlose <id*10+n>`, `loadinfo <id>` (every cargo record of the order as the shared
load reads it), `loadsave <id*100+n>` and `loadmake 0` (remember a case, then make it again behind the porter with the
creator the shared load uses); in `puppet.ride`: `place X Y Z HEADING`.

## Delivery rewards and connection levels (`share_rewards`, with `share_orders`; off by default)

Run live: the read, the add routine alone, and two copies (one facility's point added in one game reached the other,
which added the shortfall with its own routine; both read the same total, nothing bounced). Adding points up to a
facility's cap left its level at 2: static reading (`game_offsets.md`, "Why points at the cap left the level at 2")
shows the add routine does recompute the level, but never above the facility's level cap, a fact the story
changes; the mod reads the right field and has nothing else to call. Both were then seen live: that facility's
level cap reads 2, and a facility below its cap (level 3, cap 5) went to level 4 with one point added and to level 5
at its points cap, in the add call itself, without a fault. A real delivery between two copies ran on 2026-11-16
(step 4 below): an order handed in in parts by both players at the Engineer's left that facility at 793 points in
both games (the game that had paid less added 86), and nothing bounced. Each game paid its own porter for the order:
183 likes to the one who handed in three cases, 97 to the one who handed in one.

`"share_rewards": true` (`rewards.h`; refused without `share_orders`). A facility's connection level (the stars of a
knot city or a prepper) is a points total and a level in the game's residents system. Each mod reads every
facility's record once a second. When a facility's points rise in its game (a delivery handed in there), it tells
the partner the new total (CARGO event type 23: name hash, points, level), and the partner's game is topped up to
that total with the game's own "add connection points" routine, the one a delivery's reward calls, which also runs
the level-ups and what they unlock. The level the game gives is the number of thresholds the points have reached,
held to the facility's level cap in that game: with a partner who is further in the story the points are equal and
the level can stay behind until the local story raises the cap and points are next added. Rules:

- totals travel, never amounts: a delivery both games rewarded is not counted twice;
- only up: a total at or below the local one adds nothing, a total of zero is refused on the wire, and nothing is
  added past the game's own cap for that facility;
- what is added here for the partner is not sent back; more than three facilities rising in one look is a loaded
  save and is learnt silently; a top-up waits until the porter is in the world and no game event runs;
- a record counts only when its resource is one the residents system lists, of the same class as the others, with
  the record's key as its name, and its numbers in the game's range;
- only rises seen while connected are sent: two saves that already differ are not levelled on joining.

Static research (`game_offsets.md`, "Delivery rewards") says the partner's game already runs the game's reward
routine when an order is completed by request; how much it gives there is unknown, and the top-up closes the gap
for connection points. The porter's likes and the five grade totals are read for the log only and are not shared.
Connection points are real, saved progress, which is why the setting is off unless asked for.

Log lines: `REWARD sharing on: add armed`, `REWARD facility <hash> rose here to <points> points (level <n>) ->
partner`, `REWARD partner's facility <hash> is at <points> points (level <n>): <k> added here, <a> -> <b> points,
level <x> -> <y>`, followed by `(level cap <H>, points alone give level <n>)` when the level stays behind the
partner's (or `nothing to add`, `unknown here`, `not added (add unavailable)`), `REWARD refused: malformed
news`. Test commands in `puppet.cargo` (lab only): `rewards 0` (every facility: row, name hash, points, level, floor,
cap, then `level cap <H>, points alone give level <n>`; the cap is `unknown` when the fact database cannot be
read), `rewards 1` (the porter's likes and grade totals), `reward_add <row*10000+points>` (adds 1..9999 points to
that row's facility with the game's routine and prints the same two numbers; needs `share_rewards`).

Live checklist (Episode 3 save in both copies, the crash recorder on, `share_orders`, `share_order_units` and
`share_rewards` on in both; steps 1 and 2 have been run as written, the others not):

1. Read only, one copy: `rewards 0`, then `rewards 1`. Expect `REWARD test: <n> facilities` with n above 0 and one
   row per facility; the facilities the save has delivered to show points above their floor and a level that
   matches the stars on the map; the others sit at their floor. Expect `REWARD test: porter readable
   likes <a> online <b> experience <five numbers> level <five numbers>`, with likes equal to the totals of the
   porter's status screen. `unreadable`, or levels that do not match the status screen, means the grade state's
   masks are not understood: stop and record the numbers. Zero facilities means the table layout is wrong.
2. The candidate call alone, one copy, standing in the open: `reward_add <row*10000+1>` on a facility below its cap.
   Expect `REWARD test: facility <hash> points <p> level <l> ...: 1 added, now points <p+1> level <l>` and no
   fault record. Then an amount that crosses the next threshold, on a row whose level is below its `level cap`
   (a row at its cap keeps its level whatever is added; the thresholds are not printed: add in steps until the
   level changes). Expect the level to rise by one and the game's own level-up notice; record what the
   game shows and whether anything is unlocked. A `STALL` line or a crash record means the routine
   is not safe to call from the mod's tick: stop, keep the record, leave `share_rewards` off.
3. Save and reload that copy: `rewards 0` shows the raised numbers (they are saved state).
4. What a request pays, two connected copies: `rewards 0` and `rewards 1` in both, then one player takes a standard
   order at a terminal, carries it and hands it in at the other facility's terminal. Expect on his side `ORDER
   success of <id> here -> partner` and `REWARD facility <hash> rose here to <P> points (level <L>) -> partner`; on
   the partner's side `ORDER partner: success of <id> requested`, then either `REWARD facility <hash> rose here ...`
   (the request paid there too) and `REWARD partner's facility <hash> is at <P> points ...: <k> added here` with k
   the shortfall, or `nothing to add`. Read `rewards 0` and `rewards 1` in both again: the facility's points and
   level are equal in both games; the difference of each porter's likes and grade totals before and after is the
   answer to "what is each player paid".
5. No echo and no double count: after step 4 neither log gains another `REWARD` line for that facility, and a
   second `rewards 0` ten seconds later shows the same points in both games.
6. The other direction: the partner hands in an order at a facility where he is ahead of the first player; the
   first player's game is topped up, the partner's is not lowered.
7. A loaded save: load an older checkpoint in one copy while connected. Expect no `REWARD facility ... -> partner`
   lines from the load, and no lowering in the partner's game.
8. After every run: the real saves are byte-identical.
## MULEs in the same place (`share_enemy_positions`; experiment, off by default)

Run live, two copies about 60 m from a camp: the guest's game moved its MULEs to the host's places (20 moves in 40 s);
one MULE stayed within 0.3 to 3.7 m of the host's. Seen and not solved: the guest's own MULE walks off again after
each move (its game gives it another goal), so a MULE that the two games send different ways is put back about every
2 s, which shows as a jump of 4 to 5 m. Position alone is not enough for those; their goal has to follow too. Outside
the range the two worlds differ freely (the same patrol group was 100 to 296 m apart).
What gives a MULE its goal, and the ways to make it follow the host's, are read from the code in `game_offsets.md`
("What gives a MULE its goal"): the best supported is the game's own forced destination for a walk in progress. None
is implemented; that section has the live checks that come first.

With `share_enemies` each game has the same MULEs (same locator UUIDs) but moves them itself, so in a fight the two
players see them in different places. `"share_enemy_positions": true` (needs `share_enemies` and a `role`;
`enemy_poses.h`) makes the host's game the one that says where they are:

- **Host**, five times a second: the standing MULEs within 80 m of either player (100 m for one it already sends, so
  one at the edge does not go in and out), the twelve nearest, each with its
  identity (52 bits of the locator UUID), position, heading and two flags (it has a body in the host's game; it moves
  faster than a person, i.e. it rides). They go in the core's unreliable `ENEMIES` datagram (`core/CORE.md`), not in
  the ordered event stream: a lost sample is replaced by the next one.
- **Guest**, five times a second, for each of its own MULEs the host named: nothing while it is within 0.75 m of the
  host's place; from 4 m, once that has lasted 0.3 s and not more often than every 2 s, the MULE actor's own teleport
  to the host's pose (`game_offsets.md`, "Moving a MULE": the call the game's script teleport makes; the game puts it
  on the navigation mesh); a MULE with no body in the guest's game (out of sight) is put there from 0.75 m, at most
  once a second. With `"enemy_position_pull": true` an error between 0.75 m and 4 m is taken away in steps of half
  a metre, at most two a second (each step is a short teleport; whether that looks right is not known, so it is a
  separate key).
- **Guest, walking instead of jumping** (`"enemy_position_goal": true`, needs `share_enemy_positions`; live
  2026-11-15): every look, up to six MULEs with a body that are more than 0.75 m off get the host's place as their
  walk's destination through the game's own forced destination (`mule_goal.h`: three doubles and one bit in the
  MULE's request block, a checked write and no call; the game's walk reads it, clears it and walks there). A MULE
  whose write was taken in the last 1.5 s is not stepped and is teleported only from 10 m. The write is refused,
  and the teleport rules above stay in force, for a MULE that is not walking (it stands in a wait step, or runs
  with another goal), whose AI is held still, that is nearer than 6 m to the guest's porter, or whose objects are
  not the ones read from the image; nothing is written while the last destination is still waiting to be read.
  Live, two copies 60 m from a camp for 40 s: 144 destinations taken, 4 teleports (20 in the same scenario without
  the key), the MULEs the host sent within 0.1 to 4.6 m of the host's, no fault. A second run, with a truck patrol
  in range and most MULEs standing: 170 taken, 983 refused as not walking, 59 teleports, within 1.3 m.
- **Riders** (2026-11-16): a MULE on a truck is a child entity of the truck (read live: the five MULEs of a truck
  patrol had a parent entity, the same one in each game, and no other MULE had any). The host flags such a MULE like
  a fast one and the guest moves neither a flagged MULE nor one that rides in its own game: the actor's teleport
  does not take a rider out of its seat. Truck patrols are therefore each game's own. `muleat` ends a rider's row
  with `rides`.
- **A teleport that does not move the MULE** for another reason is tried again later and later (4 s, 8 s, ... up to
  a minute) instead of every second or two; `ENEMYPOS guest: MULE <key> stayed where it was ...` says so. (This is
  how the riders were found: five MULEs 140 m from the host's, put there every second without effect.)
- **Never moved:** a MULE that is down, dead or removed in the guest's game; one within 3 m of the guest's porter
  (a fight hand to hand stays the guest's own, and its hits land where the guest sees them); a pose within 1.5 m of
  the guest's porter; a MULE that rides (the host's flag, a parent entity in the guest's game, or faster than 9 m/s there); anything when
  the host's newest sample is over a second old or the link is down; a MULE the host did not name; an error over
  150 m. At most two native calls per look, the largest errors first. The native call checks the actor each time
  (committed memory, the MULE actor's vtable with the teleport in its slot, the live byte) and the functions' code
  when it is first used (`ENEMYPOS unavailable: ...` when the image differs: then nothing is moved).

What this cannot do: the guest's MULEs still chase the guest's porter and the host's chase the host's, so a MULE that
runs at the guest is pulled back to where the host's game has it (walking somewhere else) until it is within 3 m of
him. MULEs that fight the partner's body need the AI to know that body (`game_offsets.md`, same section; research
only).

Log lines: `ENEMYPOS host: N MULEs near the players -> partner (sample S)` (the first sample and every 300th),
`ENEMYPOS guest: the host's first sample, ...`, `ENEMYPOS guest: MULE <key> teleported|stepped, it was E m from the
host's, to X,Y,Z (moved M, refused R)` (the first twenty and every fiftieth); with `enemy_position_goal`, `ENEMYGOAL guest: MULE <key>
sent walking, it was E m from the host's, to X,Y,Z (writes W, refused R)` (the first twenty and every 200th) and every
ten seconds `ENEMYGOAL guest: writes W refused R walking now N teleports T; <reason> <count>; ...`. Test commands in `puppet.cargo` (lab
only): `muleat <n> <stamp>` (read-only: the n nearest MULEs with key, id, LOD, state, position, heading, distance) and
`mulemove <cm> <stamp>` (the nearest standing MULE moved that many centimetres east with the same native call, then
read back: `MULEPOS test: key K lod L D m away, from ... asked ... now ... moved`). The stand-in partner sends a fixed
pose as a host would: `coop-partner --role host ... --mule KEY X Y Z HEADING`.

Two more test commands in `puppet.cargo` look at a MULE's movement goal (both run live 2026-11-15: the chain reads as
described in both games, and a forced destination is taken within half a second) (`mule_goal.h`; `game_offsets.md`, "What gives
a MULE its goal"). Lab only, no config key of their own; both answer `MULEGOAL test: off (share_enemy_positions is not
set)` without `share_enemy_positions`:

- `mulegoal <n> <stamp>` (read-only, guarded reads, nothing called): a header `MULEGOAL test: M MULEs with a body, N
  shown, porter at X,Y,Z`, then for each of the n nearest MULEs with a body (at most 12) one line
  `MULEGOAL test: key K id I life S at X,Y,Z dist D` followed by the chain fields, always in this order:
  `entity E component C componentvt V ai50 A ai80 A agree yes|no aivt V state B walk yes|no goal G dest9e0 X,Y,Z
  dest850 X,Y,Z d D dvt V index I request R forced X,Y,Z flags32 F flags8 F parent P [parentvt V]` (the parent is
  the entity the MULE hangs under: 0, or a rider's truck). Addresses and flags are hexadecimal
  without a prefix; a vtable is `image+OFFSET` when it lies in the game's image; a link that could not be read, and
  everything behind it, is the word `unreadable`. `component 0` = no AI component, `walk no goal 0` = the body-goal
  table holds no walk goal now.
- `mulegoto <cm> <stamp>` (a checked write of three doubles and one bit; no call): the nearest standing MULE with a
  body that walks (a walk goal whose destination is over 1 m from it), 6 m or more from the porter, gets a forced
  destination `cm` centimetres (at most 5000) east of its own destination. `mulegoto <cm+1000000> <stamp>` repeats the
  write every tick for 5 s; `mulegoto <cm+2000000> <stamp>` writes once for the nearest MULE that stands at its walk
  goal and watches it for 20 s (does a standing MULE take it when it next walks? not answered yet). Lines: `MULEGOAL test: forced before key K cm C repeat 0|1 to X,Y,Z at X,Y,Z dist D` +
  chain fields; `MULEGOAL test: forced after key K result written` (or `result REFUSED: reason`) + chain fields; then
  twice a second, until 3 s after the last write, `MULEGOAL test: forced watch key K phase writing|after writes W
  refusals R last ok|reason at X,Y,Z` + chain fields; at the end `MULEGOAL test: forced end key K writes W refusals R
  last ok|reason`. Nothing is written, and `MULEGOAL test: forced refused: reason` is logged, when the offset is over
  5000, an earlier `mulegoto` is still watched, or none of the 12 nearest standing MULEs passes every check: a
  `DSAIIndividualComponent` (image+0x3dca218), the AI the same by both of its pointers and a `DSAIIndividual`
  (image+0x3e11880), the AI running (its state byte 0), a walk goal with both destinations equal and finite, the request owner's vtable in the image's
  data, the request index 0 to 31, and plain committed read-write memory from the owner to the end of the request.
  Each repeated write reads and checks the chain again and stops (`last reason`) when an object changed.

Game-free test: `mod/mule_goal_test.cpp` (the chain on fake memory, every broken link, the write and its refusals, the wait for a destination not yet taken; 16
mutants).

Game-free tests: `core/tests/enemies.cpp` (the datagram; six guards with mutants; lossy-link fuzz),
`mod/enemy_poses_test.cpp` (selection, the correction policy, the actor checks on fake memory, and 120 fuzzed
sessions of two diverging worlds joined by two cores over a link with loss, repeats, reordering and an outage; 16
mutants, one per rule), the config rule in `unit.cpp` (`MUTANT_CONFIG_ENEMY_POSITIONS`).

### Live checklist (nothing of this has run)

A save with a MULE camp in reach (Episode 3). Positions are the game's axes. Assert from process state (the actor
list: id, LOD, position, life state of every MULE), not from the log alone.

1. **Read only, one copy.** Porter 60 m from a camp. `muleat 12`: twelve rows; positions equal to the actor list read
   from the process; headings change when a MULE turns. No native call is made.
2. **One teleport, one copy, out of sight.** Porter over 100 m from the camp (no MULE at LOD 2). `mulemove 500`:
   `... lod 0 ... moved`, `now` = `asked` within 0.5 m in x and y (the navigation mesh may shift it), and the actor
   list shows that MULE there 5 s later (the game did not put it back). Then walk to it: it stands there, alive,
   patrols on. Crash record empty.
3. **One teleport with a body.** Porter 30 to 40 m from a standing MULE, unseen (camp phase 0). `mulemove 500`: the
   same checks with `lod 2`; in a screenshot series the MULE is at the new place, upright, animated, and walks on
   (not frozen, not sunk, not in the air). Repeat with `mulemove 50` four times, 0.5 s apart: does it slide, stutter or
   restart its animation? This decides whether `enemy_position_pull` is usable.
4. **One teleport of an alerted MULE.** As 3 with the camp on alert (`mule 9`) and the MULE running: it keeps its
   state, target and weapon after the move.
5. **The whole path with the stand-in, one copy as guest.** Take a key and a position from `muleat`; start the
   stand-in as host with `--mule KEY X+10 Y Z 0`, porter 40 m from that MULE. Expected: `ENEMYPOS guest: the host's
   first sample, 1 MULEs`, one `teleported` line with an error near 10 m, then none while the MULE stays within 4 m
   of the pose and a new one, not sooner than 2 s after the last, each time it has walked 4 m away; the actor list has
   it within 4 m of the pose. Stop the stand-in: no further `ENEMYPOS guest` line after one second.
6. **The protections, same setup.** (a) Walk the porter to within 3 m of that MULE and change the stand-in's pose to
   20 m away: no move while he is within 3 m (distance asserted from process state); (b) put the MULE down
   (`mule 1`): no move; (c) a pose 1 m from the porter: no move; (d) mutant run: the same scene with a mod built
   with `-DMUTANT_ENEMYPOS_REACH` must move the MULE in (a).
7. **Two copies.** Host and guest 30 m apart, both 40 m from the same camp, `share_enemy_positions` in both.
   Expected in the host's log `ENEMYPOS host: N MULEs ...` with N > 0 and no `ENEMYPOS guest` line; in the guest's
   the first sample and moves. Every 2 s for 2 minutes compare the two actor lists: each MULE the host sends (standing
   in both, further than 3 m from the guest's porter) is within 4 m in both games (0.75 m with the pull, and for
   MULEs without a body in the guest's game); before this feature they were up to 17 m apart. Frame time and the
   `stages` timing of both copies unchanged (two reads of 150 actors five times a second).
8. **A fight, the guest far from the host.** Guest 60 m or more from the host (asserted from both processes'
   porter positions, further than any MULE weapon reaches), the host seen by the camp. The guest's MULEs must be
   where the host's are (they run at the host's place, where the guest sees the partner's body), and none of them is
   moved while within 3 m of the guest's porter. The guest knocks one out with his hands: it goes down in both games
   (`share_enemies`) and is not moved afterwards. Not expected, and to be recorded as observed: whether any MULE
   targets the guest (each game's AI knows only its own player).
9. **Link.** The walking regression's poor link on the guest (loss and delay): moves continue, no move uses a sample
   over a second old (log ages), and after the link is cut for 5 s nothing is moved until samples return.

## Story within a session (`share_story_orders`, `story_resync`; experiments, off by default)

Run live: `story_resync` in key mode between two copies (the guest's key, the host's checkpoint written, fetched,
put in place, loaded in 2 s, the guest standing where the host saved, the two seeing each other again), and steps 1
to 5 of the checklist below on one copy. Not run live: `auto` mode, `share_story_orders`, and a resync across an
episode change.

The host's save is the story, and a guest who joins through the launcher starts from the host's checkpoint. These two
settings are for what happens after that, while both play. Both need an explicit `role`; the guest never moves the
host's story. Research and addresses: `game_offsets.md`, "Saving and loading on request" and "Story orders".

**`"share_story_orders": true`** (with `share_orders`; `orders.h`): the host's main and sub orders travel like standard
orders: started, a unit handed in (with `share_order_units`), completed, and failed (state 8 only). The guest's game
gets the game's own mission request, the one its story scripts use, so its own story logic runs. The guest's story
orders are never sent; a story change the host receives is refused (`ORDER partner's ... does not apply here`).
Both sides log every change of a story order: `ORDER story <id hex> (detail 0|1) state A->B result C->D`.
What a main order's request sets off in the receiving game is unknown; a request that does not fit the guest's state
is refused and logged with the guest's state for that order: that line means the two stories differ, and
`story_resync` is the way back.

**`"story_resync": "key"` or `"auto"`** (`story.h`; needs the game provider and `game_thread`): the host's game writes a
checkpoint, the file goes to the guest over the mod's link, the guest's mod puts it in place as `manualsave0`
re-signed for the guest's account (the `manualsave0` that was there moves to `story-backups` beside the account
folder; the other saves stay) and asks the game to load it as the pause menu's Load Game does.

- Host, `auto`: a checkpoint is asked for when the episode changes or a main or sub order is completed, at most every
  30 s, only in the world and while the game is not saving. Host, `key`: only when the guest asks.
- Guest, `auto`: an offered checkpoint is fetched and loaded at once. Guest, `key`: the info log says the partner
  has moved the story on (with `notices`); `story_key` (a virtual-key code, default 120 = F9, 0 = none) fetches and
  loads it. With nothing on offer the key asks the host for a fresh checkpoint (at most every 10 s) and loads it when
  it arrives.
- The load waits until the guest's porter is in the world, no game event runs and the game is not saving. After the
  load the order sync learns the new world before it reports anything.
- What fails is told and given up, never retried by itself: a checkpoint that has not arrived whole after 300 s, an
  install that fails, a game that has not left the world 30 s after the load request (`STORY ... load refused`).
- The news travels on the ordered event stream (type 22: ready, ask, loaded, failed); the bytes travel as the
  launcher's save datagrams (`launcher/saves.h`) on the mod's socket, keyed by the session and the checkpoint's
  generation, checked by size and checksum, and refused unless they are a checkpoint.
- The mod only writes inside the copy's own data folder (`<data>/local/KojimaProductions/DeathStrandingDC/<the one
  account>`, found from the mod's folder); two account folders there, or none, turn the feature off with a log line.

Log lines start with `STORY`. Lab commands, file `puppet.story` in the mod folder (stamp-guarded like the others;
they need `story_resync` set or `puppet_probe` on, as in group play, and each makes one call alone): `state 0 <stamp>` (the game's save state and the
newest checkpoint), `watch <seconds> <stamp>` (that twice a second), `save 1 <stamp>` (ask the game for a
checkpoint), `load <type*100+slot> <stamp>` (ask the game to load a save: `100` = `manualsave0`, `400` = `autosave0`),
`key 1 <stamp>` (the catch-up key).

Live checklist (an authorized operator; disposable copies, one copy unless stated; expected values are what the
static reading predicts; steps 1 to 5 and the key mode of step 6 have been seen as written, and a save that changed
under the running game does load, the open question of step 5):

1. Arming. Config: the play setup plus `"story_resync":"key"` and `"role":"host"`. Expect at the first tick in the
   world `STORY resync on: host, key, key 120, save armed, load armed, account <id>`. `save off` or `load off` with
   `... function differs` means another build: stop.
2. Reading. `state 0`: expect `readable=1 in_game=1 requests=0 pending_type=255 module_state=0` (module_state is
   unknown: record it) and `newest=<the folder the copy was continued from>`.
3. Save on request. `watch 60`, then `save 1`. Expect `STORY test: asked; after: ... pending_type=4`, then in the
   watch rows `pending_type` back to 255, `requests=1` for a moment, and `newest=` changing to an autosave folder
   with a later time within a few seconds; the game shows its saving icon. Compare the file on disk with the row
   (size). If `pending_type` goes back to 255 and no file appears, the manager dropped the request: record the
   porter's situation (near a terminal, in timefall, carrying, in a BT area) and try in the open. Repeat inside a
   private room and during a cutscene to learn the refusals.
4. Load on request, the game's own save. With an existing `autosave0`: `watch 90`, then `load 400`. Expect
   `STORY test: load result 2`, `requests=1` and `module_state=3` right after, `porter=0` in the watch rows during
   the loading screen, then `porter=1` again at the save's place. `result 1` means the game does not list that save.
   A `STALL ... in 'story'` line means the call faulted: stop the copy and keep the crash record.
5. Load of a file that changed under the running game (the open question). Stop watching; copy another valid
   checkpoint of the same account over `manualsave0/checkpoint.dat` in the copy's save tree while the game runs
   (a save baseline of the test copy), then `load 100`. Expect result 2 and the world of the new file. Result 1, or the
   old world, means the game keeps its list or its bytes from start-up: the resync then needs another way to make
   the game look again (record which).
6. Two copies, key mode: host `"role":"host"`, guest `"role":"guest"`, both `"story_resync":"key"`, the guest started
   from the host's save. On the guest: `key 1`. Expect on the guest `STORY catch-up key: asking the partner for a
   checkpoint`; on the host `STORY checkpoint wanted: the partner asked`, `STORY asking the game for a checkpoint`,
   `STORY checkpoint written: autosaveN, <bytes>, generation 1`, `STORY offering ...`; on the guest `STORY fetching
   ... generation 1`, `STORY fetch 25%` .. `STORY checkpoint fetched`, `STORY the partner's checkpoint is in place as
   manualsave0`, `STORY load request result 2`, `STORY the game left the world: loading`, `STORY loaded the partner's
   checkpoint, generation 1, after N s`; on the host `STORY the partner loaded generation 1`. Then compare from both
   processes: the episode (`PROGRESS episode=`), the order records (read from both processes) and the porter's
   position (the guest stands where the host stood when the checkpoint was written). The partner body, gear and
   name must come back on both sides as after a reload.
7. Two copies, `"story_resync":"auto"` and `"share_story_orders":true` with `share_orders`: the host takes a sub
   order at a terminal and completes it. Expect `ORDER story ... state 1->4` on the host, `ORDER start of <id> here ->
   partner`, on the guest `ORDER partner: start of <id> requested` and its own `ORDER story ... state 1->4`; on
   completion `ORDER story ... result ->4` on the host, the guest's `ORDER partner: success of <id> requested`, and
   (auto) one checkpoint offered and loaded by the guest. Watch the guest's screen through the completion: a cutscene,
   a move of the porter or a result screen there is the answer to "what does a main order's request set off".
8. After every run: the real saves are byte-identical, and the guest copy's `story-backups` holds what `manualsave0`
   was before.

## The partner's name over his body (`partner_tag`, off by default)

With `"partner_tag": true` (requires `puppet_probe`) the partner body shows the partner's name (their `nickname`, which
the launcher writes from the name each player types) above its head, in the game's own hologram-name label
(`nametag.h`). Each mod sends its own nickname to the partner on every connection as CARGO events of type 10 (UTF-8 in
9-byte chunks, at most 36 bytes); until a name arrives the label reads "Partner". The label is one of the game's
hologram-name records, which the mod allocates, registers with the game's record list (0x307e170) and moves every tick;
the game's HUD projects and draws the nearest few. It goes when the body hides, a game event starts or the partner
leaves (the record is unregistered with 0x3081db0 and freed); when the world is replaced it is unregistered only if the
game's record list is still the one it joined (otherwise left alone, never freed). Log lines start with `TAG`. `puppet.ride` "tag on" / "tag off" shows it without the config. Tests:
`nametag_test.cpp` (mutants MARKUP, STILL and ORDER); live, two copies: each showed the other's nickname over the
partner body, and the label went when the other copy closed. The launcher's play setup turns it on.

**Other players' names (built, not run live).** With the same setting every other player's body (`others`, below)
gets a label of its own with the name that player sent, "Porter" until one has arrived. All labels are one set
(`nametag::Tags`): key 0 is the partner, a player id another player; each is a record of its own, made through the
same three calls only after its body exists, moved to 2.1 m above that body every tick, removed when the body hides
(a stale player, a private room, a game event here), when the player leaves, and handed back when the world is
replaced. No new game call or address is used: per body it is exactly what the partner's label does, and the native
side already kept its records in a table. The game's HUD presents three hologram names at a time, the nearest by its
own sort (`game_offsets.md`, "hologram-name records"), and how many records its list takes has only been seen with
the one partner label. So the mod registers at most four records at once (`LabelsAtOnce`): the partner's, then those
of the other players nearest this porter, a body keeping its label until another is 2 m nearer; among many players
the names appear as the porter comes near them. The lab command `tag all` in `puppet.ride` lifts the limit (a record
for every shown body) and `tag near` puts it back; neither path has run live. Log lines read `TAG player <id> shown`.
Tests: `nametag_test.cpp` (mutants TAGS_KEEP, TAGS_MIX, TAGS_BODY, TAGS_EVENT, TAGS_FORGET, TAGS_LIMIT, TAGS_NEAREST,
TAGS_FLAP, TAGS_FIRST), `others_test.cpp` `labelling` (OTHERS_LABEL_BODY, OTHERS_LABEL_NAME) and the fake world
(`test_others_partner.py`).

## Riding along on the partner's truck (`passenger_key`, with `partner_vehicle`)

When the partner drives a truck, standing next to it (4.5 m) and pressing **J** holds this porter on the truck's side;
J again lets go. He is also let go by himself when the partner gets out or leaves, a game event starts or the link
drops, and is set down on the ground beside the truck. It uses the game's own "follow a helper" mode of the player
mover (`passenger.h`; game_offsets.md, "Riding along"): the partner stays the only driver and nothing is saved.
While he rides, his samples carry the passenger flag and no speed: the driver's game seats his body in the cab beside
the driver, in the riding pose, on its own truck where that truck is now (held against the truck's side, the body
pushed the real truck over: live), so it neither trails behind by the link delay nor pushes.
Not riding, a porter who walks into the partner's truck is kept out of its box (the display truck has no collision
of its own). `"passenger_key": N` sets another virtual-key code, 0 turns it off (and the keep-out with it). Log lines start with `PASSENGER`. Whether J is
free in the game's default keys is not checked. Lab test: `puppet.ride passenger on HELPER [parent]` / `off` on the
mod's own lead truck. Tests: `passenger_test.cpp` (mutants FAR and STAY).

## Likes for the partner (`partner_likes`, off by default)

With `"partner_likes": true` (requires `puppet_probe`) pressing **L** (free in the game's default keys) while the partner
is connected and no game event runs sends the partner one like, at most one per 1.5 s (`likes.h`, a CARGO event of
type 9). The partner's mod gives its porter that like the game's own way, `DSLikeCommand_sReceiveLike` with reason
Other and no sender, which shows the game's like counter popup; it gives at most one a second and ten a minute whatever
arrives. These are the game's real likes: they are saved and count toward the porter's evaluation and the like trophies,
which is why the feature is off unless asked for. Log lines start with `LIKE` (`sent to the partner`, `received from the
partner`, `dropped: ...`). Tests: `likes_test.cpp` (mutants GAP and CAP); live, two copies: one L press raised the
other porter's likes by one with the counter popup.

## Pings and likes in group play (`group_pings`, off by default; built 2026-11-20, not run in a game)

The partner's pings (map pins, "The partner on the map, and pings") and likes ("Likes for the partner") for many
players. With `"group_pings": true` in a group config over the broadcast relay (`grouppings.h`):

- **B** pings where this porter stands. The ping goes to the server as a SIGNAL (`../core/CORE.md`, "Pings and
  likes"), which passes it to the players near who are shown him (`../world/README.md`, "Pings and likes"). In each of
  their games it is a HUD marker at that place for 30 s, with the kind the far players' markers use (0x98: drawn at any
  distance and pinned to the screen's edge; `hudmarkers.h`, a second set on the same hook with ids of its own), and a
  line in the info log: "Ann pinged a place 120 m away." ("here" within 5 m). His own game shows his ping on his HUD
  too. A player's newer ping replaces his older one; at most 16 are shown, each (sender, serial) once.
- **B held** (0.5 s, 2026-11-21, not run in a game) pings **where the player looks** instead: while B is down the HUD
  markers' hook reads the camera the HUD projects with, with the game's own call (`hudmarkers.h` Camera;
  `game_offsets.md`, "Where the player looks"); the ray of the camera row that points at the porter meets the plane of
  his feet (the ground under the point is not read), at most 290 m from him (the server's 300 m, less a margin), else
  290 m along the ray's heading. No camera read (the hook not on, its call not found, a camera not near the porter): the
  ping goes where he stands. A tap is still the ping where he stands, now on release; one ping a second either way.
  Log: `PING sent at X,Y,Z (aimed: camera row R, D m from the porter[, at the limit])` or `(aimed, but ...: where the
  porter stands)`; status `group_pings.aimed`. Tests: `grouppings_test.cpp` (PingPress, aim), mutants
  `GROUPPINGS_HOLD`, `_AIM_AXIS`, `_AIM_REACH`; `test_pings_group.py` `aimed` (the fake HUD's camera set by
  `mod_test_set_camera`).
- **L** gives the nearest other player shown here within 25 m a like. The server passes it only to that player, while
  he is near the sender, is shown him and is within 50 m of him; his game gives his porter the like the game's own way,
  as the partner's (`likes.h`, the like counter popup; real, saved likes), and the info log says "Ann sent you a like.".
  At most one like every 1.5 s is sent; a game gives each (sender, serial) once, at most 3 a minute from one sender and
  10 a minute in all. With nobody near: "Nobody is near enough to like." and nothing is sent.
- Both keys work only in the world, outside a game event, and not while typing a chat line. At most one signal every
  500 ms and 20 a minute leave a game, which the server holds to as well. F1 lists both keys.

**Why the relay and not the server's events (`…/coop/events`).** The relay already knows who is near whom and who is
shown whom: a ping reaches exactly the players who can see its porter, a player's choice of whom he sees (`show_others`,
the server's cap) holds for pings and likes as for bodies, a like can be held to the players next to each other by the
server's own record of where they are, nothing is stored, no policy setting is added, and it arrives within a datagram's
time instead of the next two-second read. The events table keeps one value per kind and key and hands it to every
player on the server, which would have needed a target, a sender and a place it does not have, and would have told
every player on the server where someone stands.

Log lines: `PINGS on (group play): ...`, `PING sent at X,Y,Z`, `PING from NAME at X,Y,Z (D m)`, `PING not sent: ...`,
`HUD pings: N`, `HUD markers: N pings, HUD frames F records added A kept K` (every 10 s without `player_hud`: kept
counts the records the HUD's list took), `LIKE sent to NAME`, `LIKE received from NAME`, `LIKE from NAME dropped: not in play|too many|no likes
state`, `LIKE not sent: nobody within 25 m|...`. Places are in the core's axes (x, y up, z). The fake world's status has
`group_pings` (`on`, `pings_sent`, `pings_shown`, `likes_sent`, `likes_given`, `hud`: the ping markers published).

Tests: `grouppings_test.cpp` (pings once each, one per sender, for 30 s, at most 16, their ids; the like's target; the
likes given; the line), six mutants (`GROUPPINGS_IDS`, `_LIFE`, `_DEDUPE`, `_RANGE`, `_NEAREST`, `_GATE`); the config
rule in `unit.cpp` (`CONFIG_GROUP_PINGS`); the ping notice in `notice_test.cpp`; the F1 line in `help_test.cpp`; the wire
and the relay in `core/` and `world/`; and `test_pings_group.py`: four fake-world games through the real `coop-world`:
Ann's ping in her own HUD, in the HUD and info log of the two players near her and not of the far one, her like given to
the nearest (Bob) and not to Cee, the far player's like sent to nobody; the mutant build `fake-pings-group.so` (B sends
nothing) fails it.

Not run in a game. A live run must check: that the ping's marker shows at the place (the kind is the far players'
placeholder icon), that the info-log line and the like popup show, that B and L do nothing else in the game's default
keys (both were the partner path's keys, and L is live there), and that a ping from 300 m shows at the screen's edge.
A ping where the player looks: built (above), not run in a game; a live run must check which camera row the log names
and that the marker lands where the screen's centre was. Not built: gestures. Others' bodies mirror their
porters' animation controls in broadcast mode too, so a gesture the game plays on a porter may already show on his body
here; whether it does is unknown until a live run looks, and nothing plays one on a key.
Gestures are the next section.

## Gestures (`gestures`, off by default; built 2026-11-20, not run in a game)

The game has no gesture menu outdoors (its key functions, `EDSFunction`, have none; the private room has its own four
buttons). Its in-game gestures are a player action of their own, `InGameGesture`, which the game's scripts start with a
player message (the script export `SendDSPlayerMessage`). With `"gestures": true` (requires `game_thread`,
`puppet_probe` and `partner_animation`) the keys **NumPad 1-5** send this porter one of those messages, the export's own
way, on the game thread (`gestures.h`; `game_offsets.md`, "Gestures"):

| Key | Message (name hash) | Argument | The game's request | `InGameGesture_Type` it sets |
|---|---|---|---|---|
| NumPad 1 | `0x26c38479` | 0 | 7 | 4 |
| NumPad 2 | `0x46fe4b26` | 0 | 6, variant 0 | 3 (`Temporary_Float0` 0) |
| NumPad 3 | `0x46fe4b26` | 1 | 6, variant 1 | 3 (`Temporary_Float0` 1) |
| NumPad 4 | `0x46fe4b26` | 2 | 6, variant 2 | 3 (`Temporary_Float0` 2) |
| NumPad 5 | `0x42b1876c` | 0 | 5 | not known statically |

What each one looks like is not known: the message names are not in the executable, and only a live run can name them
(the F1 page says "NumPad 1-5  Gestures" until then). Statically, request 7 holds its pose until a cancel input or 15 s,
and requests 5 and 6 also set two camera fields of the porter's (local only).

Nothing else is written: the porter plays the gesture with his own animation network, and the controls every player
already mirrors (`partner_animation`; the section on the partner's animation above) carry it: `Is_InGameGesture` (held),
`InGameGesture_Type` (stepped, never blended) and the entry's one-frame pulses `Action_Rewind` and `Action_Rewind_Long`
(kept as "rose" bits between sends, and merged across skipped samples in broadcast mode). So the partner's body and every
other player's body (within the server's animation distance) play it. A press is refused while this porter is not in
play (loading, cutscene, game event), while his controls cannot be read, or while they show him busy (riding, in the air,
down or caught, resting, in a private room, already gesturing, hit, dodging, picking up, using something, holding a gun,
drinking, playing the harmonica); and beyond one request every 2 s and ten a minute. The game's own action rules decide
the rest.

Log lines: `GESTURES on: NumPad 1-5 ...`, `GESTURES the game's gesture messages found` (or `unavailable: ...`),
`GESTURE N asked (message 0x..., argument A, request K)`, `GESTURE N refused: ...`, and the watch's
`GESTURE N played after T ms: InGameGesture_Type X, Temporary_Float0 Y` or `GESTURE N not played within 2000 ms`; and
for another player's gesture as his sample arrives (in group play), `GESTURE seen from NAME: InGameGesture_Type X (body
0x...)`. The status has `gestures` (`on`, `asked`, `refused`, `played`, `not_played`, `last_type`, `seen`).

Tests: `gestures_test.cpp` (the keys and messages, the busy porter, the pace, the watch, and a gesture through the mirror:
the frames of the gesture action's entry gathered and planned for a body, a short one between two sends, the type never
blended; another player's gesture seen once; a late observation cannot count as played), eleven mutants (`GESTURES_TABLE`,
`_BUSY`, `_GAP`, `_MINUTE`, `_UNREAD`, `_SEEN`, `_WATCH_LATE`, and the mirror's `CONTROLS_SHORT`, `_ROSE`,
`_PULSE_HELD`, `_BLEND_KINDS`); `gestures_group_test.cpp` sends gathered controls through the real broadcast clients and
relay in memory, on independent clocks: two nearby receivers get the flag, type, variant and entry once, including
when a receiving tick skips the complete gesture; a receiver at 100 m still gets presence and no animation. Three
mutants (`RELAY_BCAST_ANIMATION_FAR`, `CONTROLS_SHORT`, `CONTROLS_PULSE_HELD`) must fail it.
`make -j2 gestures-test` runs these tests and mutants (`MUTANT_JOBS=2` limits mutant builds too).
The config rule in `unit.cpp` (`CONFIG_GESTURES`); the F1 line in `help_test.cpp`; `test_gestures.py`: the
fake world's porter (the message recorded, the gesture played for 1.2 s): NumPad 1 asked and played with type 4, NumPad 2
refused while gesturing, NumPad 3 asked and played with type 3, none during a game event, nothing without the key; the
mutant build `fake-gestures-event.so` (asks during a game event) fails it.

Not run in a game. A live run must check: that each key starts the gesture action (the watch's line with its type), what
each one looks like and that it ends (by itself, or when the player moves), that nothing else changes (no camera left
moved, no game state), and that the other game's body plays it (its `Is_InGameGesture` and `InGameGesture_Type` read
back). Not in the launcher's group config until a live run has named them.

For the live check, deploy the same rebuilt mod and proxy to both copies; enable `gestures`, `game_thread`,
`puppet_probe` and `partner_animation` in both, with `relay_mode` `broadcast` and `others` on. Stand outdoors within
10 m of each other, with no vehicle, weapon or other action active. Drive the sender through its stamped `pad.script`:
`key x61 250` (NumPad 1); repeat separately for `x62` through `x65` after the porter has finished the previous gesture
and at least 2 s have passed. Read the sender's `GESTURE N asked` and watch result, and the receiver's `GESTURE seen
from NAME` line for the body's address. Read back that body's animation records: `Is_InGameGesture`,
`InGameGesture_Type` and `Temporary_Float0` should match the sender at the receiver's presence delay, and the flag must
clear on both after cancellation or completion. Record each pose's appearance and any camera change. Repeat a key
while gesturing (refused), during a cutscene (refused), and with the option off (no requests). Walk the receiver beyond
the server's animation distance (50 m by default): no new gesture animation should arrive there. A received log line
alone does not establish that the body's network played it.

## Signals of the players near in group play (`group_signals`, `group_shout`, off by default; built 2026-11-20, not run in a game)

The partner path's "is down", "caught by BTs", "calls out", shout voice and vitals on the tag ("The partner is down or
caught", "Shout, scan and vitals for the partner") for every player near. With `"group_signals": true` in a group config
over the broadcast relay (the same rule as `group_pings`: `relay_mode` broadcast, `others`, `game_thread`,
`puppet_probe`, no `peer`; `groupsignals.h`):

- **No message of its own.** Every game already publishes its porter's presence flags Down, Caught and Call (`vitals.h`:
  raised after 0.4 s of the state, a call held 1.5 s) and Rest, and the server copies presence to every player near
  who is shown him. Nothing new travels, the server is unchanged, and no rate budget is shared with pings and likes.
- **The info log**, by name, for each player near (shown here, within 300 m): "Ann is down.", "Ann is back on his
  feet.", "Bob has been caught by BTs.", "Bob got free.", "Cee is calling out.". Each player's own edges: "up" and
  "free" only close a line that was told; caught and then down is one story ("free" is not told while he is down); a
  call at most once every 8 s per player. A player first seen while down is told down; one who goes out of reach is
  forgotten without a line; one in a private room or cutscene keeps his state and is told nothing until he is shown
  again. At most 12 lines a minute for everybody (an "up" or "free" is always told); this porter's own id never.
  The lines go through the notices' queue (`notice.h`: one line every 2.5 s, at most four waiting, the oldest dropped).
- **The tags** (with `partner_tag`): each player's blood and stamina after his name, "Ann  B90 S30 heavy unsteady", a
  new text at most every 2 s per player (`signals.h` label and LabelPacer). This porter's own are published in the
  presence bytes the core has for health and stamina (92 and 93, 255 when not sent; `../core/CORE.md`): a percent in
  bits 0..6 (127 when not read) and "carrying too much" / "off balance" in bit 7 (the partner path's `Is_Loading_Over`
  and `Unbalance_Rate` reads). They are read twice a second from the porter's status component (`S = *(entity +
  0x54e0)`: blood `S+0xc0` of `S+0xc4`, stamina `S+0x110` of `S+0x104`; `game_offsets.md`, "Blood, stamina and battery:
  the real values", live 2026-11-19), move only by 5 points or more (empty and full exactly), and a state counts after
  0.6 s. A game that cannot read them sends 255 and shows nothing. Only with `group_signals`: the partner path's
  presence is unchanged.
- **`group_shout`** (needs `group_signals`): a call that starts within 80 m plays a voice line from the caller's body
  here, with the partner path's voice call (`signals.h` VoiceApi: the game's "play this body's sentence", container
  `partner_shout_voice`, 0 by default; refused for an entity that is not the body class), at most once every 4 s per
  player and 12 a minute in all, only in play.
- **The bodies' poses** were there before: a player who is down lies in the collapse, one caught by BTs is dragged,
  one resting sits (`others.h` drive, from the same flags; `partner_poses`).
- **A marker on him** (2026-11-21, not run in a game): each player near (shown, within 300 m) who is down, else caught,
  has a HUD marker at his place for as long as his presence says so, gone the tick it ends (`groupsignals.h`
  helpMarks; `hudmarkers.h` attachHelp, a third set on the HUD markers' hook, installed with `group_signals` too). Kind
  0x98 like the far players' (any distance, pinned to the screen's edge), restyled with the game's MULE "fainted" icon
  (0x95) while he is down and "restrained" (0x96) while BTs hold him (`game_offsets.md`, "Markers on a player who is down
  or caught"). Log `SIGNALS help markers: N`; the fake world's status `group_help` (id, tag 0x4844 down / 0x4843 caught,
  place). Tests: `groupsignals_test.cpp`, mutants `GROUPSIGNALS_HELP_HIDDEN`, `_HELP_STAYS`, `_HELP_LOOK`;
  `hudmarkers_test.cpp`, mutant `HUDMARKERS_HELP_LOOK`; `test_signals_group.py` `help` (down at the two near, then caught,
  then none; nothing at home or far; the mutant build `fake-signals-group.so` fails it).

Log lines: `SIGNALS on (group play): ...`, `SIGNALS gauges published: health byte H stamina byte S`, `SIGNALS from ID:
LINE`, `SIGNALS tag ID: TEXT` (each change of a player's tag text), `SHOUT voiced on the body of ID, container N`, `SHOUT of ID not voiced: not in play|no body|voice unavailable|voice
not found yet`, `SHOUT voice on (group play)`. The fake world's status has `group_signals` (`on`, `told`, `dropped`,
`watched`, `voices`, `gauges`: the two bytes published, `voiced`: the players whose call was voiced).

Tests: `groupsignals_test.cpp` (the bytes, the sender's steps and hold, the status reader, the lines and voices of the
players near, the rate limits, the tags) with thirteen mutants (`GROUPSIGNALS_NOTHING`, `_HOLD`, `_STEP`, `_RATE`,
`_RATE_LIMIT`, `_ECHO`, `_RANGE`, `_HIDDEN`, `_UNPAIRED`, `_FREE_DOWN`, `_CALL_GAP`, `_SHOUT_RANGE`, `_FORGET`); the
config rule in `unit.cpp` (`CONFIG_GROUP_SIGNALS`); and `test_signals_group.py`: four fake-world games through the real
`coop-world` (the fake porter's state and call set by `mod_test_set_vitals` and `mod_test_set_call`): Ann's gauges on
her tag in Bob's game; Ann down and up, Bob caught and free, Cee calling, each told once and in order at the two others
near, never in the player's own game, nothing at the far player's; Cee's call voiced on her body at Ann's and Bob's;
the mutant build `fake-signals-group.so` (the others' flags never looked at) fails it. A second property puts a `coop-swarm --signals`
stand-in beside one game (`../world/README.md`, "The relay"): its down, up, caught, free and call told by its name in
order, its gauges on its tag ("Sam 1001  B80 S50"), its call voiced; the live smoke test uses the same stand-in.

Not run in a game. A live run must check: the lines in the info log of the others near (a real down and a real call:
the flags are live in the partner path), the gauges on the tag following a sprint and a fall, and whether the voice
line plays from another player's body (the partner path ran the call without a fault but nobody judged what was heard;
which container holds a call-out is not known). The Odradek scan for the players near is its own option (`group_scan`,
"Odradek scans in group play" below). Not built: a marker for a player who is down.

## Blood for a downed or caught player (`group_rescue`, off by default; built 2026-11-20, not run in a game)

A player near another who is down (dead or collapsed) or caught by BTs can give him blood from his own: a transfusion,
like the game's blood bags. With `"group_rescue": true` in a group config over the broadcast relay (`rescue.h`):

- **N**, within 3 m of a player shown here whose presence says Down or Caught (the flags every porter sends,
  `vitals.h`), offers him a quarter of this porter's maximum blood. The helper needs at least half his blood, and one
  offer every 3 s leaves his game. The offer is a SIGNAL of kind BloodGive (61) naming that player; the server passes it
  only to him, while he is near the helper, shown him and within 8 m of him by the server's own record
  (`../world/README.md`, "Pings and likes").
- The helped player's game decides by its own reading, not the helper's: it gives the blood only while its porter is
  down or caught (the lasting presence flags), at most one transfusion in 10 s from anyone (never stacking: a second
  helper is refused), each (sender, serial) once and at most 3 a minute from one helper. It sets his blood with the
  game's own blood setter (`0x27400f0`, checked by its signature before the first use, on the game thread), never above
  his maximum, and its info log says "Ann gave you blood (25%).". It then answers with BloodGiven (62) naming the helper,
  the share given in the serial's high byte.
- Only that answer costs the helper: his game takes the same share of his maximum with the same setter, never leaving
  him below a quarter, and his info log says "You gave Bob blood (25%).". An answer that matches no offer of his in the
  last 15 s costs nothing, so nobody can drain a player's blood by sending answers. With nobody down or caught within
  3 m: "Nobody near you is down or caught." and nothing is sent.
- The key works only in the world, outside a game event, and not while typing a chat line; signals share the rate of
  pings and likes (one every 500 ms, 20 a minute) at both ends. F1 lists the key.

**Helping the BT struggle** is a separate opt-in `group_pull_free` (below). It adds bounded native progress;
instant escape and a direct terminal escape call remain unverified.

**What blood does for a downed porter is unknown.** A dead porter's death state runs on whatever his blood reads; a
porter knocked out by MULEs or held by BTs may keep the blood and get up with it, or the game may set it again. The live
check below finds out.

Log lines: `RESCUE on (group play): ...`, `RESCUE blood setter found` / `RESCUE unavailable: WHY`, `RESCUE blood offered
to NAME`, `RESCUE not offered: nobody down or caught within 3 m|at most one every 3 s|this porter has less than half his
blood|...`, `RESCUE blood from NAME: P% (V -> W of M)`, `RESCUE blood from NAME refused: this porter is neither down nor
caught|one transfusion every 10 s|a repeat|at most 3 a minute from one player|blood full`, `RESCUE blood from NAME
dropped: not in play|blood unavailable|...`, `RESCUE blood given to NAME (P%), this porter's blood V -> W of M`,
`RESCUE answer from NAME ignored: nothing asked`. The fake world's status has `group_rescue` (`on`, `asked`, `given`,
`received`, `refused`).

Tests: `rescue_test.cpp` (the key's target, the helper's offers and the answers that cost him, the helped player's
gate, both gauges, the answer's serial, the lines), eight mutants (`RESCUE_STATE`, `_RANGE`, `_ANSWER_ANY`, `_DEDUPE`,
`_SELF_STATE`, `_STACK`, `_CAP`, `_FLOOR`); the config rule in `unit.cpp` (`CONFIG_GROUP_RESCUE`); the F1 line in
`help_test.cpp`; the wire in
`core/tests/broadcast.cpp` and the server's reach in `world/broadcast_test.cpp` (`RELAY_RESCUE_REACH`); and
`test_rescue_group.py`: four fake-world games through the real `coop-world`: Bob down with a quarter of his blood is
given a quarter by Ann (both info logs), Ann pays a quarter, Cee's offer a second later is refused by Bob's game and
costs him nothing, the far player's N sends nothing; the mutant build `fake-rescue-group.so` (the helper pays nothing)
fails it.

Not run in a game; the launcher does not turn it on. A live run must check: that N does nothing else in the game's
default keys; that the setter raises a caught porter's blood (read back from `S+0xc0`) without disturbing the drag;
what a transfusion does for a porter who is down (his blood read during and after the death or knock-out, and whether
he gets up sooner); and that the helper's blood falls by the share.

## Odradek scans in group play (`group_scan`, off by default)

With `"group_scan": true` in a group config (it needs the same as `group_pings`: `relay_mode` broadcast, `others`,
`game_thread`, `puppet_probe`, no `peer`), this porter's Odradek scan goes to the players near him, and theirs come to
him (`groupscan.h`; `game_offsets.md`, "Odradek scan"; the wire: `../core/broadcast.h`, a SIGNAL of kind 69 with its
marks; the server: `../world/README.md`, "Pings and likes"). The launcher does not write the key yet.

- **Sending.** The mod reads the porter's scan counter (read-only, ten times a second; the same counter as
  `partner_scan`). When it goes up (never the first value seen, nor after an unreadable or lower one), it waits 3 s for
  the scan's wave to spread, then reads what the scan found: the BTs it revealed (the porter's Odradek reaction points
  the pulse reached, each an actor of the gazer unit, sent by its locator UUID, which is the same in every game) and the
  cargo lying in the world within the scanner's range (the range the game wrote at the pulse, 100 m when unreadable;
  which cargo the game itself marked is not read). At most 32 marks, BTs first, each kind nearest first, none beyond the
  range and 50 m; at most one scan every 4 s, under the relay's signal rate (one every 500 ms, 20 a minute, pings and
  likes included). The place sent is where the porter stood when the pulse fired.
- **Receiving.** A scan from a player near who is shown here is told once in the info log: "Ann scanned: 2 BTs, 5
  cargo near you." (within the scan's range and 60 m), "Ann scanned 240 m away: 1 BT.", "Ann scanned: nothing found.";
  its marks go on the HUD for 20 s with the pings (one scan per sender, his newer replacing his older, at most four
  senders), a BT at the place of the same BT in this game when it is loaded (found by its UUID), else where the
  sender's game had it; cargo where it lay in his game. The game's own reveal (the BT drawn, terrain colours) is not
  done: statically it is two calls whose arguments are only partly read, and the live experiment that would settle it
  is written in `game_offsets.md` ("Showing a scan from code").

Log lines: `SCAN on (group play): ...`, `SCAN sent: B BTs, C cargo, range R m, pulse N`, `SCAN not sent: offline|(the
signals' rate ...)`, `SCAN from NAME at X,Y,Z: B BTs, C cargo, range R m (D m away)` (the core's axes, y up), `HUD scan
marks: N`. The status has `group_scan` (`on`, `sent`, `told`, `shown`, `hud_marks`, `last_sent`: `bts`, `cargo`,
`range`); the marks themselves are in `group_pings.hud`.

Tests: `groupscan_test.cpp` (when a scan is read and sent, the marks chosen, the others' scans shown and told, the line,
and the readers over a sparse fake memory: the reaction points of one pulse, the range, the gazer unit's actors), 13
mutants (`GROUPSCAN_OWNER`, `_STALE`, `_LEARN`, `_SETTLE`, `_GAP`, `_REACH`, `_TWICE`, `_ORDER`, `_LIFE`, `_OWN`,
`_DEDUPE`, `_LOCAL`, `_NEAR`); the config rule in `unit.cpp` (`CONFIG_GROUP_SCAN`); the wire and the client in
`../core/tests/broadcast.cpp` (`BCAST_WIRE_SCAN`, `BCAST_CLIENT_SCAN_APART`); the relay in `../world/broadcast_test.cpp`
(`RELAY_SCAN_LIKE`); and `test_scan_group.py`: four fake-world games through the real `coop-world` (the fake porter's
scan given through `mod_test_scan`): Ann's scan sent once with the BT beyond her range left out, told and shown on the
HUD of the two players near her at the places her game had them, nothing at the far player's or on her own HUD; the
mutant build `fake-scan-group.so` (her scan read, never sent) fails it.

Not run in a game. A live run (two copies, `group_scan` on both, a BT area in timefall, Episode 3 save) must check, in
the scanner's log: `SCAN sent` after each scan with a BT count matching the BTs the game showed (and 0 BTs outside BT
areas), the range the game wrote (`range R m`; 100 means it was not read); in the other copy's log `SCAN from`, the info
log's line, and HUD marks where the BTs float in that copy (`HUD scan marks: N`; read the marks from `group_pings.hud`
and compare with the BTs' places from the actor manager). Unknown: whether `+0x2d` of a reaction point stays set for
the whole wave (the mod reads 3 s after the pulse), how long the game's own marks last, and how many cargo records lie
within a scan's range in a busy area (32 marks at most go).

## Deliveries made together in group play (`group_together`, off by default; the server's rule `together`; built 2026-11-21, not run in a game)

When a porter completes an order while other players are near him, they are credited (`together.h`;
`../world/README.md`, "Deliveries made together"):

- **What counts.** A standard order (a delivery or a collection, premium or not) this porter completes in his own game:
  seen under way at one look (once a second) and completed at the next (`game_offsets.md`, "Deliveries made together").
  Never a main or sub order (the story), an order the mod itself completed by request for a party (`group_orders`: the
  member who handed it in is the porter), one already completed when the game loaded, or one completed with nobody near.
- **Who was near.** The other players shown here (the broadcast relay) within 30 m of this porter at some time in the
  last minute: beside him at the terminal, or riding with him on the way. At most 16.
- **Said to the server** with the notice token: the order, its number (the resource's `+0x40`), its cases (the order's
  unit rows seen while it was under way), whether it is premium (the record's `+0x30` bit 9), where he stood (game
  axes) and the helpers' relay ids. The server credits only those its own record of the relay's places puts near, once
  per delivery, and gives each the likes in his like history (type `together`).
- **Told.** Each game reads its own credits every 5 s and tells each once in the info log: "Delivered together with
  Ann: order no. 414, 3 cases. 3 likes." (with the others credited for it after her name). On the first read only those
  of the last five minutes (older ones are in the like history already). The porter is told who was credited:
  "Delivered together with Bob and Cee: they are credited."
- **Nothing in the game is written.** No order record, order stat or save of the helper is changed and no order is made
  for him: the likes reach his game through its own like history, which the game reads once a sign-in, about a minute
  after it (`game_offsets.md`, "Sign-in and the online protocol"). Whether the game counts or shows an entry of that
  history whose object is not one of its world's objects is unknown until a live run.

Log lines: `TOGETHER on (group play): ...`, `TOGETHER order ID (no. N) completed here: C cases[, premium], K near:
said` (or `nobody near: not said`, `by the mod's request for a party: not said`), `TOGETHER the server credited N near,
refused M`, `TOGETHER the server refused a delivery: status S (...)`, `TOGETHER credited: delivered with NAME, order ID,
C cases, L likes`, `TOGETHER the server's rule together is off: ...`. The fake world's status has `group_together`
(`on`, `said`, `credited`: helpers the server credited for this porter, `heard`: credits told here, `near`: players
near in the last minute).

Tests: `together_test.cpp` (who is near and for how long, which completions are said, the record reader, credits told
once and fresh, the lines, the server's answers) with eight mutants (`GROUPTOGETHER_RANGE`, `_WINDOW`, `_STORY`,
`_PRIMED`, `_SKIP`, `_ALONE`, `_STALE`, `_TWICE`); the config rule in `unit.cpp` (`CONFIG_GROUP_TOGETHER`); the server in
`../world/together_test.cpp`; and `test_together_group.py`: four fake-world games through the real `coop-world` (the
fake porter's order set by `mod_test_set_order`): Ann completes order no. 414 with Bob and Cee near and Dee 3 km away;
Bob and Cee told once by name, Ann told who was credited, Dee nothing, Bob's like history on the server holds Ann's
three likes of type `together`; Dee's own delivery with nobody near is not said. The mutant build
`fake-together-group.so` (a delivery never said) fails it.

Not run in a game. A live run must check: that a hand-in at a terminal reads as described (state 16 or result 4 at the
look after it was under way), the number and premium bit while it is under way, the info-log lines at the helpers, and
what the helper's game does with the like-history entry after his next sign-in (shown, counted, ignored). Not built: a
grade (not found statically), a helper's own order stats (never faked), and crediting a party member far away.

## The player list in group play (`group_roster`, off by default; built 2026-11-21, not run in a game)

The co-op standard's player list and spectating, as far as this game allows (`roster.h`). With `"group_roster": true`
in a group config over the broadcast relay (the rule of `group_pings`: `relay_mode` broadcast, `others`, `game_thread`,
`puppet_probe`, no `peer`):

- **Hold O** (not the standard's Tab: the game binds Tab to its cuff links, and the mod cannot keep a key from the
  game; O is free in the recorded default bindings, `game_offsets.md` "Keys"). While the porter is in the world and no
  game event runs, the game's common telop (the caption F1's page uses, `help.h`) shows "Players: N · ping P ms" (P:
  this game's round trip to the server) and at most 32 players, eight rows per page, then "and N more":
  `   Bob  320 m NE  riding`. Near players come first, nearest first (the relay's players near, `others.h` and
  `crowd.h`); then the far ones from the server's map list (`mapicons.h`, needs `online_server`, `strand_token` and
  the server's rule `map` on; independent of `player_map`), nearest first, those in another area of the map as
  "another region", those without a place last.
  This porter is never listed, and a near player's map entry is left out. States, the first that applies: loading (his
  presence does not arrive), in private room, down, caught by BTs, riding. A player straight above or below shows only
  his distance; within 5 m, "here". Names are cut to 16 characters. **PgUp/PgDn** change the page, wrapping;
  picking a player also opens his page. The caption stays short at 720p; its actual readability still needs a live check.
- **Watch: ] and [** (while O is held) pick the next or previous player with a known place in this region, wrapping.
  His row gets "> ", a line under the list says where he is ("Watching Bob: 320 m north-east"), his name tag reads
  ">> Bob <<" (with `partner_tag`), and a marker stands at his place, independently of `player_hud` and `group_pings`
  (the pings' set and look, `hudmarkers.h`). **Esc** stops watching (the game opens its pause menu too; whether the
  mod sees the menu as a game event and hides the list is a live check); letting go of O, a game event, or the player
  leaving or losing his place stops it as well.
- **The camera stays with the porter.** The game's camera exports only turn the porter's own camera (heading, pitch, a
  world position to keep in view); nothing makes it follow another body (`game_offsets.md`, "Watching another
  player", with the live experiment for a camera turn).
- **Drawing.** A key's change is drawn within 0.5 s; distances and the ping alone at most every 2 s, each draw the
  caption shown anew (its earlier text hidden first). F1 takes priority while held; the roster and its watch return
  closed, and O shows a fresh list when F1 is released. Chat typing and common dialogues also hide the roster.
  Lab: `puppet.roster` takes `at PIVOT X Y STAMP` to place the list (1920 x 1080 coordinates,
  default 0, 140, 120), as `puppet.help` does for F1.
- **Ping per player is not shown**: the relay carries no player's round trip. The title's ping is this game's to the
  server; a per-player value needs the server to report each player's round trip (a later change of the relay).
  Far players' state is unknown: `/coop/map` carries position and area only. A loading player without a position may
  disappear from both sources; this is a presence list, not a complete account list. Server map policy and visibility
  choices remain enforced, and linked servers' far players are not included.

Log lines: `ROSTER on (group play): hold O for the players, [ and ] watch one` (or `ROSTER off: O is another key of
this game's config`), `ROSTER shown: N players`, `ROSTER watching ID (NAME)`, `ROSTER nobody to watch: ...`, `ROSTER
watch off: Esc|released|a game event or menu|the player is gone|his place is not known here|closed`, `ROSTER hidden`,
`ROSTER at P X Y`, `ROSTER unavailable: ...`. The status has `group_roster` (`on`, `shown`, `watching`, `rows`, `left`,
`page` (zero based), `opens`, `draws`, `picks`, `stops`, `title` and `body` as lines, `mark`: the watched player's HUD mark, and in the fake
world `telop_up`).

Tests: `roster_test.cpp` (the rows' order, self and a near player's map entry left out, areas, states, the limit, the
words, picking, the list's ticks: shown while held and allowed, the redraw pace, Esc, release, a game event, a player
gone, the HUD not ready, eight-row pages and page keys) with eighteen mutants (`ROSTER_LOADING`, `_STATE_ORDER`,
`_SELF`, `_TWICE`, `_AREA`, `_ORDER`,
`_LIMIT`, `_DIRECTION`, `_PICK_PLACE`, `_EVENT`, `_RELEASE`, `_HIDE`, `_ESC`, `_GONE`, `_REFRESH`,
`_PAGE_LIMIT`, `_PAGE_KEYS`, `_PICK_PAGE`); the config rule in
`unit.cpp` (`CONFIG_GROUP_ROSTER`); and `test_roster_group.py`: four fake-world games through the real `coop-world`
(relay and map list). Ann holds O (a pad script): her list has Bob (30 m east, down), Cee (40 m north) and Dee (only on
the map, 2970 m above: "3.0 km"), never herself; ] watches Bob (his row, the watch line, ">> Bob <<" on his tag, the HUD
mark at his place without `player_hud` or `group_pings`), ] again Cee, [ returns to Bob, Esc stops it,
then a new watch stops on release; nobody else's list opens and Dee has the option off. Far players appear without
`player_map`. A second pad script checks F1 priority and return to O. The mutant build
`fake-roster-group.so` (the list never given the players near) must fail it. The server-backed test and its mutant
have not been run for this change; the pure tests and their eighteen mutants are game-free checks.

Not run in a game. A live run must check: that the eight-row pages (up to 32 players) stay readable at 1280 x 720
(and where to place them), that showing it anew every 2 s does not flicker or stack, that O, [ and ], PgUp/PgDn reach
the mod and nothing in the game, that F1 cleanly takes and releases the caption, the watched player's marker on the
HUD, and which way north is on the map (the rows take +x east and +z of the core's axes as north).

Operator steps (disposable copies, enforced networking, matching rebuilt proxy and mod, fresh isolation/module/network
probes before launch, `virtual_pad` enabled for the lab script):

1. Enable `group_roster` in a broadcast group config. Keep `player_map`, `player_hud` and `group_pings` off for the
   first check, with a valid `online_server` and `strand_token`; the server needs its `map` rule on. Place one other
   player 30 m east, a second 40 m north, and a third beyond the relay range. Have the first report down, caught,
   riding, private room and loading in separate phases. Read `group_roster.rows` and its text via `mod_status`.
2. At 1280x720, drive `pad.script` for this process stamp: `key O 2000`, `key O+xDD 1000`, `key O 1000`,
   `key O+xDD 1000`, `key O 1000`, `key O+xDB 1000`, `key O 1000`, `key O+ESC 1000`, `key O 1000`, `wait 1000`.
   Read `shown`, `watching`, `body`, `picks`, `stops`, the published `group_pings.hud` board and name tags. Check
   direction/distance against process poses; release must remove both caption and marker. Capture the caption to
   inspect clipping, wrapping and redraw flicker. The porter's camera must stay unchanged.
3. Repeat with 32 listed players. While holding O, send `key O+x22 1000` (PgDn), release back to `key O 1000`,
   repeat through all four pages, then `key O+x21 1000` (PgUp). Inspect each eight-row page. Hold O+F1, then O alone:
   the help page must take priority and return a fresh roster. Test a game event while watching; the marker and
   caption must disappear. Finally repeat with the server's `map` rule off: far rows must be absent.
## Carrying another player in group play (`group_carry`, off by default; built 2026-11-21, not run in a game)

A player who is down or caught by BTs can be carried by another. With `"group_carry": true` in a group config over the
broadcast relay (the same rule as `group_pings`: `relay_mode` broadcast, `others`, `game_thread`, `puppet_probe`, no
`peer`; `carryplayer.h`):

- **The key** is H (the hand-over key of "Handing cargo over"). Pressed within 3 m of a player shown here whose presence
  says Down or Caught (`vitals.h`, the flags every game already sends), on foot, in play, not down himself, it asks to
  carry the nearest such player. Pressed again while carrying, it sets him down; pressed by the carried player, he gets
  down. With nobody down near: "Nobody near you is down or caught."
- **Both games agree** through the relay's SIGNAL (kinds 73..76, `../core/CORE.md` "Pings and likes"): Ask (73) from the
  carrier, Accept (74) from the carried player's game, End (75) from either side (its serial's high byte says why: got
  down, set down, lost, not down, busy, game event, gone, no answer), Hold (76) from the carrier every 8 s. The carried
  game accepts only while its own porter is down or caught by its own reading, in play, on foot, not riding along and
  with the hold available; anything else is answered with an End (not down, busy). An ask with no answer is over after
  5 s; an accept that comes late or for another ask is answered with an End, so nobody stays held at a back nobody
  carries. Each End is sent twice, 1 s apart. Either side ends it by itself when the other is not shown for 3 s or a game
  event starts here; a carried player who hears no Hold for 20 s gets down, and one who hears a Hold for a carry he is
  not in answers End (a lost End heals within 8 s). Sends share the client's rate with pings and likes (one every
  500 ms, 20 a minute); what the rate holds back waits in a small outbox (8, dropped after 5 s).
- **The carried player's game** holds his porter at the carrier's back with the passenger code's hold at a place
  (`passenger.h` Api `hold`/`move`, the game's player-mover "follow" mode, `game_offsets.md` "Riding along"): 0.35 m behind
  the carrier and 0.25 m up, facing as he does (`carryplayer::backPlace`, from where the carrier's body is drawn here,
  `double.h` fromState), moved every tick and every frame. Let go (`release`) where he hangs when it ends. His own
  presence then says he is at the carrier's back, so every other game draws him there.
- **The carrier's game** draws the carried player's body at its own porter's back (`carryplayer::backState`, from this
  porter's own state, so it does not lag a round trip), in the pose his presence says (down: the collapse, caught: the
  drag). Attaching that body to the porter's body-bag helper is the live experiment below.
- **The info log**, by name: "You are carrying Ann.", "Bob is carrying you. Press H to get down.", "You set Ann down.",
  "Ann set you down.", "You got down.", "Bob got down.", "Ann is not down.", "Ann cannot be carried now.", "Ann did not
  answer.", "You are no longer carrying Ann.", "Bob is no longer carrying you.", "You cannot carry anyone now."

Log lines: `CARRY on (group play): ...`, `CARRY asked to carry ID (carry N)`, `CARRY carried by ID`, `CARRY carrying ID`,
`CARRY held at the back of ID at X,Y,Z`, `CARRY let go at X,Y,Z`, `CARRY hold refused by the game: getting down`, `CARRY the
carrier is not drawn here: getting down`, `CARRY the game no longer holds this porter: getting down` (its moves refused
ten ticks running), `CARRY ended (WHY) with ID as ROLE`, `CARRY ended by ID (WHY) as ROLE`, `CARRY sent
kind K to ID serial S` (not the holds), `CARRY told: LINE`, `CARRY hold ready` / `CARRY hold unavailable: ...`. The status
has `group_carry` (`on`, `role`, `other`, `asked`, `carried`, `been_carried`, `ended`, `refused`, `dropped`, `sends_held`,
`told`, `held`, `moves`, `body_placed`, `held_at`: where this porter is held, game axes; `body_at`: where the carried body is
drawn, State axes).

Tests: `carryplayer_test.cpp` (whom the key asks, both games' links on a lossless and a lossy wire, every way a carry
ends, the outbox, the place at the back in both axes, the lines) with seventeen mutants (`CARRY_KEY_ROUTE`, `CARRY_KEY_GREEDY`, `CARRY_STATE`, `_RANGE`, `_BACK`,
`_END_ONCE`, `_BUSY`, `_SELF_STATE`, `_ACCEPT_ANY`, `_LATE_ACCEPT`, `_END_ANY`, `_STALE_HOLD`, `_GONE`, `_EVENT`,
`_HEARTBEAT`, `_HOLD_LOST`, `_OUTBOX`); the config rule in `unit.cpp` (`CONFIG_GROUP_CARRY`); the wire's kinds in
`../core/tests/broadcast.cpp`, the relay's reach in `../world/broadcast_test.cpp` (`RELAY_CARRY_REACH`); and
`test_carry_group.py`: three fake-world games through the real `coop-world`: Bob down 1 m from Ann, Ann's H holds Bob at
her back in his game (`held_at` 0.35 m behind, 0.25 m up) and draws his body there in hers (`body_at`), Bob's H gets him
down, Ann carries him again and sets him down, every line told once in the right game, Cee 6 m away asks nobody; the
mutant build `fake-carry-group.so` (no carry message answered) fails it.

**H shared with the hand-over.** With `group_handover` also on and its `handover_key` left at H, each press is read once,
before either feature's tick, and given to exactly one of them (`carryplayer::keyOwner`, mod.cpp `routeHandKey`): to
carrying while a carry goes on here (asking, carrying or carried: H again ends it) or while a player shown within 3 m is
down or caught; to the hand-over otherwise (it then offers or takes cargo as before, and carrying says nothing). Log line
`KEY H to carry` / `KEY H to hand-over`; status `group_carry.key_to_carry` and `key_to_handover`. With another
`handover_key` the two keys are separate and each feature reads its own. Tests: `carryplayer_test.cpp` (mutants
`CARRY_KEY_ROUTE`: the hand-over takes every press; `CARRY_KEY_GREEDY`: carrying takes every press) and the `route`
property of `test_carry_group.py` (both features on, Ann holding a crate: Bob down 1 m away, her H carries him and offers
nothing, her next H sets him down; Bob up, her H offers him the crate and asks nobody to be carried), which the mutant
build `fake-carry-route.so` fails.

Not run in a game. The launcher does not write the key.

The live check (two copies, group play with `group_carry`, both porters on foot a few metres apart):
1. Make B down (a long fall) or caught (a BT area); read B's presence flags in A's log (`SIGNALS`, with `group_signals`) or
   `vitalsFlags`. A walks within 3 m and presses H. Expect in A's log `CARRY carrying B`, in B's `CARRY held at the back
   of A at X,Y,Z`.
2. Read B's porter from the process every second while A walks 30 m and turns: its position against A's (0.35 m behind,
   0.25 m up along A's facing), its mover's state byte (`porter+0xb0` then `+0x720`: 2 held) and place flag (`+0x7b8`: 1).
   The main unknown: whether the game's dead, collapsed or dragged state lets the mover hold him at all (HumanoidDeadState
   may own the mover; the BTs' drag may fight the hold), and whether "down" puts B's game into its own death sequence (a game
   event here: the carry ends at once with "game event").
3. In A's game read B's drawn body: at A's back, in which pose; judge it on screen.
4. B presses H: `CARRY let go`, mover state back to 0 (through 3), B lands on the ground; A told "B got down.". Carry
   again; A presses H: B let go and told "A set you down.". Carry again and start a cutscene at A: B let go.
5. Tune `BackBehind`/`BackUp` from what step 2 and 3 show.

## Shout, scan and vitals for the partner (`partner_shout`, `partner_scan`, `partner_vitals`, off by default)

Three small things that make the partner feel alive from a distance (`signals.h`; `game_offsets.md`, "Shout, scan and
vitals for the partner"). Each key requires `puppet_probe`, covers both directions (what this porter does is sent,
what the partner does is shown), and should be set by both players. Run live with one copy and the stand-in
partner (2026-11-15): the scan counter, the call-out, the tag, the scan notice, one scan and one shout sent, and the
voice and pulse calls without a fault; what the voice lines sound like and whether the pulse shows has not been
judged, and two real copies have not been run.

- `"partner_shout": true`: when this porter calls out (the game's shout key), the partner gets one event (CARGO type
  19, delivered exactly once; at most one a second), and his game asks the partner body for a voice line from its
  head with the game's own function for that body class (`0x273bb10`), sentence container `partner_shout_voice`
  (0..15, default 0). Which container suits a shout is not known: `puppet.ride` `voice N` plays container N alone.
  The shout pose itself comes with the mirrored animation controls. Log: `SHOUT sent to the partner`, `SHOUT voice
  asked on the partner body, container N`.
- `"partner_scan": "notice"`: this porter's Odradek scan (his scan counter going up, read-only) is one event of the
  same type; the partner reads "<name> scanned the area." in the info log (with `notices`), at most once every 20 s.
  `"pulse"` also writes the game's scanner pulse variables at the partner body (an experiment: it may draw nothing);
  `puppet.ride` `pulse` tries that alone. Log: `SCAN counter read`, `SCAN sent to the partner`, `SCAN the partner
  scanned`, `SCAN pulse variables written, slot N`.
- `"partner_vitals": true` (with `partner_tag`): the porter's blood and stamina (percent, in steps of 5) and whether he
  is overloaded or off balance go to the partner as three bytes (CARGO type 21) on every connection and then only
  when what would be shown changes, never more often than every 2 s; the name tag reads `Name  B90 S60 heavy
  unsteady`, its text changing at most every 2 s. The first status pair is taken for blood and the second for
  stamina: live, the second fell steadily in a sprint and a 12 m drop took the first from 1.00 to 0.82
  (`game_offsets.md`); `puppet.ride` `vitals` logs this porter's raw readings (`SIGNAL test: ...`).

A receiver shows at most one shout and one scan every 1.5 s and twenty of each a minute, whatever arrives. The stand-in
partner can play the other side: `--shout-every S`, `--scan-every S`, `--vitals BLOOD STAMINA BITS`. Tests:
`signals_test.cpp` (mutants KIND, SHOUT_HELD, SCAN_LEARN, SCAN_GAP, RECEIVE_GAP, SCAN_OWNER, VITALS_RANGE, INFO_OWNER,
INFO_RANGE, STATE_HOLD, STEP, VITALS_CHANGED, VITALS_GAP, LABEL_GAP) and the scan notice in `notice_test.cpp` (SCAN_GAP).

## Many bodies (lab command `crowd N`)

`crowd <0..200>` in `puppet.double` makes that many more bodies beside the partner's own body (rings of 6, 12, 18 ...,
2 m apart, at his height, or around this porter while no partner is shown), each with its own `OwnBody` and `Double`
and the partner's animation sample; `crowd 0` removes them. The game is asked for one new body every 300 ms. Every 5 s
the log says `CROWD wanted N made M driving D given up G tick avg .. us worst .. us`. It is an experiment for the
question "how many Sams does one game hold" (STATUS.md, "Many Sams in one game"); nothing of it is on the wire.

Since the others were added (next section) the crowd's bodies are the same `Body` and `Bodies` classes the other
players use (`others.h`); only where they stand and what animates them is the crowd's own. Two things differ from the
code that ran live on 2026-11-16 and have not run live: after a load the bodies are made again one every 300 ms
instead of all in one tick, and a crowd with nowhere to stand (no partner shown and no readable porter) waits hidden.

## Other players (`others`, off by default; first live run 2026-11-16)

The transport is the relay of the players' own server (`core/relay.h`, `world/README.md` "The relay"). Config:
`"relay": "ADDRESS:PORT"` (numeric IPv4, on loopback, at the partner's address or at the listed `server`; "Group
play" above), `"relay_key"` (the group's key,
letters, digits, `-` and `_`) and `"player_id"` (this player's number on the relay, not 0); they require `others`.
The mod opens a second UDP socket connected to that address, reports this porter's position (none while loading or
in a cutscene), and feeds who is near and their datagrams to the sessions below. The log says `RELAY online`,
`RELAY offline: everybody near has left`, and every 10 s `RELAY online near N in .. out .. accepted .. refused ..`.
That is the relay's pairs mode (`"relay_mode": "pairs"`, the default); the broadcast mode is the next section but one.


Besides the one partner the mod can hold up to `"others": N` more remote players (0..32, default 0; requires
`puppet_probe`), **presence only**. Each one has

- a 64-bit id, given by whatever carries the datagrams;
- a presence-core session of its own (`core/CORE.md`, "Several peers"): handshake, clock mapping, the interpolated
  pose with speed and flags, the adaptive presentation delay, and the animation samples (kind 10) when they arrive;
- the name it sends (its `nickname`, as the core's name events), kept with the session and logged; with
  `partner_tag` it is drawn over that player's body (the section on the partner's name, above);
- a body of its own, made like the partner's own body (`OwnBody`) and driven every game-thread tick by its own
  `Double` to that player's pose with that player's animation sample.

A body is hidden (asleep and invisible where it stands, still the mod's) while its player is not connected, is stale
(the core's rule: no pose for 1.5 s), is in a private room or cutscene, or while this game is in a game event or
loading. Hiding a made body does not hide what it brings with it: its Odradek arm and harmonica stayed shown and awake
in the air (live 2026-11-18, a tester's report), so they are hidden and put to sleep with it and put back when it shows
(`OwnParts`, `double.h`; the partner's own body too). It is removed when the player leaves. After a load every body is made again in the new world, one every
300 ms. A player who is down lies in the collapse pose, one caught by BTs in the drag pose, and a rider sits in the
riding pose without a vehicle (as the partner does without `partner_vehicle`).

Nothing that changes the world exists for others: no cargo put down or picked up, structures, enemies, orders,
story, time or rain, vehicles or carts, no map pin and no notices. The one exception, opt-in and in broadcast mode
only, is a catcher fight one game owns and others visit ("Fights with visitors", below). What is only shown can be turned on: the gear each
player wears and the cases each player carries (`others_gear`, `others_carry`, the next section). Otherwise what this
porter sends them is his pose, his name and his animation controls (not what he holds, his wheels or his carts). The
partner path is not touched by any of it: with `others` at 0, or with no relay configured, no session exists and
nothing is sent.

### The broadcast mode (`relay_mode`; live once, 2026-11-16)

With `"relay_mode": "broadcast"` the same players reach each other through the server's broadcast mode (envelope
version 2: `core/broadcast.h` and `core/broadcast_client.h`; the server's side is `world/relay.h`). The mod then runs no session
per player: `Crowd` (`crowd.h`) holds one `ds::broadcast::Client`, which publishes this porter's pose and animation
controls once a tick to the server, and the server copies every update to each player near (every update within its
full distance, fewer beyond it, animation only within its animation distance), several players' updates to one
datagram, on the server's clock. What a player only shows of himself is state the server keeps, one blob per kind:
the name, the worn set, the carry summary and the carried cases' places, each blob one complete output of the same
senders the pairs mode uses (`nametag.h`, `gear.h` WornSender, `carry_visual.h` Sender, `carry_place.h` Sender), its
events written as the core's CARGO fields (`crowd.h` has the layout). The server hands it to a player who comes
near, to everybody near when it changes, and again to one who sees he missed a version.

`Crowd` and `Others` are both `others::Players`, so bodies, poses, name labels, gear and cases are the same code in
both modes. What is the same: the most players (`others`), who is taken when that many are near and who waits, the
accepted kinds (the name always, gear with `others_gear`, carried cases and places with `others_carry`; blobs of a kind
that is off are dropped and counted in `dropped_events`), what this porter sends (nothing of gear or cases without the
setting; the controls only), a blob shown only on its own player's body, a hidden body for a player who is stale, in a
private room or cutscene, or while this game is in a game event or loading. What differs:

- a player is connected while his presence arrives (a sample taken within the last 3 s; standing still he is sent
  twice a second) instead of while a core session is up; there is no handshake and no pair session number;
- what a player carried is forgotten when he goes quiet and taken again from the server's copy when he is heard again
  (nothing is resent: the server holds it); worn gear and the name stay;
- a blob is taken only whole: every event of its kind's type, and the kind's receiver completing its set exactly
  at the last event; anything else is refused and counted as malformed;
- the game's datagrams to the server do not grow with the players near it (pairs: a session's worth for each);
- every other check of a session's presence (the core's decoder for every value, order, freshness, impossible motion,
  one teleport in five seconds) is made per source by the client, and the source of every update is the server's own
  record of who sent it.

The server shows a player at most a number of the players near him (its `near_cap`, 32 on a friends server and 16 on
a public one; `world/README.md`, "How many players one player sees"): his friends first, then the nearest, kept while
they stay about as near. Those are the players his roster has, and nothing of the others near reaches the game, so the
mod's own `others` (at most 32) chooses among what the server sends. `"show_others": "friends"` or `"nobody"` asks the
server for fewer (the launcher's choice on the server comes first). Built and tested without a game (2026-11-17).

Players of a linked server (`world/README.md`, "Presence across linked servers") arrive as ordinary broadcast
players and need nothing here: the server gives each an id of its own, keeps his build, and puts his home server
into his name state (`Bea · north`, at most 24 characters), so his label shows it. Built and tested without a game
(2026-11-17), with `coop-swarm` stand-ins on two linked servers; no game has seen one. Their pings and likes (when
both servers' link says `--link-signals yes`) and the world events of their server (`--link-events-*`) arrive the same
way, through the relay and `…/coop/events`, and need no setting in `mod.json` either (`../world/README.md`, "Pings and
likes across a link" and "World events across a link"; built without a game, 2026-11-21).

The log says `OTHERS ready (broadcast)`, `RELAY online (broadcast)`, `RELAY refused this player: the server wants
another build`, and every 10 s `RELAY broadcast online near N taken N in .. (.. bytes) out .. (.. bytes) frames ..
accepted .. refused .. unknown .. malformed .. fetches .. clock offset .. ms rtt .. ms` (and `near with another
build N` when the server sees players of another build where this porter is). `mod_status` `"others"` has `"mode"`.
In the fake world the test is the relay socket: `mod_test_relay_drain` gives the client's next datagram for the
server, `mod_test_relay_deliver` hands it one from the server.

Tests: `crowd_test.cpp` (three Crowds and a bare client through the real server, `world/relay.cpp`, in memory, each on
a clock of its own: blobs, names, gear and cases with and without the settings, the cap, a player who goes quiet and
comes back, pulses, whole sets) with 13 mutants (CROWD_BLOB_LENGTH, _TYPE, _RANGE, _WHOLE, _EVENTS_OFF, _SEND_OFF,
_MIX, _CAP, _LEFT, _CARRY_LOST, _CARRY_BACK, _ROSE, _GATED); `test_others_broadcast.py` (three copies of the fake
world in group configs, each with a UDP socket to the real `coop-world`, and three `coop-swarm --mode broadcast`
stand-ins: bodies made and shown, the names over them, the stand-ins' too, gear and cases with the settings and none
without, a player leaving and coming back, the stand-ins leaving, this game's traffic) and its mutant
`fake-relay-mode.so` (the setting ignored); `unit.cpp` for the config keys with the mutants CONFIG_RELAY_MODE and
CONFIG_SHOW_OTHERS (`show_others`: its three values, four that are none, refused in pairs and without a relay).

**Live** (2026-11-16/17): two real games and 12 stand-ins replaying a recorded walk, all near each other, each game
showing the other 13 with names (the lab's group regression in broadcast mode), and two real games on two linked
servers ("Presence across linked servers" in `../world/README.md`). The launcher's group configs use it since
2026-11-17. Gear and cases ran live in broadcast mode on 2026-11-18 (two real games, each showing the other's). Not
yet looked at live: the poses of players beyond the server's full distance (one update in 200 ms by default: with loss the pose stops for a moment; the client measures
that interval and waits for it: `adaptDelay` in `core/broadcast_client.cpp`).

### Other players' gear and carried cases (`others_gear`, `others_carry`; on in the launcher's group play)

`"others_gear": true` (requires `others` and the game provider; default false) copies onto every other player's body
the gear that player wears, as the partner's gear is copied onto the partner's body (`partner_gear`, below).
`"others_carry": N` (0..8, default 0; requires `others_gear`, since the cases hang on the copy of the backpack) also
draws the carried cases of the N nearest other players, as `carry_visual` draws the partner's.

- **What travels.** Each pair's own presence-core session carries the same reliable events the partner path uses: type
  7 (the worn set, `gear.h` WornSender: once it has held for 5 s, on every new connection), type 6 (the carry summary,
  `carry_visual.h`) and type 16 (where each case sits, `carry_place.h`). `Others` keeps them per player: a set from
  one player is only ever shown on that player's body. With the setting off they are not sent and, arriving, are
  acknowledged and dropped like every other type (`core/CORE.md`, "Several peers"). Accepted from others, exactly:
  10 always; 7 with `others_gear`; 6 and 16 with `others_carry`. Never: cargo put down or picked up, structures,
  enemies, orders, vehicles, story, the cart's cases (18), the outfit, likes, or any other type. What a player
  carried is forgotten when that session drops (it is sent again on connecting); what a player wears stays until a
  new set arrives.
- **Gear (`gear.h`, `Mirrors`).** One `Mirror` per body in a keyed set, key 0 the partner and a player's id another
  player, sharing one injected `Api` as the name labels share `nametag::Tags`. Per body it does exactly what the
  partner's mirror does: copies made from this porter's matching pieces only after the body exists and its place can
  be read, hidden whenever the body is hidden (a stale player, a private room, a game event here), removed when the
  player leaves, forgotten (never touched) when the world is replaced. Another player has a save of his own, so
  nothing is made for him until his set has arrived (the partner still falls back to what this porter shows). When a
  player leaves, his copies are removed one tick before his body (`others::undress`). The game is asked for at most 2
  new copies a game-thread tick over all bodies, the partner's first (30 players arriving at once once held the game
  thread for 5 s before bodies were made one a tick), and this porter's gear is read about once a second for all
  other bodies together instead of once per body.
- **Carried cases (`cargo_stack.h`, `Stacks`).** One `Stack` per body, the same shared `Api` and the same budget: at
  most 2 new case meshes a tick over all bodies, the partner's first. Of the other players only those who are
  connected and visible, whose body wears a copy of the backpack and who carry something are candidates; the
  `others_carry` nearest of them get their cases (a full backpack is up to 24 meshes), and one who has them keeps
  them until another is 2 m nearer (`others::Nearest`, the same rule as the name labels). With measured places a
  case goes exactly there on the backpack copy (hips and arms too), otherwise the summary's backpack cases are stacked
  by the layout. A hidden body or an unreadable backpack copy has none; a game event here: nobody.
- **The partner path** is the same code with key 0 listed first: with `others_gear` off and `others_carry` 0 it makes,
  sends and draws exactly what it did with the single mirror and stack, and no new game call or address is used for
  anybody.

Log lines: `GEAR player <id> ...`, `STACK player <id> ...`, `OTHERS player <id> shows N pieces of gear` / `carries N
entries`, and `GEAR N events of this porter's ... -> other players`. `mod_status` has `"gear_shown"` (`pieces`, `by`
key, `sets` taken) and `"cases_shown"` (`cases`, `by` key, `sets` taken, `dropped_events`).

**Live with two real games; what a longer run must still check.** Each game has shown the other player's gear and
cases (2026-11-16 in pairs, 2026-11-18 in broadcast mode), but never for several real players at once. A run with
more real players must look at:

- the game thread's tick time and the `STACK slow` lines while many bodies get their copies and cases;
- the culling guard (`GUARD the culling job met a drawable ...`) and fault records, with many attached copies on
  bodies that hide, show and are removed (the partner's cuff copy replaced at a terminal once left a drawable in
  the culling tree);
- the end-of-tick flush of deferred rep calls covers only the partner's body (`REP` lines): whether attaching copies
  to other bodies leaves calls waiting on those bodies' queues is unknown (the comment `SEAM others_gear` in
  `mod.cpp`);
- every backpack copy gets an empty cargo carrier of the mod's own, kept for the life of the process (about 8.5 kB
  each): watch the memory over many arrivals and departures;
- that a body is never removed with copies still attached (the undress order), and that a world reload with others
  near leaves nothing behind;
- that each body shows its own player's gear and cases and not this porter's (another save, other gear).

Tests: `gear_test.cpp` (the set: budget, keys that leave, mixing, unreadable places, one shared reading, the
no-local rule; mutants GEAR_SET_BUDGET, SET_KEEP, SET_MIX, SET_SITE, SET_READS, SET_LOCAL), `cargo_stack_test.cpp`
(STACK_SET_BUDGET, SET_KEEP, SET_MIX, SET_FORGET), `others_test.cpp` `wearing`, `undressing`, `carrying` and `kinds`
(OTHERS_EVENTS_OFF, OTHERS_EVENTS_MIX, OTHERS_WEAR_BODY, OTHERS_WEAR_MIX, OTHERS_CARRY_LOST, OTHERS_CARRY_LIMIT,
OTHERS_CARRY_NEAREST, OTHERS_CARRY_FLAP, OTHERS_CARRY_HIDDEN, OTHERS_CARRY_PACK, OTHERS_CARRY_MIX, OTHERS_UNDRESS,
OTHERS_PLACE_FRESH), the config in `unit.cpp` (CONFIG_OTHERS_SHOW), and the fake world (`test_others_partner.py`
`dressed`: the partner and three other players, each body with its own gear, the nearest carrier's cases, a player
without the settings taking nothing, a game event, players leaving and coming back; mutant library
`fake-others-undressed.so`).

**The seam to the transport.** `others.h` talks to a `Link`:

```cpp
struct Link {std::function<void(uint64_t to,const uint8_t* data,size_t size)> send;};
class Others {
    bool entered(uint64_t id,uint64_t nowMs);          // that player is near
    void left(uint64_t id,uint64_t nowMs);             // no longer
    ds::Error received(uint64_t from,const uint8_t* data,size_t size,uint64_t nowMs);
    void local(const Local&);                          // this porter, once per game-thread tick
    void tick(uint64_t nowMs);                         // handshakes, pings, presence, names
    bool animation(const ds::Animation&,uint64_t nowMs);
    std::vector<Shown> frame(uint64_t nowMs);          // everybody as shown now
    void clear(uint64_t nowMs);                        // everybody leaves
};
```

Times are the mod's monotonic milliseconds, the clock the core uses. Every call must come from one thread at a time.
In `mod.cpp` the seam is marked `SEAM`: `othersStart(self, link)`, `othersEntered`, `othersLeft`, `othersReceived`
and `othersStop`, called under the runtime lock: by the relay code from the network thread, where the partner's
socket is polled, and in the fake world by the test. Without `relay` nothing calls them, so `others` alone starts
nothing. `MemoryHub` in `others.h` is a link in memory for tests.

Limits to know before running it live:

- A player over the limit is not shown; it is remembered and taken when somebody leaves.
- Every pair has its own session, so this porter's upstream grows with the number of others (CORE.md).
- Bodies exist only in the Windows build; on other builds the sessions run without bodies.
- Whether many bodies each with a different animation hold as well as the crowd's 80 with one animation, how they
  behave on uneven ground, and the cost of N sessions on the network thread are unknown until it runs.

Tests: `others_test.cpp` with a fake world of bodies and several players on independent clocks over a link with
delay and loss: several enter, walk, go stale, drop out and come back, leave and return; the limit; a datagram of one
player given as another's; an unknown id; another build; a jump; animation samples and one-frame pulses per receiver;
a new world; a plain core as the peer. Mutants (`mutants.py`, 15): OTHERS_CAP, OTHERS_UNKNOWN, OTHERS_BUILD,
OTHERS_SELF, OTHERS_LEFT, OTHERS_ROLE, OTHERS_PAIR, OTHERS_STICKY, OTHERS_KINDS, OTHERS_STALE, BODIES_HIDE,
BODIES_REMOVE, BODIES_ONCE, BODIES_RATE, BODIES_MIX, and for the labels OTHERS_LABEL_BODY and OTHERS_LABEL_NAME; and
CONFIG_OTHERS in the unit test.

**The partner and others at once (fake world).** `test_others_partner.py` runs the real mod four times in one
process (`build/fake.so`: fake game memory with a partner body and up to eight other bodies, a fake label list, and
datagrams handed over by the test): A and B are partners over the two-player link, and the test is the relay between
A and the other players C and D (`mod_test_others_roster`, `mod_test_others_deliver`, `mod_test_others_drain`, test
exports of the fake build only). It shows: the partner connects and gets his body and name first; C and D come near
and each gets a session, a body and a label over that body; the partner link refuses nothing and loses nothing while
they are there, leave and come back; a game event hides every label; A's partner socket saw exactly the datagrams B
sent and A's sessions exactly the ones the relay carried; one of C's datagrams given to the partner's socket is
refused as another session, and one of B's given to the others as C's, D's or a stranger's is refused or dropped;
and with `others` set but no `relay` there is no session, no body, no datagram and no log line (the gear and cases
are the `dressed` property, above). Three mutant builds must fail it (`test_others_partner_mutants.py`):
`fake-others-to-partner.so` (a datagram of another player also handed to the partner's core),
`fake-others-no-relay.so` (sessions started without a relay) and `fake-others-undressed.so` (a body removed while it
still wears gear copies). `mod_status` now has
`"others": {on, near, connected, bodies, shown, sent, received, accepted, refused, unknown, malformed}` and
`"labels_shown"` in every build.

### Bodies far away (`body_detail_metres`, default 30; `body_hide_metres`, default 0 = off; built 2026-11-20, not run in a game)

A body far away is small on screen, so what it costs is not worth it: with 32 bodies within 12 m, shadows off gave
4..8 fps and the cloth simulation off 2..4; hidden bodies are nearly free (STATUS.md, "What many players cost").
Each other player's body (not the partner's, not the lab's crowd) is therefore drawn without its shadow and without
its cloth simulation beyond `body_detail_metres` from this porter, and hidden (asleep, as a stale player's) beyond
`body_hide_metres` when that is set (`bodylod.h`). Each changes back only 5 m inside its distance (half the distance
when that is under 10 m), so a body walking along the boundary does not flip every tick. When this porter's place is
not known (loading) every body keeps what it has. A body that comes near again casts its shadow again and gets the
game's own cloth value back, read from that body before anything was set (no read that makes sense, 0..100: its
cloth is left alone). The calls are the game's own: `Entity_ExportedSetShadowCastingEnabled` (0x234cfa0, the body
and its children) and `SkinnedModel_ExportedSetPBDMaxDistanceMultiplier` (0x239f5a0 with 0, on the skinned model at
entity+0xb8; the value at +0x384), used only after their first bytes matched once per image; otherwise the log says
`PERF body rate, shadow and cloth calls unavailable` and far bodies keep both. A body hidden for its distance is a far
player on the HUD (`player_hud`): only the bodies that are drawn keep the HUD's marker away. Hiding is off by default
because the HUD markers already show far players and a hidden body's player still costs his session. 0 turns either
off; both are 0..10000. The log says `BODIES N, beyond 30 m without shadow and cloth R, hidden beyond 0 m H` when the
numbers change (at most every 10 s).

The lab's switches (`puppet.cargo` commands, described in `mod.cpp` above `perfBodies`) stay for experiments and come first: `perfshadow 0|1` and
`perfpbd P` (percent) for the bodies beyond `perffar M` (0: every body; 9 and 999 give the policy back), `perfhide M`
instead of `body_hide_metres`, and `perfrate R`, `perfminlod N`, which the policy does not use (they changed nothing).

Tests: `bodylod_test.cpp` (the margins, a body walking out and back, hiding, this porter not known, a player who
left and came back, the HUD's drawn set without the hidden, the lab's switches first, the calls for one entity: none
for a fresh near body, the game's own cloth value put back, an unreadable or senseless one never set) with 9 mutants
(BODYLOD_FLAP, _MARGIN, _FORGET, _UNKNOWN, _DRAWN, _LAB, _SHADOW_FRESH, _OWN, _RESTORE); `unit.cpp` for the keys with
CONFIG_BODY_METRES.

## Fights with visitors (`host_fights`, `join_fights`; live once, 2026-11-17)

The owner's decision: each player plays his own save and story, and in a boss fight **one game owns the fight** while
other players join it as **visitors**. This is the first step, for the catcher fight of a BT area, over the relay's
broadcast mode: the fight channel (`core/CORE.md`, "Fight channel"; `world/README.md`, "The fight channel") and
`fights.h`. Config (both off by default; they need `relay_mode` "broadcast", the game provider and `game_thread`):
`"host_fights": true` offers a catcher fight that starts in this game to the players near; `"join_fights": true` joins
a fight this game is offered (always, for now; a prompt later). The two-player sharing below is not changed by either.

### What carries over from the two-player sharing

The two-player BT sharing (`share_enemies`, `bts.h`; "Shared MULEs, BTs, orders and roads" above) is symmetric: both
games run their own fight and either one's news applies in the other's. With visitors only the owner's game decides.

| Two players (`bts.h`) | Owner and visitors (`fights.h`) |
|---|---|
| A fight one is pulled into starts in the partner's game when he is within 300 m (`FightOn`, repeated while it runs) | The owner's fight is announced (kind, place, 300 m) and kept every second; the server offers it to the players of the same build within 300 m; a visitor who joins starts a fight in his own game with the catcher command (0) to show it: the shown copy |
| One health bar: each game sends the percent its catcher lost; the other takes it off (`CatcherHurt`, never below the floor) | The owner sends each catcher's life (absolute, four times a second); a visitor takes his copy down to it, never up and never below the floor. A visitor sends the damage his own hits did, counted from the start of his visit; the owner takes off what is new, never below the floor. Nothing is counted twice: what the mod writes on a copy is never the visitor's damage, and a lost report is repaired by the next (every second) |
| Either game's cleared area ends the other's fight with the cleared command (1) | Only the owner's cleared area ends the copies (command 1). A visitor whose hit killed his copy says so; the owner ends its fight with the area cleared only when its own catcher is at the floor too, else the claim is refused |
| A gazer destroyed in either world is destroyed in the other (its record of dead gazers is saved) | A gazer a visitor destroys in his world is destroyed in the owner's. The owner's are never destroyed in a visitor's world: that record is saved and would change his world |
| A fight lost here keeps the partner's fight news away for two minutes (`FightSync::resting`) | A visitor joins only from an offer, shows one copy a visit, and does not join a fight he left for 10 s; back in the same fight later, his counts go on from where they were, so the owner takes only what is new |
| MULEs down, camp alarms, voidout craters, MULE positions (`enemies.h`, `voidout.h`, `enemy_poses.h`) | Not carried over: they are the world's, not the fight's |
| Shared rain (`share_environment`, `weather.h`) makes the BT area active in both | Not carried over: the copy runs in the visitor's own weather (research below) |

### Who decides, what a visitor shows and sends

- **The owner** is authoritative. Its game runs the fight; only its own catcher manager says whether a fight runs,
  how much life each catcher has and how it ended. It posts that state (format 1: phase running, cleared or lost, and
  each catcher's life in hundredths of a percent); a visitor's report is a request it checks against its own fight.
  When its fight ends it posts the end for a second and closes the fight.
- **A visitor's game** shows the owner's fight with its own catcher fight (the shown copy): started by the catcher
  command when the owner's state says the fight runs, its catchers' life taken down to the owner's, ended with the
  cleared command only when the owner's state says cleared. Positions are not shared: where the visitor's catchers
  and gazers are, and what his BTs do, is his game's (as in the two-player sharing).
- **A visitor sends** (format 1, all counted since he joined): the life his own hits took off each catcher of his copy,
  whether his hit killed it, how often he was caught (`vitals.h`; logged by the owner, nothing else yet), and the
  gazers destroyed in his world (at most 16).
- **A visitor never** announces a fight (not the one he shows, and not that copy after his visit), never applies
  another visitor's report (the server sends him none, his client takes none), never destroys a gazer, and writes
  nothing in his world but the shown copy's start, its catchers' life (down only, never below the floor) and the
  cleared end of a fight the owner cleared.
- While this game visits a fight or still runs the copy it showed, its catcher news are not sent to its two-player
  partner and the partner's catcher news are not applied (gazers still are): the copy is not this world's fight.

### How a visit ends

| End | The visitor's game |
|---|---|
| The owner's fight is cleared (state "cleared") | The copy ends with the cleared command, as in the two-player sharing (a cleared sphere is left in his world: research below); the visit ends |
| The owner's fight is lost (state "lost": he got away, died or voided out) | Nothing is written: the copy is his game's fight now, which he leaves as in the game (out of the tar). The visit ends |
| With hand-off off: the owner closes the fight, leaves the server, goes silent for 3 s or his game restarts (STATUS Closed or Gone) | The same: nothing more is written; his game's own state is what it has |
| The visitor goes more than 50 m beyond the fight's radius (Released), asks to leave, or his relay goes offline | The same |
| His copy ends by his own hit (killed) or he gets away from it | He stays a visitor until the owner's fight ends; no second copy is started in that visit |

Nothing of a visit is written into the visitor's save that changes his story: no gazer, MULE, order or story state,
and his own fights are never touched (next part). What the copy itself leaves (a catcher record while it runs, a
cleared sphere after a cleared end) is the game's own BT-area state; whether it is saved is research below.

### When a visitor's own story has the same boss

Not decided (the owner's call). Today's rules keep both choices open: a game that runs a fight of its own takes no
offer (its own comes first; counted as `own_first`); a fight of the visitor's own that starts while he visits, before
the copy, ends his visit before anything is written to it; the server lets a player be the owner of one fight or the
visitor of one, never both (a visitor whose game opens a fight leaves the one he visits). So the visitor's own boss
state is untouched and he sees the owner's fight only while visiting. Shared progress (the owner's clear counting in
the visitor's story, or a visitor's own boss joined as one fight) would be a later setting on top of this: the channel
carries kind and place, so a story boss could be recognised as "the same" once its kind is known.

### Why the channel carries states and cumulative reports

The two-player sharing uses the core's reliable ordered event stream (CARGO type 13). The broadcast mode has no core
session per pair, and building one per owner and visitor would bring back the pairs mode's cost. The fight channel
instead carries versioned latest-wins data, like the shown state: the owner's posts are whole states (a lost one is
replaced 250 ms later, a visitor who joins late gets the latest at once), and a visitor's reports are cumulative counts
(applied as differences, so a lost, repeated or late report changes nothing, and the next one repairs a loss). The
server and both clients take each source's versions only forward.

Log lines: `FIGHT ready`, `FIGHT a catcher fight runs here: offered ...`, `FIGHT N visitors`, `FIGHT visitor X took
N % off catcher ...`, `FIGHT visitor X landed the last hit ...` (or `... not taken`), `FIGHT joining the fight of
player X`, `FIGHT visiting ...`, `FIGHT the owner's fight runs: a catcher fight is started here to show it`, `FIGHT the
visit ends (why): nothing more is written here`, `FIGHT a fight is offered, but this game runs one of its own: not
joined`, `FIGHT the server takes no fights`. `mod_status` has `"fights"` (`role`, `owner`, `fight`, `joined`,
`shown`, `visitors`, and counts: `hosted`, `visits`, `released`, `states`, `reports`, `states_taken`,
`reports_taken`, `damage_applied`, `gazers_applied`, `kills_taken`, `kills_refused`, `own_first`, `commands`,
`writes`); the fake build also `"fake_bts"` (its catcher manager, gazers, and every command and write the mod made).

Tests: `fights_test.cpp` (game-free: every player a `Fights` over a real broadcast client and a `Sandbox`, a game
without the game, through the real server in memory: one owner and nine visitors with a tenth refused for the cap, a
player without `join_fights` and one beyond the fight untouched; one health bar both ways; three visitors hitting at
once; a visitor whose reports are lost for two seconds (no heal, his damage arrives with the next); a gazer; a kill
claim refused, then the last hit taken; the owner leaving; a visitor that also hosts; a game with its own fight; the
floor; a visitor released out of reach who joins the same fight again (nothing counted twice); the formats) with 9 mutants (FIGHT_VISITOR_HOSTS, FIGHT_OWN, FIGHT_HEAL, FIGHT_KILL, FIGHT_ECHO, FIGHT_DOUBLE,
FIGHT_KILL_CLAIM, FIGHT_RELEASE, FIGHT_GONE_CLEARS); `test_fights.py` (five copies of the real mod in the fake world,
each with a UDP socket to the real `coop-world --fight-visitors 2`: the fight offered and joined by two, each showing
it, a visitor that also hosts never announcing it, one health bar, a gazer, the cap leaving a third out, a game with a
fight of its own and one without the settings untouched, the owner's game going away and both visitors released with
nothing more written) and its mutant builds `fake-fight-visitor-hosts.so`, `fake-fight-gone-clears.so`,
`fake-fight-settings.so`; the config in `unit.cpp` (CONFIG_FIGHTS). The server's rules have their own tests and mutants
(`world/fight_test.cpp`), and the client's (`core/tests/broadcast.cpp`).

### What a live run must check (research for the lead)

Nothing of this has run with the game. What could not be determined without it:

- whether the catcher command (0) starts a fight in a visitor's game where his own world has no active BT area (no
  rain there, a cleared sphere, another episode's map state); live it started one "with no fight running and outside
  every cleared sphere" (`game_offsets.md`, "BTs: what destroys a gazer, and the catcher command live"), always
  where the area was active through shared rain. Live 2026-11-17 (second run): with rain at the owner's game only and
  no active area at the visitor's, the visitor's copy started, took hits both ways and ended cleared like the first
  run; his cleared spheres stayed 0 (the owner's went to 1). Other episodes and a visitor inside a cleared sphere are
  still not looked at;
- which catcher the visitor's game brings (its type, `+0x28`) and whether it matches the owner's (the life is shared by
  ordinal, in the manager's record order; a fight with several catchers, or of different types, is not checked);
- the place: the owner's fight is placed where its porter stood when it started, and offered within 300 m of that
  (in the relay's axes); whether a fight's tar area moves away from that point is unknown;
- whether a cleared sphere left by the cleared command in a visitor's world (saved, a countdown from 300) matters to
  his own story, and whether a catcher record started by command 0 and left running when the owner goes is saved;
- a visitor's own boss fight starting while he visits, at the same moment as the copy (the two cannot be told apart
  today: a fight that rises after the copy's command is taken for the copy);
- story bosses (scripted fights, not BT-area catchers): not recognised; the kind field has only the catcher;
- the visitor's hit converted to percent on his difficulty and taken off the owner's catcher on the owner's: the
  percent compares across difficulties (as in the two-player sharing), but a hit's percent differs between two
  difficulties;
- the delay: a visitor's hit reaches the owner and comes back as the owner's life within about 0.3 to 0.5 s on a LAN
  (one report interval, one state interval, two trips); how that looks with ten players is unknown;
- gazers destroyed by visitors in the owner's world, reported at most 16 per visit;
- `vitals.h` caught and dead read in a visitor's game while his copy runs, and what being caught does to a visit (his
  game may start a catcher fight of its own: the copy is then that fight);
- the cost: five looks a second at the catcher manager (and the gazers while owning or visiting), on the game thread.

## The partner from the start (`partner`)

`"partner": "own"` (or `"peer"`) in `mod.json` shows the partner from the start, as the `puppet.double` command `own` /
`peer` would, with no command: `own` draws a Sam the mod makes (the resident double until it exists), `peer` borrows the
game's resident double. It requires `puppet_probe` and an explicit role; the default is `"off"`. The log says
`DOUBLE start mode own (config)`. The launcher writes `partner:"own"` and `partner_gear:true` with the game-thread hook
for every co-op session (`launcher/README.md`). Live (2026-11-08): two copies started that way, with no command, each
made its body, drew the other porter at the other's place and copied the gear; no fault in the crash recorder. A return to
the title screen and Continue in that setup made a new body with its gear in the new world (the old pieces were
forgotten, not touched).

`"partner_marker": true` (requires `puppet_probe`) arms the map markers from the start, as `puppet.marker` `on` would,
but binds no ping key (whether V is free in the game's default keys is unverified): the partner's pin follows them on
the map and the partner's pings arrive. The launcher writes it too. Live, two copies: `MARKER on (config), no ping key`
and each placed the other's pin at the other porter's position.

## The partner's gear (`partner_gear`, off by default)

With `"partner_gear": true` in `mod.json` (requires the game provider), or the command `puppet.gear` `on <stamp>`, the
body the mod makes for the partner in `own` mode wears the porter's visible gear: in the Episode 1 test save the
backpack (with its pouches, rain cover and cylinder) and the wrist cuff. The mod reads the porter's direct children,
copies each visible plain gear piece and the backpack from its own game resource, and attaches the copy to the body at
the same helper with the game's attach call (`gear.h`; the evidence is in `game_offsets.md`, "Gear on the partner
body"). A copied backpack gets an empty cargo carrier the mod owns, without which the game's backpack update faults.
The porter's visible gear is read every second while the body shows; the copies are made once the same set has been
seen three times in a row, and a different set seen three times in a row replaces them (right after a load the game
briefly shows gear it then hides: 15 pieces, then 2). The copies are hidden whenever the body is,
removed with `off <stamp>`, when `own` mode ends or when the body changes,
and forgotten (never touched) when a new world loads. Each side also sends what its porter shows (CARGO events of type
7: each piece as its helper's hash and its place among the porter's pieces with that helper), and the partner's body
wears that set, copied from the matching pieces of the local porter, shown or hidden; until a set arrives, the local
porter's visible gear is used. Live, two copies: `GEAR the partner shows 2 pieces` on both. Carried cargo is not drawn.

The outfit goes with it (`outfit.h`): each side sends its porter's enabled art parts (hood, caps, suit pieces: one CARGO
event of type 8, a 52-bit mask in this build), and the partner's body switches the parts that differ with the game's own
part worker, at most four a second, while the body is shown; part 20 (a cable part that drew stretched polygons on a
made body) is never switched. The body is dressed from the resident double, whose parts are not the porter's: live, 3
of 52 differed, `OUTFIT switched 3 of 3 parts on the body`, and afterwards each body's mask equalled the other porter's.
Both senders wait until a load has been over for 8 s, because right after one the porter shows gear he then hides. The resident double (`peer` mode) is never given gear.
Log lines start with `GEAR`. Tests: `gear_test.cpp` (the porter's tree in fake memory, the plan, the mirror in a fake
world, the empty carrier and its slot lookup; six mutants in `test_game_thread_mutants.py`) and `make
gear-windows-test` (the carrier's critical sections on Windows, with an uninitialised mutant).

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

## Session progress and join-at-host (experimental; the move is opt-in)

`progress_mismatch` accepts `"warn"` (default) or `"refuse"`. The handshake carries
the exact wire build and the local progress observation. A known difference
warns once per connection and sets presence flag `ProgressMismatch`; presence
still works. If either side selects refuse, a known mismatch refuses pairing
with `HANDSHAKE refused: story progress mismatch`. Unknown values are explicitly
reported and allow pairing under either policy. This does not synchronize saves.

The read-only provider currently discovers an **episode resource-list index**;
its correspondence to the displayed episode number is unverified. The main-order
progress ID remains unknown. A failed or ambiguous discovery yields unknown,
never a resource default. Game pairing waits for the first available local pose,
then the provider refreshes once a second. Connection logs start with
`HANDSHAKE progress=equal|mismatch|unknown`, name both observed fields, and include
`wire_build`. Metadata is frozen for that connection and reevaluated on reconnect.

`join_at_host` defaults to false and requires `game_thread:true`. The current
gameplay/event/private-room observations also require `puppet_probe:true`; without
that observation backend, the decision stays gated. `role` accepts
`"host"`, `"guest"`, or `"none"` (default); `"client"` remains a guest alias for
existing configs. Without an explicit role, presence uses slot ordering to choose
opposite wire roles; joining stays disabled. An opted-in guest considers the
first connection only, waits for a readable local porter and fresh host presence
in normal gameplay, rejects event/private-room/vehicle states, then consumes the
opportunity. Over 300 m in adapter space, the target is 2 m right of the host at
the host's height. A nearer first observation consumes the opportunity too;
walking away or reconnecting cannot trigger a later join.

With `join_move:"log"` (the default) nothing moves: the verified game callback logs
`JOIN would move local porter to ...; native teleport unavailable; no move performed`
once, without writing Sam's transform or controller.

`join_move:"native"` (needs `join_at_host:true`, and `puppet_probe:true` for the gameplay gates) moves the porter
once with the game's own player teleport: the call the world map's developer "fast travel to crosshair" makes
(`game_offsets.md`, "Moving the porter"). At start the mod checks the code (three pinned prefixes, the call between
them and both class vtables) and logs `JOIN native move armed: code identity verified`, or refuses to start. On
the plan it logs `JOIN moving local porter to ...`, then rechecks right before the call: normal gameplay (no game
event, cutscene, loading or private room), on foot (the vehicle reader; unknown refuses), a readable porter whose
objects are a PlayerGame and a DSPlayerEntity, and a target inside a sanity box (|x|, |z| <= 16 km, height
-500..3000 m in adapter axes; the real world bounds are not known). Any refusal logs
`JOIN native move refused: <reason>; no move performed` and uses up the session's one move. After the call it reads
the porter back: `JOIN moved local porter: readback D m from the target` within 5 m, else
`JOIN readback failed: ...; stopping`. Three seconds later `JOIN settle check: porter holding, ...` or
`JOIN settle check failed: porter dropped D m after the move (ground not streamed in?)`. It never retries and never
moves the porter back. Host tests and mutants cover decisions, the move's gates and readback, the code checks and
the guarded progress reader (`make -C mod join-test`).

For a one-copy live experiment by an authorized operator, retain the normal pinned
config, enforced networking, instance save isolation and fresh proxy probes.
Rebuild/deploy the same identities to the proxy, mod and stand-in. Add:

```json
{"role":"guest","game_thread":true,"self_tick":false,"required":true,
 "puppet_probe":true,"join_at_host":true,"progress_mismatch":"warn"}
```

Keep the other required keys. Start the disposable copy with the reviewed thread
trace environment. The existing per-process command from **Live test commands**
arms the normal partner backend (use the actual log stem for `<run stamp>`):

```text
puppet.double: peer <run stamp>
```

Run the stand-in for that copy's reciprocal slots and shared session (adapter
coordinates are x, Y-up, z):

```sh
coop-partner --slot 1 --peer-slot 0 --role host --session <session> --follow --offset 600 0 0 --seconds 90
```

`--offset X Y Z` offsets the follow target in metres (finite, at most 10 km per
axis); replay mode uses its existing placement options instead. Expect
`HANDSHAKE progress=unknown` or a discovered partial value on both peers, then
one `JOIN would move ... distance ...` over 300 m once the partner is fresh.
Read the local porter position independently before/after: with `join_move:"log"` it must remain at its
original location. The host must stay roughly 600 m away.

Native move (one copy and the stand-in; about 2 minutes of gameplay): add `"join_move":"native"` to the config
above, rebuild and deploy the proxy (it embeds the config parser) and the mod, and run the same stand-in command
(`--offset 600 0 0`, now with `--seconds 120`). Expect, in order: `JOIN native move armed: code identity verified`
at start, `HANDSHAKE ...`, `JOIN moving local porter to ... distance 600.xx m ...`, `JOIN native move called: ...`,
`JOIN moved local porter: readback D m` (D under 5) and `JOIN settle check: porter holding`. Confirm from the
process, not the log: the local pose (presence log or a memory read of the porter entity +c8) jumps by about
600 m and lies within 5 m of the target printed in `JOIN native move called` (game axes), and stays near it. The
stand-in follows with the offset, so it lands 600 m away again: the porter must not jump a second time. The game must keep running (presence log rows keep
coming, no `STALL` line) for 90 s after the move. A `STALL ... in 'join move'` line means the native call faulted:
stop the copy and report it; do not retry. A `readback failed` or `settle check failed` line is a result, not a
fault: record it with the positions.
Expect no JOIN with join disabled, host/none role, private-room/event flags, stale
presence or a near partner, and no second JOIN after reconnect. Allow about 90 s
for loaded gameplay plus 2 s for pairing; title/loading time is additional.

For warning/refusal coverage, restart both peers with fresh nonces and use
`--episode 99 --progress-id unknown` on the stand-in, only after confirming the
copy discovers a different episode index. Warning should log `progress=mismatch`
and keep presence; refusal (`progress_mismatch:"refuse"` or stand-in
`--progress-mismatch refuse`) should log refusal and never pair. When the copy's
progress is unknown, refusal is not expected: use the game-free fixtures to test
known mismatch instead. `--episode N|unknown` and `--progress-id N|unknown` are
explicit stand-in fixtures, not statements about a loaded save. No two-copy run
is needed for these experiments. No live result is claimed here.

## Shared time, rain and environment (opt-in; rain live verified 2026-11-09)

With `share_environment:"host"` (or `"rain"`, the same without ever applying the host's hour) the host's time sample also carries its rain condition (`ds::Environment::rain`), and
a guest places the game's own local rain or clear influence around the host when its world disagrees there
(`weather.h`; `WEATHER ...` log lines). `coop-partner --environment-time H --weather V` plays such a host (V: the map
condition, lower is wetter; -1.8 heavy rain, 1.5 clear).

### Time and environment research

`share_environment` accepts `"off"` (default) or `"host"`. Host mode requires
`provider:"game"`, `game_thread:true`, `self_tick:false`, `required:true`,
`puppet_probe:true` and an explicit `role:"host"` or `role:"guest"` (the existing
`client` alias also works). It uses the existing verified game-thread callback,
whose gate requires enforced networking. Normal loaded gameplay, readable local
state, no event/cutscene and no private-room double use are required. The explicit
role determines authority; slot ordering is insufficient for this feature.

The host reads time and sends an optional environment sample at most every 30 s.
An opted-in guest accepts only a fresh authenticated host sample, independently
reads its own time, checks both complete setter instruction spans and calls the
native `Game_SetTimeOfDay` on that callback at most every 30 s. Reconnects cannot
shorten either rate limit. Changes within 36 s of circular time drift are skipped.
No direct memory writes are used. The native day counter can advance when the
clock is corrected backwards; quest/save effects remain unknown. This feature
is research-only and **does not yet synchronize rain/timefall**, day count or
cycle enablement/rate. Weather determinism and a safe complete setter contract
remain unknown; see `game_offsets.md`, "Time of day and weather".

A read-only stamped command works with either ordinary game ticking mode and
with sharing off. As in **Live test commands**, write exactly this line to the
per-copy `puppet.environment` file beside `mod.json`:

```text
read <run stamp>
```

A stale or malformed command logs `ENVIRONMENT ignored command ...` and does not
request a sample. For example, using native Windows Python and the current
log stem as the stamp (write LF exactly):

```sh
python -c "from pathlib import Path; p=Path(r'<copy>/redirect-data/mod/puppet.environment'); t=p.with_name(p.name+'.tmp'); t.write_bytes(b'read <run stamp>\n'); t.replace(p)"
```

The `ENVIRONMENT {json}` row exposes `available`, `hour`, `cycle`,
`weather_available`, `forecast_time`, `rain_from_map` and refusal reasons.
Unavailable values are null. `rain_from_map` is a signed native map sample, not
a rain percentage; its relation to visible rain/timefall is unverified.
Time and weather are independent guarded observations and are not atomic.
Sharing mode also logs one read per second during eligible gameplay.

One-copy live experiment for an authorized operator (not run for this change):

1. Rebuild/deploy matching proxy, mod and partner binaries; config parser changes
   require a fresh proxy and the normal fresh game-free proxy probes. Retain
   instance save isolation, executable pin, enforced networking and the reviewed
   thread trace setup. Hash original saves before/after and after the settle
   period. Configure the game copy with role guest and `share_environment:"host"`
   plus the required keys above. This callback needs `puppet_probe` observations;
   no double-borrow or body-creation command is needed for time synchronization.
2. In ordinary outdoor gameplay, send `read <stamp>` to `puppet.environment` and
   independently query application/time pointers and `float T+0x20` with a
   read-only process handle. Capture the current sky from the copy. Select a
   fixed hour clearly different from the observed value (21.25 in the example).
3. Run the stand-in on the opposite slots, with the same session as the game:

   ```sh
   coop-partner.exe --slot 1 --peer-slot 0 --role host --session <session> --follow --environment-time 21.25 --seconds 90
   ```

   Adjust slots to the copy's actual config. Expected: stand-in
   `ENVIRONMENT sent fixed hour=21.250000 weather=unknown`; mod
   `ENVIRONMENT host sync enabled: time only; weather setter unavailable`, then
   `ENVIRONMENT applied hour=21.250000 previous=... weather=unknown (time only)`.
   Allow up to 32 s after connection: a first sample can arrive before clock
   estimation and be refused. Independently re-read the time field, compare the
   next environment row and capture the sky at the same location and camera.
4. Continue for 90 s. Assert that the callback continues, input moves the porter
   (independently read positions), and native applies are at least 30 s apart.
   Repeat with a contrasting fixed hour, and repeat once with sharing off: off
   must produce no apply. Logs/screenshots alone do not prove responsiveness or
   state transfer. A signature/local-state refusal, a field that does not change,
   a persistent lighting override, a crash/hang, an apply while gated, or a change
   with sharing off fails or leaves the visual result inconclusive. Rain need not
   change and is not a success criterion for this time-only experiment.

Two real copies are needed later to verify changing host time at the same place;
the fixed stand-in tests the guest setter, not host sampling or matching weather.
Game-free checks: `make -C mod environment-test` (fake memory, guards/mutants,
fixed-time parser/CLI refusals), `make -C core environment-test` (protocol fuzz/mutants).
`make -C mod environment-udp-test` is an additional 33 s two-stand-in wire smoke;
it requires permission to create/bind local UDP sockets and fails if that is denied.

## A private online server (`online_server`, off by default)

`"online_server": "http://ADDRESS:PORT/path"` (game provider and `game_thread`) connects the game's own online layer to
a server the players run (`world/README.md`). The address is numeric and loopback, the partner's (`peer`) or the
listed `server` ("Group play" above); anything else is refused when the config is read, and the proxy's network policy would refuse the connection anyway.
The mod then does three things in the game (`online.h`; addresses in `game_offsets.md`, "Sign-in"):

- points the game's sign-in address string at the server;
- replaces the two functions every gateway body passes through with a pass-through, so bodies are plain JSON instead
  of being encrypted under a key of the publisher's service;
- asks the game's login task to sign in while it is idle (at most five times, 30 s apart): the title menu's login
  message, which makes that call in a normal game, never arrives in a modded copy;
- puts a signed-in game back to signed in when a Steam ticket answer that is not its own knocked its finished login
  task back to step 3 (at most 16 times): the game takes any ticket answer that reaches it as its own, and a second
  game on the same Steam account (two copies on one PC) asking for its ticket left the first one signed out for good,
  so it made no mission, object or like call again (live 2026-11-21, every two-copy run; `game_offsets.md`, "Sign-in").

The log says `ONLINE server …`, `ONLINE sign-in asked`, `ONLINE login task knocked back to step 3 …: signed in again`
and each change of the login task, with `(signed in)` at the end. Game-free tests: the address rules, the asking and
the putting back, eight mutants (`online_test.cpp`).

### Shared lockers (the game's own, through the server; built 2026-11-20, not run in a game)

What a player leaves in a facility's shared locker reaches the other players at that facility through the game's own
mission calls, which a signed-in game makes by itself: `addMissions` when cargo is left, `findMissions` when the porter
arrives at a place (not when it walks about inside one) and every ten minutes, `setMissionProgress` when it is taken (`game_offsets.md`, "Shared lockers
through the server"). `coop-world` answers them (`../world/README.md`, "Shared lockers"; its rule `lockers`), and the
game itself puts a handed mission into that facility's shared locker. The mod adds no key and no code for it: group play
already signs the game in (`online_server`). Cargo in a locker is in a carrier, not in the world, so `group_cargo` never
shares it as cargo set down. If a live run shows that the game does not do one of these steps by itself, the mod would
have to fill the locker from the server's list with the game's own routine; that is not built.

### Received structures built (`build_received`, off by default; live for bridges and rain shelters, 2026-11-17)

**Rain shelters live (2026-11-17).** With the change to the answer's requests that also marks the area check done
("RECEIVED answer requests changed: served structures are made without the range, placement and area checks"), a
served rain shelter at a place on the ground was Activated, its record built (state 2) and still standing about three
minutes later, unloaded at 1.2 km and built again on return, the porter standing 12 m from it; no fault, saves
unchanged. Every shelter served in the earlier runs had been placed about 40 m under the ground (a height taken from
cairns, not from the ground there), and the game's floor check removes such a structure: those runs say nothing about
the area check alone. A real build is uploaded at its real height.

**Live (2026-11-17).** With the scan alone, a served 30 m bridge was found in state 0 on the first scan (0.28 ms) and
built at once. With the change to the answer's requests ("RECEIVED answer requests changed"), a served bridge was
built straight from the answer with no scan write, unloaded at 1.3 km and built again on return. A served rain
shelter was removed in both runs with no record left: the range and placement checks are not what takes received
shelters down. No fault, saves unchanged. Why (static, `game_offsets.md`, "Why received rain shelters are removed"): a
received shelter is told to recheck its floor about a second after it is made (bridges never are), and then meets the
area check the game runs on other players' structures (not inside an unconstructable or a construction-offline area)
and its floor check. The request change now also marks the area check done, as the save's received structures have
it. Not run in a game yet: whether a served shelter now stands.

The game makes another player's structure from the server's answer as a pending Net record and then holds it back:
a bridge, safe house or jump stand is built only while the porter is at least 1 km from it, and every received
structure must pass the game's placement check, which (read statically) holds other players' structures to a wider
spacing than the porter's own. Live (2026-11-17, `game_offsets.md`, "Received structures built"): a served 30 m bridge stayed unbuilt
with the porter 9 m and 1378 m from it, and served rain shelters were taken down within 1 to 3 s.

With `"build_received": true` (needs `online_server`) the mod does two things:

- **The request change** (from the first frame; `game_offsets.md`, "Received structures kept from their first
  frame"). Right after it points the game's sign-in address at the server, before it asks the game to sign in, the
  mod changes two bytes of the game's code that builds a request for each object of a server's answer: the request
  then keeps the defaults that make the record skip the range test (object `+0xaa` 0x10) and the placement check (no
  0x20), and says the area check is done (object `+0xaf` 0x20). The record is made with those flags and built in the
  frame it is made, like the save's received structures, and when the game later rechecks its floor only the floor
  check runs. Needed because the game makes, walks and refuses a received rain shelter inside one frame, before any
  tick of the mod; the area check is what most likely took received shelters down after that (medium, static). The mod checks the code is this build's before it writes (the builder's first bytes and the 0x28
  bytes around the two), reads it back, puts it back if a write fails, and leaves it so for the run (answers only come
  from the server the config names). Only requests built from an answer are affected: the porter's builds, the save,
  the mod's copies of a partner's structures and roads come from other code.
- **The scan.** While the game is signed in to that server, the mod looks at the construction records on the game
  thread at every tick (at most 20 times a second) and, for each record the game has just made from that server's
  answer, writes one byte: object `+0xaa` gets 0x10 (skip the range test) and loses 0x20 (skip the placement check).
  The game then builds it itself. With the request change in place it finds nothing to do; it does the work alone when
  the code differs. Live with the mod (2026-11-17, before the request change): the scan caught a served 30 m bridge
  in state 0 and the game built it at once (state 2), unloaded it at 1.3 km and built it again on the way back; it
  never saw a served rain shelter.

**The trade-off.** The game's own placement check is skipped for received structures, so one may overlap a structure
in your world: one of yours, one of the game's, or one another player built that your save already has. The area check
is skipped too, so one may stand where the game keeps other players' structures out (an unconstructable or
construction-offline area, such as around a facility); the save's received structures already may. The floor check is
kept: a structure served where there is no floor is still taken down, or moved onto the floor. The server
already spreads what it hands a game: two objects of one kind in one answer are at least `spread` metres apart (20
by default; `../world/README.md`, "Which objects a game is handed"). It cannot know what stands in your world.

What the scan changes: only records owned by another player (Net), in state 0, with `+0xaa` 0x20 set and 0x10 clear, not
marked for removal (`+0xaa` 0x40, `+0xab` bit 0) and with an online id. Left alone: the porter's own (Player) and the
game's (Stage) records, the records of the save (they carry 0x10 already), what the game has refused or built, and
the Net copies the mod makes of a partner's structures (no online id). Each record once, by record id and online id.
The two flag bytes are read again just before the write, and nothing is written if they changed. Nothing without
the option, without `online_server` or before the game is signed in.

Log: `RECEIVED answer requests changed: ...` once (or `already changed`, or `not changed: the game's code differs` /
`a write failed`, then `(the scan alone)`), `RECEIVED on` (and `RECEIVED off` when the sign-in goes), one `RECEIVED
building <kind> <online id> (range and placement checks skipped): record N, type T, +0xaa 20 -> 10` per record the
scan changes, and `RECEIVED first scan: X ms` once. `mod_status` has `"received_structures": {on, answers, built,
skipped}` (answers: `patched`, `already`, `differs`, `failed` or `off`; skipped: chosen, then not written because the
bytes had changed or the write failed).

Cost: each tick copies the construction table once (640 slots of 0x710 bytes, about 1.1 MB, the copy the structure
sync makes every 500 ms), reads 0x18 bytes of each record in state 0 and the online id of each candidate. Not
measured in a game; the tick profiler logs the stage `received` when it takes over 1 ms. The request change costs
nothing per frame.

Not known yet: whether a served rain shelter stands with the request change (the live check: a bridge and a shelter
served with the option, both records in state 2, the shelter's `+0xaf` 0x24, both still there after several minutes,
no `RECEIVED building` line; if the shelter still goes, the floor check is next); whether a structure built this way
stays after a load; what the game does with one that overlaps.

Tests: `received_test.cpp` over a fake process memory (the scan, what is changed and left alone, the one byte, once
per record, a slot reused for another object, the bytes changed between the scan and the write, a failed write; the
request change: the two bytes and nothing else, what the builder's stores then do to a request, run from the bytes
themselves, the area check marked done, already changed, code that differs, a failed or silent write put back),
mutants OPTION, SERVER, BUILT, PLAYER, SAVED, REMOVAL, ONLINE, ONCE, RECHECK and EARLY_OPTION, PLACEMENT, AREA (the
earlier change, which left the area check to run), RANGE, HOLD, IDENTITY, AGAIN, READBACK,
ROLLBACK (`test_game_thread_mutants.py received`); the config in `unit.cpp` (mutant CONFIG_RECEIVED).

### The player's own strand (`own_strand.h`; a reader, not wired into the mod)

A read-only reader for what in a game's memory is the player's own (the launcher's "My strand" and a live probe;
`game_offsets.md`, "The player's own strand"): construction records whose owner byte says Player variant (built in
this save, or handed back by a server as his), and online objects whose creator is the signed-in player (the
game's user id 1, filed in an area's second list), joined by online id into one list with the server's letter, the
area, the position and the level. Likes are not read from the game (where it keeps them is unknown); a server's
counts are merged in by online id. Static research only: nothing of it has been read from a running game yet. Its
structure reader also gives each object's flag bytes (`+0xa8..+0xab`) and can skip records early; `build_received`
scans with it (above). Game-free: `own_strand_test.cpp` over a fake process memory, eleven mutants (family `own` in
`test_game_thread_mutants.py`).

### Offering your existing strand (`offer_strand`, off by default; live once, 2026-11-17)

**Live (2026-11-17, one real game on the Episode 3 save, signed in to `coop-world` on the same PC, the player's
`offer_old` set to yes).** The mod logged "OFFER 13 own structures to upload, 13 to send again with their ids, 4 left
out", had the game send the 13 with ids of the original service again (ladders, posts, climbing ropes, a charger, in
areas 102 to 205), which the server kept under those ids, and then upload the 13 others (ladders, a climbing rope, two
chargers, a 30 m bridge, a safe house), each record taking the server's id. 26 objects under the player, none refused,
no `deleteObject` from the game, about 3 minutes in all, records far from the porter included; no fault, saves
unchanged. Not seen yet: another player's game receiving them.

The structures a save already holds were built before this server: some never reached any server (no online id),
some have an id from the original online service. The owner's decision (2026-11-17): offering them is an option.
The player says whether his older strand may be offered to a server (`offer_old` in the launcher, kept by the server:
`../world/README.md`, "The players' choices"); this option lets his game act on it. The launcher turns it on in
every group config that has a notice token, so his choice on that server alone decides (`../launcher/README.md`).

What is live and what is not:

- **Live (2026-11-17, one game, Episode 3 save, signed in to `coop-world`):** the game's own retry. With the porter
  teleported within 15 m of one of the save's own 30 m bridges with no online id, the game sent `createObject` by
  itself within 40 s; the server stored it and the record then held the server's id (`game_offsets.md`, "Offering the
  player's existing strand"). The save had 30 own records, about half with an id of the original service.
- **Not live:** the mod calling the game for it. Everything below is built and tested without a game.

With `"offer_strand": true` (needs `online_server` and `strand_token`, the notice token the launcher takes) the mod
reads the server's word on the player's older strand with that token (`offer_old` in the answer of `/coop/notices`,
"Strand notices" above). While the game is signed in to the server the config names and that word is `yes`, it waits
20 s (the game's own area requests and uploads first) and then, on the game thread and only while the porter is in play
(not loading, not in a cutscene or event):

1. reads the construction records the porter built (owner byte 1, built: `own_strand::readStructures`);
2. keeps those the game uploads (`offer_strand::plan`: not refused by the game, `+0xab` bit 7; a kind with a server
   letter); an id of the original service only when the server keeps it (the kind's letter in lower case and 12
   letters or digits: some of that service's ids start with a capital letter, and are left out);
3. asks the game for one of them: no online id, `0x2c9ed40(object)`, the very call the game's own retry makes (it
   queues the game's `createObject` and sets the record's retry timer to 120 s); an id of the original service, the
   uploader's slot `0x68` (`0x3484f80`), the game's re-create (its body and `"id"`), which the server keeps under that
   id (`../world/README.md`, "An object's own id");
4. waits for that one: done when the record has its online id (uploaded), when the game no longer has it in its queue
   or in flight (the uploader's lists at `+0x58`/`+0x68`, `+0x78`/`+0x88`: refused, or for a re-create sent), when the
   record is gone, or after a minute; then 1 s, and the next.

Each record is asked for once per run, whatever came of it. Nothing without the option, without `online_server`,
before the game is signed in, or without the server's yes (a server that does not say, or a token it refused, is
no); when any of that goes, nothing more is asked (the one asked last stays in the game's queue). What is uploaded
goes through the server's policy as any upload: shared, held, kept or waiting, and with `strand_notices` the player is
told as for a new build.

Calls into the game, checked: before the first one, the code of `0x2c9ed40` (all 44 bytes: it reads the uploader
through the pointer at `0x4df9df0`, calls slot `0x28`, sets `+0x518`) and the first 40 bytes of `0x3484f80` must each
be found exactly once in the image, at those addresses, or the option logs `OFFER unavailable` and does nothing.
Before every call the uploader is found as the game's call finds it (`[[image+0x4df9df0]]`, that pointer being
`image+0x7c18670`) and must have its class (`0x3edecc8`) with `0x3485040` in slot `0x28` and `0x3484f80` in slot
`0x68`; otherwise nothing is called (`OFFER stopped`). The object passed is a record of this tick's scan.

Log: `OFFER on` / `OFFER off`, `OFFER N own structures to upload, M to send again with their ids, K left out`, one
`OFFER asked the game to upload <kind> record N (on no server)` (or `to send again <kind> <id> ...`) per record, then
one of `uploaded, the server's id is in the record`, `sent again with its id`, `answered without an id`, `the game did
not queue it`, `gone before an answer`, `no answer within a minute`; `OFFER nothing more to offer: ...` at the end.
`mod_status` has `"offer_strand": {on, asked, uploaded, sent_again, refused, no_answer, not_queued, gone, left_out,
stopped}` and `"strand": {..., offer_old}`.

The body is the game's own, so it carries what the record has from the original service: the like count (`lp`),
`tags` (`ps4`) and in `mt` the accounts of the players who delivered materials. The server takes the accounts out
(`../world/README.md`, "An object's own id"). The game-free `body` below makes the same body from memory for a mod
that would not call the game; it is not used.

A live run must check first: the log's `OFFER the game's upload call and re-create queue are this build's`; after the
20 s, one `asked` line and, within seconds, its `uploaded` line with the server storing the object under that player
(`coop-world`'s log: `object ... type ... by ...`); that the game keeps running and the porter's world is unchanged;
then the records one by one (about 15 without an id on the Episode 3 save) and the re-creates (the server's log shows
the original id kept); and `mod_status` `offer_strand` against the log.

Not known yet: whether the game's queue processor runs the upload of a record far from the porter (its retry only
fires within 15 m; the queue itself has no distance test, read statically); whether a re-create is answered as the
server answers it (the game ignores the answer's id); whether the uploader's in-flight pointer is cleared after every
answer (read statically at `0x34892b2` and `0x3488216`; if not, each one waits the minute).

Also here, game-free and not used by the mod: `read` takes the fields from a construction object; `body` makes the body
the game would send (map cell from `cell`, angles from `angles`, the f32 arithmetic of the game), not for climbing
ropes, and without `mt`, `rmt`, `tags` and `ci`.

Tests: `offer_strand_test.cpp` over a fake process memory and a scripted game: which records and how; the settle
wait; one at a time; uploaded when the id comes, sent again when the re-create leaves the queue; nothing more, then a
new record found at the next look and none asked twice; refused, not queued, a minute without an answer, gone; off
and on again; nothing read or asked out of play; a call that is not made stops it; the code (found once at its address, twice, elsewhere, a changed
slot, a changed callee); the uploader (its pointer, class and both slots); the queues (listed, in flight, neither, a
count that is none); and the body. Mutants (family `offer` in `test_game_thread_mutants.py`): OWNER, PENDING, HELD,
SHAPE, CLAMP, POLE, FLOAT, BRIDGE, OPTION, SIGNED, YES, KEPT, SETTLE, TIMEOUT, PACE, ONCE, SIGNATURE, IDENTITY, READY. The
config in `unit.cpp` (mutant CONFIG_OFFER); the server's word read through the real server in `test_strand_notices.py`
(above).

## The partner is down or caught (`vitals.h`, with `notices`)

Every tenth of a second the mod reads, read-only, whether its porter is dead (the entity's dead bit or the animation
control `Is_Dead`) or held by BTs (`Is_Drag`, `Int_Is_GazerCatch`), with the game's own predicate for a control byte
(`game_offsets.md`, "Death, BTs and voidouts for the partner"). A state that lasts 0.4 s sets the presence flag Down
or Caught (dead wins); it is dropped a second after the state ends. A porter that cannot be read is unknown, never
dead. With `notices` the partner's info log tells it once when it starts and once when it is over ("is down", "is
back on his feet", "has been caught by BTs", "got free"). The log line `VITALS known= dead= caught= crouch=` appears
on every change. While the partner is down his body is laid on its back where he fell (`puppet.h` `laidDown`: the body's transform, lifted 18 cm; the game's own death controls do not move the body) and stands again when he is up; the log says `BODY laid down` / `BODY upright again`. The stand-in partner reports the states with `--down ON OFF` and `--caught ON OFF`.
A call-out (the shout key) is read the same way from two upper-body animation values and sent as the presence flag
Call, kept for 1.5 s so a short call still arrives; with `notices` the partner reads "is calling out" (once per call,
at most every 8 s). The log says `CALL the porter calls out` / `CALL over`.
Game-free: `vitals_test.cpp` (five mutants), the notices in `notice_test.cpp` (three more mutants), the flags in the
core's tests.


## Jobs (`jobs`, off; on in test mode; built 2026-11-23, not run in a game)

A job is a piece of play anyone can start: a JSON document (docs/jobs-design.md, "Interfaces as built") with a start,
stages of objectives (reach checkpoints, follow a line, deliver cases, defeat a trap's boss, survive, hold an area),
rules the mod can check (corridor, no vehicles, time limit, cases, death, down, caught, fast travel; warn, fail or
penalty) and triggers (enter or leave an area, a checkpoint, a stage, after N s, down, caught, cases below N) whose
actions are named kinds, never command lines. `jobs.h` is the format and the runner (pure, shared with the server);
`jobaction.h` maps the kinds to `puppet.cargo` lines with the menu's bounds and gates them (the server's tier,
`job_actions`; save-writing actions, `job_saves`; the private-room fallback for a boss, `job_arena_fallback`, off);
`jobrunner.h` is the glue. A job is loaded from the config (`job`: a `DSJ1-` or `DSR1-` string, or a file of the mod
folder's `jobs\`) or `puppet.job` (`load NAME [coop|race]`, `go`, `abandon`, `unload`). A convoy (co-op) starts
together (RaceStart/RaceGo with the job's digest) and merges its members' events (JobJoin, JobEvent, JobLeave, relay
signals 113..115); a race keeps each runner's own. The runner's lines go to the info log, its objective and clock to the
common telop while no other caption is up, the next place to the HUD. Boss traps use the open-world spawner: a catcher boss trap is `catcherat` at its place and a MULE trap `mulereinforce`
(spawners.h), cleaned up (`catcherat_end 101`, `mulerelease 0`) when their stage or the run ends. With `job_token` the
server's job policy wins over the config, `puppet.job fetch ID`, `list`, `board`, `like`, `publish NAME` reach the
server, and a run of a published job is reported (start with the convoy id, events, the result and its track); the
verdict shows in the caption. Tests: `make jobs-test` (twelve mutants), `test_jobs_world.py` (the fake world through
`coop-world`: convoy, member out, the arena fallback and the MULE trap, the server round trip; a mutant build). Jobs are
made in the game with Strandbox (below).

## Strandbox, the job editor (`strandbox`)

Status: in development (built and tested without the game). Config `strandbox`: off; on in test mode when `jobs` is on.
Strandbox makes and edits a job in the game. The draft is one job document: every edit changes it and checks it again
with the job parser, so what is saved, copied, dry-run or published is what the runner and the server read
(`jobeditor.h`, pure). Every edit is one line for `puppet.job`, `edit VERB ARGS` (docs/jobs-design.md, "Strandbox as
built"); the telop's rows post those lines through the command path and a test driver writes the same ones.

- **Open:** F7, category **Strandbox (job editor)**: a new job where the porter stands, the last draft, or a `DSJ1-`
  string from the clipboard; also `strandbox_key` (a virtual-key code, 0 by default). With a draft open, F7 (or the
  key) shows and hides the editor instead of the debug menu. **Close Strandbox** on the Job page gives F7 back.
- **Pages:** Job (name, description, modes, team size, open a saved draft or a server job, fork, undo, close), Line
  (record, stop, undo the last 50 m, clear; corridor width, must follow, grace, finish radius), Points (start,
  checkpoints, move, reorder, delete), Areas (circles), Traps (a catcher boss trap or a MULE trap here or at a
  checkpoint, fired on entering or leaving an area, a checkpoint, after N s, down or caught; BT traps and whale, titan,
  Higgs and Cliff listed as not available), Triggers (a message, timefall), Rules (no vehicles, time limit, cases, no
  death, never down, not caught, no fast travel: off, warn, fail or penalty; the unreadable ones listed with why), Dry
  run, Share (save, publish, copy).
- **Keys:** as the debug menu: arrows or the D-pad, Enter (A), Esc (B); text rows take typed characters. While a draft
  is open, K records its line instead of a route challenge, and its places (start, finish, checkpoints, areas, traps,
  the nearest 16) are HUD markers.
- **What it shows:** the page, the draft's summary (modes, team, counts, line length, action tier), its problems
  ("! trigger t1: area a1 does not exist") and the last edits.
- **Files:** save writes `jobs\draft-NAME.dsjob.json` beside the config (so `puppet.job load draft-NAME` runs it);
  copy puts the `DSJ1-` string on the clipboard, in `jobs\draft-NAME.dsj1.txt` and in the log (`STRANDBOX copied`).
- **Dry run:** the draft alone (team 1) in the runner, traps included, started with a 5 s countdown once the porter is
  at its start; the editor comes back 3 s after it ends with the result. In test mode **Go to the start** teleports
  there.
- **Publish:** needs `job_token` (with publishing) and `online_server`; the server's id is kept, so publishing again
  makes a new version. A job opened from someone else's id is published after **fork**.

`mod_status` has `strandbox` (shown, page, level, counts, valid, errors, digest, dry run, the last edits). Tests: `make
jobeditor-test` (four mutants), `test_strandbox_world.py` (the fake world through `coop-world`: opened from the debug
menu, a line walked, checkpoints, an area with a message, a MULE trap, save, copy, dry run to the finish, publish; off
without `strandbox`, with a mutant build), the config's default in `unit.cpp` (mutant `CONFIG_STRANDBOX_DEFAULT_ON`).

## Route challenges (`route`, key K; built 2026-11-18, not run in a game)

A player records a delivery route, sets a corridor and rules in the launcher, and others run it; the mod checks they
stay inside the corridor. The whole design, the formats and the server side: [../docs/ROUTES.md](../docs/ROUTES.md).

- **Recording:** K (config `route_record_key`, a virtual-key code; 0 off; F2, `passenger_key` and `story_key` are
  refused) starts and stops it. K is free in the game's default bindings ("Keys" in `game_offsets.md`) and is no shared
  co-op key. The mod samples the porter's position (the presence axes, `cache.local`), simplifies it to at most 300
  points and writes `ROUTE recorded <n> points, <m> m: DSR1-...` to the log and `routes\recorded-<UTC>.txt` beside its config (`redirect-data\mod`) in the
  co-op data folder. The info log says "Recording a route." and
  "Route recorded: 412 m. ...".
- **Running:** `"route":"DSR1-..."` (the launcher writes it; the config checks its form, the mod decodes it at start
  and refuses to start with the reason). Every tick in the world the checker (`route.h` `Checker`) gets the porter's
  position, facing, the presence flags `Vehicle` and `Passenger`, and, with a carrying rule, the carried cases
  (`carry_visual.h` `readCarried`, twice a second). What it says goes to the log as `ROUTE <kind>: <sentence>` and, with
  the info log (`notice.h` kind Route; the first route line brings the info log up even without `notices`, with no partner
  lines); at the end `ROUTE result finished|failed <ms> ms ... track=DST1-...`
  and `routes\result-<UTC>-<id>.json`. The status JSON has `route` (state, elapsed_ms, progress_m, outside_m, reason,
  recording, recorded_samples).
- **Starting together** (`route_together`, off by default, on in the launcher's group play; needs the broadcast relay,
  others, no peer and K; built 2026-11-21, not run in a game): with a challenge to run, K at its start asks the relay
  for a start (SIGNAL RaceStart 111); the relay's RaceGo (112) to this game and the players near arms a 5 s countdown in
  the info log and holds the checker until the moment, when every game at the start begins its clock. A RaceGo for
  another challenge is ignored. Status `route.together`, `route.held`, `route.together_from`. ROUTES.md, "Starting
  together".
- Not used: the provider's own Teleport flag (5 m between samples is a truck in a long frame), the map pins (the
  game's user markers are saved; see ROUTES.md "Later").

Tests: `route_test.cpp` (31 mutants), `test_route_world.py` (the fake world through the pad script, with the mutant
build `fake-route-axes.so`), `test_route_together.py` (four games through the real `coop-world`, with the mutant build
`fake-route-together.so`), the config in `unit.cpp` (mutants CONFIG_ROUTE, CONFIG_ROUTE_TOGETHER).

### Players on the server page

`player_stats` (off by default; on in the launcher's group play with a notice token; needs `online_server` and
`strand_token`) adds the server's leaderboards to the server page: press **P** in the world and choose **Next page**
past the server's rules. With the server's rule `stats=everyone` there is a **Players N of M** page for each statistic
somebody has counted: the top five (this porter marked "(you)") and a **You** line with his rank, also when he is not
in the top five. With `stats=own` (the solo and public presets) the pages say other players' statistics are private
and list only his own totals, eight to a page. Distances are shown in metres or kilometres, time in minutes or hours.
A server from before statistics, or no answer from its route, leaves the server page as it was.

The mod reads `GET …/coop/stats` with its notice token right after the policy, both within the page's three seconds
(`serverinfo.h`, `WaitMs`), each time P is pressed. The totals are what this server accepted from the games since it
had statistics, not a save's whole history (`../world/README.md`, "Player statistics", has what is counted and what is
not). With `player_stats` the broadcast client also sends this porter's presence to the relay twice a second while
nobody is near (`../core/CORE.md`, `ClientConfig::soloPresence`; no animation), so distance and time count when he plays
alone; without it nothing is sent alone.

`playerstats.h` is the pure layout: text from the server cleaned and cut (names 24 characters, labels 48), at most 16
statistics and five leaders each, an answer over 64 KiB or of another format dropped. Tests: `playerstats_test.cpp`
(mutants `PLAYERSTATS_BOUND`, `OWN`, `UNITS`, `EMPTY`), the config in `unit.cpp` (mutant `CONFIG_PLAYER_STATS`), and
`test_serverinfo.py`, where a fake game reads the Players page from a fake server. Built and tested without a game;
not run live.

## Go to another player (game-free)

`"travel":true` adds **Go to player** to the first P server page. It requires group play,
`server_info`, `puppet_probe`, `game_thread`, the game provider, a broadcast relay and the
player's `strand_token` for `online_server`. Both players enable it. The launcher's group
config turns it on whenever it has a notice token (`../launcher/README.md`); the server's rule
decides. While the server says travel is off (or it does not use player keys) the mod asks
once every ten seconds instead of once a second. The server must use player keys and
explicitly allow `travel=everyone` or `travel=friends` (mutual friends). Every preset
starts at `travel=nobody`. See [the server rules](../world/README.md#travel-to-another-player).

P → Go to player opens one player per page; **Next player**, **Go**, **Close** use the
game's dialogue. Only eligible players in the same region appear. Go asks the server
again, so a menu that stayed open cannot authorize an old destination. The destination
comes from the relay; the requesting player never supplies coordinates. State and
position must be at most three seconds old, both players must be in play and on foot,
and their carried counts must be known and within `travel_cases` (default zero).
The server enforces `travel_cooldown` (default 60 seconds), even across reconnects.
The destination player receives “Name is travelling to you” through the game's info
log, independently of text chat. This reports the approved attempt, not successful arrival.

`travel.h` / `travel.cpp` contain the game-free decisions, bounded answer parser and
picker. The game-thread hook consumes a grant once, within three seconds, rechecks the
region, porter identity, gameplay, vehicle and carried count, and refuses an unreadable
structure table or a candidate within 60 m horizontally and 30 m vertically of a known
construction record. Clearance uses the exact double-checked table snapshot, including
records with a nonzero menu pointer; a record with nonfinite coordinates refuses travel.
It selects a spot 3 m beside the destination with the riders'
1 m lift and calls the existing signature-checked `join::Mover`: the game's player
teleport with ground placement, immediate identity/arrival readback, and a fall check
three seconds later. It never retries a failed move.
The native code scan runs once on a worker thread; it must finish before a move can run.
An unreadable, replaced or nonfinite porter at the settle check is a failed arrival.
Ground placement searches only
2 m up/down and falls back to the supplied height without a hit. A positive collision
hit is not exposed by this adapter; terrain streaming, walls not represented by
construction records, slopes and landing clearance remain live-check requirements.
The feature is experimental and off by default; no claim of arbitrary safe long-distance
landing has been established.

Built and tested without a game; not run live. `make -j2 test` includes the pure picker,
state, grant, landing and mutation tests (`TRAVEL_LOCAL`, `TRAVEL_BOUNDS`, `TRAVEL_STRUCTURE`,
`TRAVEL_GRANT`, `TRAVEL_MENU_EVENT`, `TRAVEL_TABLE`, `TRAVEL_POLL`, config mutant `CONFIG_TRAVEL`, and the launcher's `GROUP_NO_TRAVEL`);
`mod_status` reports `travel` (`on`, `server_on`, `players`, `menu`, `stage`). A live check must use two same-build group
clients with fresh notice tokens on a keys server: start with travel disabled and
confirm no move; enable `travel=everyone`, stand on open level ground with no cargo,
select the other player through P and Go, read the local player's actual transform
before/after and after 3 seconds, confirm the same player/entity and a landing within
5 m of the requested spot without falling, and read the destination's notice. Repeat
with an event/private room, a vehicle/passenger, cargo over the limit, unknown cargo,
a disconnected target, a region mismatch, a nearby construction and a second request
inside 60 seconds; each must refuse without changing the porter transform. Check
mutual/non-mutual friends under `travel=friends`. A separate supervised distant move
must establish collision streaming and clearance before this is considered live-tested.

## Voidout craters in group play (`group_voidouts`)

Built and tested without a game; not run live. `"group_voidouts": true` opts into sharing new voidout craters
through the strand server's world events, independently of `group_enemies`. It requires group play (no `peer`),
`online_server`, `strand_token`, `game_thread` and `puppet_probe`; the server's `enemies` rule must be on. The
token must be the server's alphanumeric notice token; other notice options may stay off. The launcher does not
enable this option: add it to the game's generated config for a controlled test.

Every second the mod reads the game's crater table. The first read learns its history; subsequent new craters go
to `…/coop/events` as kind `voidout`. The server keeps their position, radius, yaw, area and disabled bit in its
world file across restarts. A receiving game waits until gameplay and the matching area are loaded, then uses the
same checked crater queue writer as two-player `share_enemies` (`voidout.h`): the game materializes the crater and
rebakes the terrain, without applying the voidout blast to nearby things. A refused add is tried again. Craters
within 5 m in the same area, including local pending craters and this tick's additions, are not placed twice; received crater ids
are excluded from outgoing news. Loading another world discards those local ids and rechecks retained geometry.

For a received crater queued within 1 km and within two minutes of the event, the game's info log says
“Ann voided out nearby.” using the server's player name. Old terrain history and distant craters are silent.
Healing as the story advances is still each game's own: there is no shared healing event or verified wall-clock
lifetime, so server history has no time expiry and may place a healed crater again after reloading a save.

Game-free checks: `groupvoidouts_test.cpp`, eleven `GROUPVOIDOUTS_*` mutants, config mutant
`CONFIG_GROUP_VOIDOUTS`; `../world/voidouts_test.cpp` drives three fake games through the real server's HTTP
handler (no sockets) and checks persistence, geometry, no echoes and the enemies rule. The native writer's memory,
identity and writable-region guards remain covered by `voidout_test.cpp` and its existing mutants.
For a Linux-only test run, `MUTANT_JOBS=2 make -j2 test SKIP_WINDOWS_TESTS=1` skips the optional Windows gear
fixture; all Linux tests and mutants still run.

Live checklist for the supported build, all games on the same server and mod build:

1. Enable `group_voidouts` on three group configs with `enemies=on`; wait for the world to load. Issue `voidout 0`
   through each game's stamped `puppet.cargo` command file and record the crater records and counters.
2. In one game issue `voidout 1030` (a 30 m crater 70 m ahead, treated as locally created). Read `VOIDOUTSRV` in its
   mod log and `voidout 0` in all games. Each receiver must acquire exactly one active crater at the sender's
   coordinates, radius, yaw and area; the sender's count must not grow. Read the game processes' crater records
   as well as the logs; inspect terrain and collision at the location. Nearby receivers should show the named line.
3. Repeat reads for ten seconds and reload a receiving save: no duplicate records or return POSTs. Restart the
   server with its world file, join a fresh receiving game, and verify it gets the same crater once. A receiver in
   another area must wait until that area is loaded. Repeat with the option off, then with `enemies=off`: no writes.
4. Cause a real BT voidout through `pad.script`; repeat the record comparisons after respawn. Confirm ordinary
   play continues and no fault or stalled game-thread record appears. Real-voidout detection, terrain/collision,
   save/reload behavior and the named HUD line remain unverified live for this group path.
## Delivery board in group play

Opt in with `"group_board": true` beside `online_server`, `strand_notices` with its `strand_token`, `game_thread` and
`puppet_probe`, without `peer`. Each player keeps their own save and orders. P opens the existing server/player page; Next page reaches the
delivery board. No new key is assigned. This also enables that page when `server_info` is off. The board uses its own
worker for GET/POST `…/coop/board`, under the server URL's prefix, with the notice token in `X-Coop-Token`.

The mod reads the static mission table once a second while in the world. Only orders in progress are listed. A changed
snapshot is posted at most once per ten seconds; unchanged snapshots are not reposted. A full empty snapshot clears
ended orders; an unreadable table during loading sends nothing. GET every ten seconds keeps unchanged summaries live.
After the server loses this player's row, the mod establishes it again. No mission request or game-memory write is used.

The page lists the player, order number, destination terminal ID and area, cargo count, cargo classes (the game's
S/M/L/LL/Human volume classes) and premium status. Destination and cargo metadata currently cover standard deliveries
and collections; other active orders say `unknown`. Premium grade is `unknown`: an active order has no final delivery
result, and a current/predicted grade reader has not been established. Destination labels are terminal IDs, not localized
facility names. Counts describe the order's resource cargo, including cases already handed in; they are not a count of
cases currently on the porter's back. Server rows expire after sixty seconds without their owner's GET or POST.

Built and tested without a game; not run live. Game-free checks: `make -j2 board-test`, `test_board.py` (the integrated
fake mod, prefixed HTTP routes, notice token, no repeated posts, changed/empty snapshots and P page), its broken-prefix
shared library, and `make -j2 test`. Live: enable the setting for two players on one private server with `board=on`;
accept a standard delivery in one game, open P then Next page in the other, and compare the number, terminal ID/area,
cargo count/classes and premium status with that game's orders. Give up or finish the order and verify it disappears
within the next ten-second exchange; leave the server and verify its row expires after sixty seconds. With `board=off`,
the page must say it is off and no order POST may be accepted. Grade and human-readable destination names remain unknown.
## Player colours (I5, presentation metadata)

`player_colours:true` opts into palette 1 from the server (`colours.h/.cpp`). It
requires group broadcast play, `game_thread`, `online_server` and `strand_token`.
A background reader asks GET `coop/colours` every five seconds and resolves
colours by the full relay id, never by nickname or a hash. An unknown player or
older server leaves native styling in place. A refused token clears the roster.
Each change of the roster is written to the mod log as one line, ids in order:
`COLOURS 2 players: 7=blue 9=teal`.

The palette has eight distinct RGB colours with a measured contrast ratio of at
least 3:1 against both black and white. Tests cover contrast, malformed rosters,
64-bit ids, live tag changes, chat/ping sender spans and nearby-player list spans.
Tag `Api::tint`, notice `Api::showColoured`, and dialogue `Request::tints` carry
colour separately from text, with no invented game markup. The native adapters
currently leave these optional controls unimplemented: **tags, chat names,
ping notices and player lists still draw in their native style in the game**.
This is a foundation for I5, not a completed visible colour feature. The
launcher's selection is stored on the server, but needs the native drawing work
to become visible. Map/HUD icon tint also remains unknown; their bytes and
resources are unchanged (see `game_offsets.md`, "Player colour rendering limits").

The launcher writes `player_colours` into every group config that has a notice token
(`../launcher/core.cpp`; launcher mutant `GROUP_NO_COLOURS`).

Game-free checks: `make -j2 colours-test` includes seven rendering/lookup/log mutants;
the configuration runner includes `CONFIG_PLAYER_COLOURS`. `test_colours_group.py` runs two
fake-world games through the real `coop-world` relay and server: Ann chooses teal in her
notice-token request, Bob is automatic and gets orange by join order; both games hold the same
roster, each mod log says `COLOURS 2 players: 1=teal 2=orange` once, and each ping line in the
other's info log reaches the notice adapter in its sender's colour (only those lines); the mutant
build `fake-colours-lookup.so` (every player looked up as the roster's first) fails it. Built and tested
without a game; not run live. What a live run can check now: with
`player_colours:true` on two clients, both logs carry the same `COLOURS` line
for the same players; after one player picks another colour in the launcher and
joins again, and after a server restart, both logs show it. Visible colours need
native tint setters first (the leads: the info-log add's colour byte, whose
index-to-colour table is unknown; see `game_offsets.md`).

## Several fight visitors and ownership hand-off (`fight_handoff`)

`host_fights` and `join_fights` also support several simultaneous visitors: each visitor's cumulative damage has its
own high-water mark, and a new visitor receives the current health immediately. Hits observed between two owner
updates are counted before applying the next update, so that update cannot hide a visitor's hit.

`"fight_handoff": true` is an additional opt-in, off by default, requiring `host_fights` or `join_fights`. An owner
with it publishes a committed health snapshot with the damage totals already accepted. A visitor with it allows the
relay to promote his running copy when the owner leaves or stops keeping the fight. Other joined visitors follow
the new owner even when they have not opted into taking ownership themselves. The relay chooses the eligible
visitor nearest the fight's place, breaking equal distances by relay id. It gives every participant the same new
owner and fight id, retries the transfer until acknowledged, and refuses the old owner's delayed keeps. The successor
imports the committed totals before accepting repeated reports, including his own outstanding hits. A visitor whose
copy has ended, who is unavailable, dead, or fighting a story boss does not offer to take ownership. Explicit closes
and cleared/lost fights still end normally. Without an eligible successor the existing release behavior applies.

The snapshot ledger uses opaque visit tokens, so two linked servers can have identical player ids. It fits in one
bounded datagram; a ledger too large for that (over 32 historical reporting visitors or over 1076 bytes) disables
hand-off for that snapshot while ordinary sharing continues. Two through eight simultaneous visitors with eight
catchers fit. Visitors keep their cumulative totals when the owner changes; they never start a second copy for the
transfer. A promoted copy becomes authoritative: importing the committed snapshot can correct its predicted health
before its own uncommitted hits are applied. Story bosses remain excluded.

For a direct link between two servers, enable `--link-fights yes` alongside `--link-presence yes` on both ends
(`../world/README.md`). Existing host/join settings authorize fights across that link; hand-off remains the separate
opt-in above. The original owner's relay coordinates the whole fight even after a visitor on the other server
becomes owner. A broken link releases that server's participants and revokes its proxy owner's role; it never elects
an independent owner. A stopped coordinating server releases the remote participants instead of migrating authority
to another server. Fight participants are not forwarded through a third server.

Game-free checks: `fights_test.cpp` runs two through eight visitors, cumulative retries, a late join, outstanding
successor damage and consecutive transfers. `test_fights_group.py` runs one owner, four visitors and a late join
through the real `coop-world`, both on one relay and across two linked servers with colliding ids; mutant shared
libraries double damage, lose the hand-off, and create two owners. `../world/fight_link_test.cpp` checks the same
production fight logic on linked relays with separate clocks, both link policy switches and link loss.
The in-memory scenarios also cover a former owner taking over an unrelated fight: the relay skips any fight id
already fenced for that successor. The real-server fake-world scenarios pass (2026-11-22), and their three mutant
shared libraries fail them.
Run the fight simulation and its protection mutants with `make fights-test`, or the real-server scenarios with
`make fights-group-test`.

Live smoke specification (not run for this change): start two disposable copies on the Episode 3 28-hour save, in
group play on loopback `coop-world`, with enforced networking, identical rebuilt proxies/mods and wire identity,
`host_fights`, `join_fights` and `fight_handoff` enabled. Use `pad.script` and catcher test commands to bring both
porters within 300 m of one catcher fight. Read the catcher manager's active count and each catcher's component life
(`game_offsets.md`, "Catcher life"), cleared spheres, and `mod_status.fights` from each process. Start the owner's
fight; assert one owner, one joined visitor, one shown copy and equal health. Hit from each copy and assert each
health reduction appears once in both processes. Leave the owner; assert the visitor becomes owner under a new fight
id, retains health and clears no sphere on transfer; its next real hit must still work. Check `FIGHT hand-off` log
lines against those process reads. Repeat on two loopback servers with a direct presence/fights link, then interrupt
the link and assert the remote proxy owner releases ownership. A multi-visitor live extension needs at least three
real copies: position visitors at distinct measured distances, repeat with 2..8 visitors, reconnect one mid-fight,
assert all health bars converge, the nearest eligible visitor alone succeeds, and repeated reports change no life.
The two-copy smoke cannot establish the behavior of several real visitors or what a visit leaves in a saved game.

## Helping a caught player struggle free (`group_pull_free`, off by default; not run live)

With `"group_pull_free": true` in a broadcast group config (`others`, `game_thread` and `puppet_probe` required),
**N** within 3 m of a shown caught player asks his game to assist his BT struggle. The receiver checks its own
porter's active drag and exact native phase. When eligible, it adds at most one native kick's progress, capped at
25% of the native release threshold and never beyond it. The game performs its own release animation and cleanup.
An acknowledgement means progress was added; it does not claim the player escaped. Pulling consumes no blood and
needs no minimum helper blood. One request every 3 seconds; at most one accepted assist every 10 seconds across
all helpers (shared with blood transfusions), with rescue's duplicate and per-sender limits.

When both players also enable `group_rescue`, N requests blood as a fallback if the helper has at least half his
blood and the receiver has no eligible struggle. The receiver gives blood only if its own porter is down or caught,
and the existing answer charges the helper. A refused cooldown during an eligible struggle never falls through to
blood. With only `group_pull_free`, an inactive struggle is refused and no blood is given. With only
`group_rescue`, N keeps its previous behavior. Both settings default off; there is no new key.

The SIGNAL kinds are 125 PullFree (assist only), 126 PullHelped (progress acknowledged), and 127 PullOrBlood
(assist first, blood fallback allowed). The relay checks both request kinds against its own player positions and
8 m rescue reach (`RELAY_RESCUE_REACH`), the same group/build/near/shown rules as blood, and the existing signal
limits. An answer is targeted back under the existing answer reach. Values 128 and 129 remain unused.

The implementation writes only the caught porter's struggle accumulator. It never forces a phase, clears an
animation/caught flag or target, advances a timer, ends a catcher fight, or calls the cord-cutting interaction.
The read-only research, exact addresses, rejected shortcuts and remaining input/cleanup unknowns are in
`game_offsets.md`, "Assisting the BT struggle". Both the native increment and threshold-test signatures must match
uniquely before the feature is available. An unavailable or changed drag is refused. As this touches game memory,
its live behavior remains unverified even though the synthetic checks exercise the memory layout.

Evidence exposed by the mod: `PULL struggle path found`, `PULL unavailable: WHY`, `PULL offered to NAME`,
`PULL progress from NAME: V -> W of M (release left to the game)`, refusal lines, and `PULL helped NAME: struggle
progress accepted; release unconfirmed`. F1 lists N. Fake-world status `group_pull_free` counts `asked`, `received`
and `helped`; `mod_test_struggle_progress` exposes the synthetic progress independently from those counters.
`rescue_test.cpp` checks the native memory guard and exact write on the live chain, with `PULL_FREE_STATE` and
`PULL_FREE_OLD_CHAIN` (the first chain through `E+0x54c8`, which never found the drag live); config uses
`CONFIG_GROUP_PULL_FREE`; `test_pull_free_group.py` checks the real relay and N routing with a no-write mutant
`fake-pull-free-group.so` that must fail. Executing that socket test needs loopback socket permission.

Live smoke specification (not executed):

1. Use two disposable copies with the Episode 3 28-hour save, identical rebuilt mod/proxy files and wire identity,
   group play on a loopback `coop-world`, enforced network policy, and both options enabled. Keep test-mode blood
   refills off. Drive both copies through their stamped `pad.script` files.
2. Let Bob be caught naturally in a BT area. Read his porter entity E, its controller C=`*(E+0x5460)`, the player
   state P=`*(C+0x54a0)` (not `*(E+0x54c8)`, which is the inventory), T=`*(P+0x8a0)` and D=`*(T+0x38)`. Establish the
   vtables and back links (`T+0x28` is C, `T+0x30` is E, D is `*(E+0x54c0)`), current/requested sub-state 4, active bit,
   phase 3 (a read-only probe of 2026-11-22 saw phase 3 for about 2.8 s of a 6.4 s catch), and read
   `T+0x3c8`, `D+0x1144`, `D+0x1160`, `T+0x2c8`. Record the drag context
   C=`*(T+0xd8)+0x4a0`, its handle `+0xc` and tracked target `+0x18`.
3. Walk Ann within 3 m by process positions, press N, and correlate the receiver's `PULL progress` line with an
   increased `T+0x3c8`, bounded by the recorded native increment/quarter-threshold. Neither blood gauge should
   change from an assist. Repeat within 10 seconds and from beyond 3 m; neither should add progress. With enough
   native struggle plus later assists to reach the threshold, observe the game's phase 12/13 sequence and eventual
   clearing of `Is_Drag`/Caught and invalidation of C's handle/target through the normal exit. A progress log alone
   is not a pass for release; no voidout, forced boss clear or lingering drag attachment is allowed.
4. With a caught porter outside the eligible phase and low blood, N should use `RESCUE blood` instead and charge
   the helper once. Disable `group_pull_free` and check blood-only behavior; disable `group_rescue` and check that
   an inactive struggle receives no blood. Return to ordinary movement and inspect process state for normal control.

## Watching another player (`spectate`)

Built and tested without a game; the first version (free camera) ran live once and the game overrode it; the camera-stack route has not run live. `"spectate": true` opts into watching another nearby player's delivery
in group play (no `peer`; requires `others`, `relay`, `game_thread` and `puppet_probe`). No new wire kinds are added:
it follows players already shown by the relay and `otherBodies`.

The game shows the top camera of the local player's camera stack. A live run of the first version (2026-11-22) showed
that writing the porter's own camera does not hold: its third-person component writes it again every frame. The watch
therefore pushes a camera of its own (`game_offsets.md`, "Pushing a camera for the watched player"):

- **Camera stack route (`StackApi`, `PushedCamera`):** when a watch starts the mod finds the local `Player`, reads its
  camera stack (`Player + 0xe8` count, `+0xf0` weak entries), copies the resource of a camera on it that is a plain
  `CameraEntity` below the top, with no parent entity and without the `ThirdPersonPlayerCameraComponent` (never the
porter's camera: a copy of it crashed the game live, its components need the porter as parent), creates one
  camera from it through the same signature-checked creator the shown bodies use, at the follow pose, and pushes it on
  top with the game's ActivateCamera (`0x23c3070`, blend 0). Nobody else moves that camera; the mod writes it 4.5 m
  behind and above the watched body every tick and frame. Every stop path (Esc, the player leaving range, his body
  removed, private room, a local event, a world change, the game's own camera pushed over it, the camera driven by the
  game, a write failure, shutdown) pops exactly that camera with DeactivateCamera (`0x23c4b30`): the stack is read again
  first, and the pop happens only while the player is still a local player, the stack holds the camera and it is still
  the mod's entity (class, resource reference, mode byte 0). A camera of the game is never popped, and the mod never
  holds two. The entity is then removed (queued on the game thread only; a shutdown elsewhere pops and leaves the
  entity to the game). A push that does not leave the camera on top is undone at once.
- **Camera sources, in order:** a plain camera on the stack below the top (none in play so far), then the camera
  resource the game keeps in its system assets (`GameLibSystemAssets` `+0xc8`, which the game itself turns into an
  unparented camera; live it is the flyover camera's resource with no component resources, making a
  `FlyoverCameraEntity` that only the mod moves), accepted only when its component resources hold no third-person one
  (a flyover resource only with none). The camera made must be a
  `CameraEntity` with mode 0, no parent and no third-person component.
- **Live (gn111):** the stack route works: the pushed `FlyoverCameraEntity` sat on top (stack depth 2), followed 4.5 m
  behind the watched body with no override, and the stop popped it once and restored the porter's camera and input.
  The smoke's scripted Esc reached the game there (the pad script's keys go to the game through `mod_pad` as raw input,
  past the `WH_GETMESSAGE` hold-back), opened the pause menu, the others code hid every body for that event and the
  watch stopped as "target body about to be removed"; the menu then refused the next watch. Since then the pad
  script's keys, mouse and pad buttons are held back from the game too while a watch runs (`ScriptedHold`), and a key
  still down when the watch ends stays away from the game until released; the mod still reads them (Esc ends the
  watch). A remade body of the watched player (a new live, visible entity) is followed instead of ending the watch
  (status `retargets`).
- **A refused push ends the watch:** when the stack route refuses (`push_refusal`, in play today "no plain camera to
  copy"), the watch ends at once before any game call: input goes back, the porter's camera is never written, the
  notice says the game keeps its own camera, and `cameraOverridden()` is set, so the roster's watch shows the map
  marker for that player. Only when the native stack API is unavailable (pinned code differs, or the fake world) does
  the old free-follow write on the porter's camera run; the game overrides it and the detection below stops it.

- **Entry points:** `Runtime::spectateWatch(uint64_t relayId, const std::string& name)` / `spectateStop()` for the
  player list (`group_roster`) watch action, and the stamped lab command file `puppet.spectate` beside `mod.json`:
  - `spectate <relay id> <stamp>` — start watching that nearby player (1..15 digits, never self or absent)
  - `spectate stop <stamp>`, `spectate 0 <stamp>`, `stop <stamp>` or `esc <stamp>` — return camera to own porter
  - `orbit <dx> <dy> <stamp>` — apply relative orbit deltas (clamped to ±2000)
- **With the player list:** while `group_roster` watches a nearby player (O held, `[` or `]`), the free camera follows
  him and his HUD marker is left out; letting go of O or Esc ends both. A far player (from the map list), one the
  controller refuses, or one for whom the game kept its own camera over the free one (`cameraOverridden`) stays on the
  HUD marker for the rest of that watch (`roster::watchView`, unit-tested with mutant `ROSTER_VIEW`). While the camera
  watches, the list's own keys are read directly so holding O keeps it; the other features' keys stay held back.
- **Camera placement (`spectate.h`):** locates the unique `CameraEntity` direct child of the local porter (vtable
  `0x3d198e8`, parent back-link `+0x70 == porter`), saves its resting `WorldTransform`, and writes a right-handed Z-up
  follow transform (4.5 m behind and above `feet + (0, 0, 1.45)`, pitch clamped to `[-0.35, 1.15]` rad) every game-thread
  tick and frame (`mod_game_thread_frame`) via signature-checked `Entity_ExportedSetWorldTransform` (`0x2361ea0`).
  While active, `body_hide_metres` does not hide the watched player's body.
- **Local porter freeze and Esc return:** a `WH_GETMESSAGE` hook holds back keyboard and mouse button-downs/moves from
  the game (all key-up and mouse button-up messages pass through so held inputs release cleanly), extracts mouse deltas
  for orbiting and `Esc` to exit, and suppresses mod hotkeys (`modKey`) while spectating. Pressing `Esc` immediately
  restores the saved camera transform and gives input back. (XInput gamepad suppression is not hooked in `mod.dll`.)
- **Never left on a removed body:** `beforeRemove` releases and restores the camera **before** `otherBodies->drive`
  removes a leaving body; spectating also ends and restores immediately on target hidden/stale/body-changed, local game
  event/cutscene/menu/death/caught/chat, camera identity loss, or shutdown. On a world reload (porter entity changed),
  input is released without writing to the old camera address.

- **The game's camera wins (free fallback, and kept on the stack route):** the game shows the top camera of the player's camera stack and builds the view from that
  camera's own transform, and the porter's `ThirdPersonPlayerCameraComponent` writes that transform during its update
  (`game_offsets.md`, "How the game picks the camera it shows"). Whether it does so after the mod's write on every
  frame is not known before a live run, so each tick the mod reads the camera back; when the game moved it away from
  the mod's last write on 10 ticks running (half a second), spectating stops with `last_reason` "camera driven by the
  game", input goes back to the player, and `Runtime::spectateCameraOverridden()` tells the roster to fall back to its
  map marker.

Status JSON reports `spectate` (`on`, `ready`, `active`, `input_held`, `target`, `target_body`, `target_name`, `writes`,
`starts`, `stops`, `refusals`, `camera_overridden`, `last_reason`) and, for the camera stack: `stack_ready` (the native
stack API passed its checks), `route` (`stack`, `free` or empty when idle), `pushed` (a camera of the mod's is held),
`camera` (the camera entity in use: the pushed one on the stack route), `stack_depth` and `stack_top` (the stack as last
read on the game thread), `pushes`, `pops`, `pop_skipped` (stops where the camera was no longer there to pop) and
`push_refusal`, and `retargets` (the watched player's body remade and followed).

Game-free checks: `spectate_test.cpp` (fake memory camera discovery/verification, geometry, pitch clamp, finite guard,
command parser, full controller lifecycle, target switching preserving original saved camera, pre-removal, body change,
local gate, world reload, the game overriding the camera; the stack read, the component lookup, the plain-camera choice, and
the push/pop bookkeeping: pushed once and only when on top, popped exactly once on every stop path, never a camera of the
game, nothing popped once the camera went with the world) with 35 mutants (`SPECTATE_*`), config mutant `CONFIG_SPECTATE` in `unit.cpp`, and
`test_spectate_group.py` through the real `coop-world` broadcast relay (asserting fake-memory `CameraEntity` writes,
following, orbiting, Esc restore, body-removal fallback, game-event fallback, and key hold-back) with two mutant builds
(`fake-spectate-gone.so`, `fake-spectate-keys.so`).

Live 2026-11-22 (gn63): the stack held only the porter's camera, the first version copied it and the game crashed;
the route now refuses then (`push_refusal` "no plain camera to copy", free fallback). The probe gn68 found no camera
to copy in play: the stack holds only the porter's camera (its third-person component is the DS subclass; both type
records are checked) and the player has no game camera of its own; gn72: the porter camera's resource carries the DS
third-person component resource and the DS porter parameter block is empty. The watch therefore always refuses in play
and the roster shows the map marker (`game_offsets.md`, "Where this leaves the watch": what is missing). Unknown: whether a plain camera
is ever on the stack in play, that the copied camera is moved by nothing but the mod, and how streaming
and the audio listener follow a camera away from the porter.

## Death animation for other players (`others_death_pose`)

Built and tested without a game; the first live run (2026-11-22) showed no death (below, fixed since; not run live
again). `"others_death_pose": true` opts into a staged death, lying, and
respawn transition for other players' shown bodies in group play (no `peer`, requires `puppet_probe` and `others`;
off by default and not written by the launcher). No new wire kinds are used: it reacts to the existing `ds::Down`
presence flag.

Without `others_death_pose`, a downed player's body snaps onto its back in a single frame with `Temporary_Bool0 = 1`
already set (skipping the game's collapse sub-state) and snaps upright as soon as `ds::Down` clears. With
`others_death_pose`, `mod/death_pose.h` (`Tracker`) drives each downed player through:

1. **Collapsing** (`CollapseDelayMs = 300` hold, then `CollapseMs = 1200` ease-in pitch via `laidProgress`): locks the
   collapse anchor at the last upright transform and drives `DeadPoseBit | DeadCollapseBit` (`1u<<28`, internal only)
   so `Double::drive()` sets `Is_Dead = 1, Temporary_Bool0 = 0` with a single `Action_Rewind` pulse.
2. **Lying**: clears `DeadCollapseBit` so `Double::drive()` sets `Temporary_Bool0 = 1` without a second rewind,
   holding the body flat at the locked collapse anchor (ignoring drift while down). A player first seen already dead
   starts directly in `Lying`.
3. **Respawning**: when `ds::Down` clears, hides the body (`goal = nullptr`) for `RespawnHideMs = 500` ms (counting
   any time already hidden in the Seam), then shows the body upright at the player's live position.

A real death is a game event on the dying player's side (his death camera, then the Seam), and every game marks its
presence `ds::PrivateRoom` during an event, which hides him from the others; his `ds::Down` (`vitals.h`, raised after
0.4 s of the dead state) arrives only after that. In a live run with two real copies (2026-11-22) the watcher therefore
never saw him visible and down at once and logged no `DEATH` line. So a player who is hidden here but still connected
and whose presence says `ds::Down` is dying in his own event (`deathpose::privateDown`): if he was seen alive within
`SeenRecentMs = 10000`, the collapse starts where he was last seen, or at his presence's spot when that is within
`NearMetres = 10` horizontally (a fall ends below the last sighting), and the body lies there until `ds::Down` clears,
however far his presence goes in the Seam. When it clears while he is still in his event (the respawn cutscene), the
body goes to Respawning (hidden) and comes back upright when he is seen again. A player whose link is lost while dead
goes to `hidden_dead`. Nothing is shown while the watcher's own game loads or plays a cutscene.

Back alive, the body mirrors the player's own animation controls again, and his own porter keeps the dead state's
`Temporary_Bool0` held after a respawn (live 2026-11-22: the body came back alive with it set). That control is masked
out of his mirrored sample after a death until his sample shows it released; from then on it is mirrored as sent. The
mod's own pose writes (`Is_Dead`, `Temporary_Bool0`) are cleared whenever the body is hidden or released.

The dying player needs no setting beyond group play: `ds::Down` is in every porter's presence (`vitals.h`, read with
`game_thread` and `puppet_probe`); `partner_vitals` and `group_signals` are not involved. Only the watcher needs
`others_death_pose` (and `partner_poses` for the game's dead pose on the body).

Logs `DEATH player <id> collapsing|lying|hidden_dead|respawning|alive`; `mod_status` reports `death_pose`
(`on`, `collapses`, `respawns`, `stages`).

Game-free checks: `death_pose_test.cpp` (13 `DEATHPOSE_*` mutants; `DEATHPOSE_PRIVATE` ignores a death in the player's
own event, `DEATHPOSE_PRIVATE_ANCHOR` lays the body at his Seam position, `DEATHPOSE_RESIDUE` mirrors the left-over
`Temporary_Bool0`), `unit.cpp` (`CONFIG_OTHERS_DEATH_POSE`), and
`test_death_photo_group.py` through the real `coop-world` (with mutant `fake-death-pose-off.so`; its `death_in_event`
property starts the dying game's event before its `ds::Down`, as live, and fails on a build without `privateDown`). Unknown until a live
run: how `DSPlayerAKukanEntity` animates `Is_Dead = 1, Temporary_Bool0 = 0` + `Action_Rewind` without a ragdoll
component, and whether `laidProgress`'s pitch/lift aligns cleanly with that clip on sloped ground.

## Photo mode with others

Built and tested without a game; not run live. While the game's Photo Mode page (`EDSUIMenuPageId::PhotoModeMenu`,
slot 16; `mod/ui.h`) is open outside loading, cutscenes, or the private room, `mod/photo_mode.h` (`Guard`) keeps
existing other players' bodies posed and intact:

- Freezes existing other bodies (`Want::freeze = true`) so `Double::drive()` does not write moving targets into a
  paused `FixedPositionMover` (which would otherwise fail `atTarget` and permanently yield the body).
- Keeps shown bodies, gear copies, carried case meshes, vehicles, and carts intact even if `IsStoppingGameEvent`
  returns true during Photo Mode, and suppresses `ds::PrivateRoom` on local presence.
- Holds the last valid local world position for relay `HELLO` if `PoseReader` flickers unavailable while paused,
  preventing relay timeouts or `LEAVE` churn.
- Grants `ResumeGraceMs = 3000` ms on exit: sets `Double::resumeGrace(true)` so resumed bodies do not false-yield on
  the first ticks back, and holds frozen bodies and their gear until fresh presence arrives.

Logs `PHOTO mode on: freezing N other bodies` and `PHOTO mode off: resuming other bodies (grace 3000 ms)`;
`mod_status` reports `photo_mode` (`paused`, `grace`, `pauses`, `frozen`, `kept_pause`, `kept_grace`).

Game-free checks: `photo_mode_test.cpp` (9 `PHOTOMODE_*` mutants), `double_test.cpp` (`GRACE` mutant),
`others_test.cpp`, and `test_death_photo_group.py` through the real `coop-world` (with mutant `fake-photo-hides.so`).
Static findings and the live verification checklist are in `game_offsets.md` ("Other players' death animation and
Photo Mode").
