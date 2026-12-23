# Testing

How the mod is tested without the game and with it: the sandbox, the Windows verifier, stand-in players, test reloads,
the per-process live test commands, and what the game-free suites of the core, launcher and server check. For
contributors.

- [Hot reload](#hot-reload)
- [Reproduce in the sandbox](#reproduce-in-the-sandbox)
- [Ordered Windows verifier commands](#ordered-windows-verifier-commands)
- [Many stand-in players for a relay (`coop-swarm`)](#many-stand-in-players-for-a-relay-coop-swarm)
- [Many bodies (`crowd N`)](#many-bodies-crowd-n)
- [Live test commands (per process, stamp-guarded)](#live-test-commands-per-process-stamp-guarded)
- [Two copies on one PC (tools/dskit)](#two-copies-on-one-pc-toolsdskit)
- [Game-free suites of the core, launcher and server](#game-free-suites-of-the-core-launcher-and-server)

## Hot reload

For lab work with `puppet_probe` (spawns, bosses, Strandbox), use the feature module: `mod.dll` stays loaded and
`reload` replaces only `modfeat.dll` in the running game ([design](../design/hot-reload.md)). The reload of the whole
`mod.dll` (the `COOP_MOD_HOT_RELOAD` test builds of the proxy and the mod) was removed on 2026-12-07: it refused every
config a player or the launcher uses, and the feature module replaced it.

## Reproduce in the sandbox

From the repository root, with the existing compiler installations:

```sh
make -C mod test all
python3 -B -m unittest discover -s tests
make -C core test
make -C redirect test all
```

`make -C mod test` includes `mutant-audit` (`mod/mutant_audit.py`): every `MUTANT_*` guard in the mod's sources must be run by
`make -n -B test` (a name after `&& echo` in a recipe is an echo argument and does not count), and every mutant a
Makefile names must be reachable from it. A guard that is not run yet is listed in `mod/mutant_audit_known.txt`; the file
only shrinks (a listed guard that now runs fails the audit). `test_mutant_audit.py` shows the audit catches an unlisted guard.

It also includes `layout-audit` (`mod/layout_audit.py`): the game's globals, vtables and fields are named once, by the
game's class names, in `mod/gamelayout.h` and `mod/bt_layout.h`. The audit counts the raw hex addresses and offsets in each
non-test `mod/*.cpp` and the copies of a layout global written anywhere else in `mod/`, and fails when a count rises above
`mod/layout_audit_baseline.json`. Name a new address or field in the layout headers instead; after removing raw ones,
`python3 mod/layout_audit.py --update` lowers the baseline (it refuses to raise it). `test_layout_audit.py` covers the counting.

And `codepatch-test` (`mod/codepatch.h`): every byte the mod writes over the game's code or a read-only table goes through
one table and one Windows writer, in groups applied all or none, with thunks from one arena near the image. The test runs
the groups, the jump encoder and the arena on fake memory with mutants, the Windows writer on the test's own pages
(through Windows interop, skipped without it), and `mod/codepatch_audit.py`, which fails when `VirtualProtect`,
`VirtualAlloc`, `VirtualFree` or `FlushInstructionCache` appears in a non-test `mod/` source other than `codepatch.cpp`
(one allowed use: safecopy's fault handler re-arms a guard page). Patch through `codepatch::Group`, take thunk space from
`codepatch::arena()` and buffers from `codepatch::dataPages()`.

The MinGW **posix** compiler variant is required for std::thread/std::mutex:
`x86_64-w64-mingw32-g++-posix`. The system default win32-thread compiler does not
provide these C++17 types. No compiler or package is installed by these commands.
Ignored build/ contains the production Windows DLL/probe, host libraries/probe, and test-only fake-network libraries. No Windows binary is
executed by `make test`, Python discover or core test. Core test also invokes the
mod tests. Test-only exports exist only with MOD_FAKE_NETWORK; production has no
packet-injection/protection-disabling API.

The sandbox denies socket creation. The two-adapter pairing test (T0) and the real-UDP test (`test-udp`) belonged to the
two-player link and were removed with it on 2026-12-07. Unit tests cover strict config, explicit unknown provider
behaviour and synthetic signature scans; the relay and broadcast suites below cover the transport group play uses.

## Ordered Windows verifier commands

The two-process Windows verifier (two `mod_probe.exe` processes pairing over loopback, the mutant DLLs `mod-no-build.dll`
and `mod-no-interpolation.dll`, and the runner `run_mod_probe.py`) tested the two-player link and was retired with it on
2026-12-07. Its results stay in [VERIFICATION.md](../VERIFICATION.md) as history. The rule it enforced still holds for any
run with a real game: hash the real save folders before and after the run; they must not change.

## Many stand-in players for a relay (`coop-swarm`)

`swarm.cpp` (`build/coop-swarm`, `build/coop-swarm.exe`) is K stand-in players in one process for the server's relay:
each says HELLO, walks a circle around a given point and runs the real broadcast client with this mod's wire identity
and posts its name as the mod does (`--mode broadcast`, the only mode; `--mode pairs` was removed in 0.3.5). Each second
it prints the datagrams and bytes each stand-in received and sent on average and how many players it heard from. With `--replay FILE [--with-animation [--with-skeleton]]` the stand-ins walk their circle
at the speed of a recorded player and send their recorded animation samples (a presence log made with the lab option
`record_animation`), each stand-in a share of the recording further on, so a
game shows many differently animated Sams instead of gliding ones (`--with-skeleton` adds the recorded skeleton pose, so a game
with `partner_skeleton` poses every stand-in's body); that has not been run against a game. The
stand-ins also read the animation frames a game sends them and count them. With `--names` (broadcast) it prints at the
end every player near a stand-in with the name they show, read from their name state as `Crowd` reads it. Usage and what it prints:
[verification/server.md](../verification/server.md#stand-in-swarm-tool-coop-swarm); every option is in the comment at the top of
`swarm.cpp`. `world`'s `make test` runs it against the built server. The pure parts (`CircleWalker`,
`AnimationCursor`, `controlsOnly`, `fromWireLong` in `walk.h`) are pinned by `walk_test.cpp` with the mutants
CIRCLE_SPEED, CURSOR_ONCE, CONTROLS_ONLY and WIRE_LONG_ANY.

## Many bodies (`crowd N`)

A lab command.

`crowd <0..200>` in `puppet.double` makes that many bodies around this porter (rings of 6, 12, 18 ...,
2 m apart), each with its own `OwnBody` and `Double`; `crowd 0` removes them. The game is asked for one new body every 300 ms. Every 5 s
the log says `CROWD wanted N made M driving D given up G tick avg .. us worst .. us`. It is an experiment for the
question "how many Sams does one game hold" (STATUS.md, "Many Sams in one game"); nothing of it is on the wire.

Since the others were added (next section) the crowd's bodies are the same `Body` and `Bodies` classes the other
players use (`others.h`); only where they stand and what animates them is the crowd's own. Two things differ from the
code that ran live on 2026-11-16 and have not run live: after a load the bodies are made again one every 300 ms
instead of all in one tick, and a crowd with nowhere to stand (no readable porter) waits hidden.

## Live test commands (per process, stamp-guarded)

Each command is a file in the mod folder. The mod consumes it and accepts it only for this process
(`<run stamp>` = `<pid>-<process creation time, 16 hex digits>`, the stem of the mod log).

- `puppet.double`: `crowd <0..200> <stamp>` (see Many bodies above). Requires `puppet_probe`. The other verbs (`echo`,
  `lead`, `peer`, `off`, `still`, `own`) went with the two-player link.
- `pad.script`: a virtual gamepad, keyboard and mouse script (`pad.h`), requires `virtual_pad` and `COOP_VIRTUAL_PAD=1`.
  The game never polls the gamepad; the keyboard and mouse steps (`key`, `tap`, `mouse`, `click`) drive it without
  the window focus. The mod's own keys (like, ping) follow the script's keys too.
  `waitui STATE MS` waits until the game shows STATE and goes on at once; when it never does, the script stops and
  the log says `PAD script FAILED: waitui STATE not there after MS ms (UI state: ...)`.
- `puppet.ui` (which screen the game shows, `ui.h`, read-only): with `virtual_pad` on the mod logs `UI state: ...` on
  every change (looked at four times a second): a kind (`gameplay paused menu cutscene loading busy frontend unknown`),
  the game's own state flags by name, the open menu page (`slot:name`, `none`, `unknown`) and `item=unknown`, then
  which screen and element: `menu=` the cuff and terminal menu's sub-page (`Top`, `Mission`, `Preparation`...; `-` on
  other pages), `focus=` the focused element's resource name with its list index (`lst_item#2`) and `text="..."` the
  texts shown in it, `dialog=` the open in-page dialog's name with `dialogtext="..."` (`none` without one); texts are
  joined by `|`, each field is `unknown` when it could not be read. `waitui` takes `menu:NAME`, `focus:NAME` and
  `dialog:NAME` (also `none` and `any`) as terms. `state <stamp>` writes the line now, `on <stamp>` / `off <stamp>`
  switch the change log without `virtual_pad`, `dump <stamp>` writes the menu objects and both focus paths by name for
  research (game_offsets.md, "Which screen is up" and "The focused element", with the live checklist; the menu, focus
  and dialog fields are not confirmed in a running game yet).
- `puppet.handin` (hand-in command gate, `handin_gate.h`, off by default; requires `puppet_probe` and verified
  game-thread dispatch): `trace on <stamp>` / `trace off <stamp>` trace page lifetime, consumed commands, batch
  choices and unit indexes/flags, and changes to `H+0x22`. Turning trace on clears pending blocks and passes every
  command until an explicit block request (the player rule `story_early_finish`, when on, decides then). `block N <stamp>`
  replaces the next N complete batch confirms with native Back (`N=0..1000`, zero clears the counter); partial and
  unknown batches pass without using the counter. `state <stamp>` reads state without installing a hook. Turning
  trace off and setting the counter to zero removes the hook. Logs start with `HANDIN`, are limited to 32 lines/s
  with a suppression count, and report `input=unknown`: this command boundary does not identify keyboard/mouse.
  Game-free coverage: `make -C mod handin-gate-test` (fake memory and matching mutants), `handin-windows-test`
  (cross compilation), `handin-menu-test` (the debug menu posts the same stamped verbs). Live checks still needed:
  Back and retry from both native states; held keyboard/mouse
  confirms; mixed orders; unchanged cargo, story and rewards after Back; page destruction, load and quit.
- `puppet.marker` (map markers, `marker.h`, OFF until armed; needs `puppet_probe`): `on <stamp>` arms pings on V; `off <stamp>` removes the mod's
  markers; `ping <stamp>` pings at the porter's position (group 3); `key <virtual-key code> <stamp>` changes the ping key (0 = none). Log lines start with `MARKER`.
- `puppet.gear`: `on <stamp>` copies the porter's visible gear onto the own body (`own` mode), `off <stamp>` removes
  it (`gear.h`).
- `puppet.body`: `create <stamp>` asks the engine for a second Sam from the double's resource, 3 m to the porter's side,
  and logs what the request produces (`BODY ...` lines); `remove <stamp>` removes it (`body.h`, an experiment).
- `puppet.ride` (lab tests of a drawn vehicle, `ride.h`): `on <stamp>` / `off <stamp>` (off removes it);
  `lead K <stamp>` draws vehicle kind K (1 motorbike, 2 truck) 8 m ahead of this porter as if another player rode it;
  `park <stamp>` stops the lead vehicle where it is; `rider <stamp>` toggles hiding the body while its vehicle is drawn;
  `goto X Y Z <stamp>` moves this porter with the game's player teleport (game axes; it lands on the topmost surface,
  so indoor targets end up on the roof).
- `puppet.vehicle`: `read <stamp>` logs one read-only vehicle observation; `watch <stamp>` logs at most four a second
  for 60 seconds (240 observations); `off <stamp>` stops it. Requires the ordinary `provider:"game"` and `logging:true`,
  with the pinned `discovery_sha256`. It works with either `self_tick` or the guarded `game_thread` callback and needs
  no vehicle config key, environment variable or `puppet_probe`. It starts disabled and never creates or moves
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

## Two copies on one PC (tools/dskit)

`tools/dskit` runs two or three disposable copies of the game with the mod on one Windows PC from WSL: it deploys the
build, starts and drives the copies without the desktop, reads the mod log and the game's memory, and runs the live
regressions (`dskit smoke NAME TAG`, `dskit prepush TAG`), probes, warm sessions and hot reload. The kit needs the game
on Steam, a settings file and the copies; its game-free tests run with `python3 tools/dskit/kit/runtests.py`. Setup,
commands, the list of regressions and safety rules: [tools/dskit/README.md](../../tools/dskit/README.md).

## Game-free suites of the core, launcher and server

What the game-free suites of `core/`, `launcher/` and `world/` check, and the mutants each must kill. Moved from
`core/CORE.md`, `launcher/README.md` and `world/README.md`; measured results and live runs are in
[verification/launcher-proxy.md](../verification/launcher-proxy.md) and
[verification/server.md](../verification/server.md). A path with a folder is from the repository root; a bare file
name is in the folder the section names. Section titles in quotes are those of the documents these paragraphs came
from: [world/README.md](../../world/README.md), [core/CORE.md](../../core/CORE.md),
[launcher/README.md](../../launcher/README.md) and [mod/README.md](../../mod/README.md) list where each is now.

`make test` at the repository root runs every suite. On plain Linux the tests that start Windows programs through
WSL interop are skipped. The GitHub Actions workflow (`.github/workflows/ci.yml`, split into the same groups) is turned
off for now; maintainers run the suite locally. Setup and requirements:
[CONTRIBUTING.md](../../CONTRIBUTING.md#building-and-testing-without-the-game).

### Core (`core/`)

**Protocol 1 codec** (`make -C core test`).
`tests/test.cpp` has parser/clamp/boundary tests, the vehicle fields, the cargo event codec, the story-progress codec,
sampling, and 500 fixed seeds (1..500) of structured byte mutations (`coopfuzz`, from the hub): random datagrams and
checksum-correct structured mutations exercise parsing; sanitizer builds run the same workload. The handshake, clock and
lossy-session tests belonged to the `ds::Core` class and went with it on 2026-12-07.

`tests/run.py` runs clean, then each mutant independently and requires exit 1 **and its named oracle**, so a crash or
unrelated failure is insufficient. Mutants cover version, range validation, build, magic, checksum, reserved fields,
time, floor snapping, extrapolation, staleness, lengths, kinds, roles, local finite clamps and NaN/infinity rejection
and the vehicle fields.

**Relay envelope.**
`make -C core relay-test` (part of `make test`): `tests/relay.cpp` pins the layout byte for byte, sends every message
through the wire and back, refuses every sample cut short at each length or one byte longer, each bad field, and
40,000 damaged datagrams and the retired types 5 and 6 (the player's side is `core/broadcast_client.*`, tested by
`make -C core broadcast-test`). Four mutants must fail it: `RELAY_WIRE_VERSION`, `RELAY_WIRE_LENGTH`,
`RELAY_WIRE_RANGE`, `RELAY_WIRE_TEXT`. The server's side and
both sides together are tested in `world/` ([Server](#server-world)).

**Broadcast envelope.**
`make -C core broadcast-test` (part of `make test`): `tests/broadcast.cpp` pins the layout byte for byte, sends every
message through the wire and back, refuses every sample cut short at each length, one byte longer, with another
magic, version, type or reserved byte, each bad field (a choice of who is shown above 2 among them), and 40,000 damaged
datagrams; then it drives a `Client` with
hand-made server messages: the clock (symmetric and slow round trips, a WELCOME for a HELLO never sent), the roster, a
new stream, silence, a refusal for the build; entries in order, repeated, older, with a stamp far from the server's
clock, from a stranger, several sources in one FRAME, impossible motion and the fresh baseline, teleports; state
complete in one SHARE, a gap repaired by FETCH, empty kinds, a late older SHARE and an entry of an older generation
(no FETCH), its own state versioned and sent again; what it publishes (rate, stamps, the presence the core's encoder
gives, gated, the teleport flag once, animation pulses merged; the choice of who is shown in every HELLO); and
interpolation over the lossy link above; the fight channel: every type through the wire and back, byte for byte, each
bad field refused (a status above 11 among them), and an owner and a visitor driven by hand-made STATUS and DELIVER
(the keep and the join repeated until answered, posts only in a role, a visitor's report taken by the owner once per
version, another fight's state, another visitor's report and an older version not taken by a visitor, a visit ended by
the owner, by a refusal and by silence); bug marks: MARK and MARKED byte for byte, mark 0, player 0, a reserved byte
and a longer datagram refused, the player's side sending nothing offline, one in 2 s and 30 an hour, then one more an
hour after the first, and taking a MARKED only from a player in the roster, with their name, at most 64 kept; pings and
likes: SIGNAL and SIGNALLED byte for byte, serial 0, player 0, kind 0 and 3, a ping naming somebody, a like naming nobody
or its sender, a reserved byte, a place beyond 100 km and a longer datagram refused, the player's side sending nothing
offline or invalid, one in 500 ms and 20 a minute, then one more a minute after the first, and taking a SIGNALLED only
from a player in the roster, a like only for this player, at most 64 kept.
Twenty-seven mutants must fail it: `BCAST_WIRE_VERSION`, `BCAST_WIRE_LENGTH`, `BCAST_WIRE_RANGE`, `BCAST_WIRE_FRAME`,
`BCAST_CLIENT_STRANGER`, `BCAST_CLIENT_ORDER`, `BCAST_CLIENT_CLOCK`, `BCAST_CLIENT_GAP`, `BCAST_CLIENT_STALE_STATE`,
`BCAST_CLIENT_TELEPORT`, `BCAST_CLIENT_SPEED`, `BCAST_CLIENT_REBASE`, `BCAST_CLIENT_RESEND`, `BCAST_CLIENT_DELAY` (it
fails the 200 ms case without loss: p95 0.06 m, shown past the newest sample 81 % of the time), `BCAST_CLIENT_ROSE`,
`BCAST_CLIENT_STREAM`, `BCAST_CLIENT_JUMP`, `BCAST_WIRE_SHOW`, `BCAST_WIRE_FIGHT`, `BCAST_CLIENT_FIGHT_SOURCE`,
`BCAST_CLIENT_FIGHT_ORDER`, `BCAST_WIRE_MARK`, `BCAST_CLIENT_MARK_RATE`, `BCAST_CLIENT_MARK_STRANGER`, `BCAST_WIRE_SIGNAL`,
`BCAST_CLIENT_SIGNAL_RATE`, `BCAST_CLIENT_SIGNAL_TARGET`, `BCAST_STATS_ALONE` (presence alone only with `soloPresence`, and no animation). The server's side and both sides together are tested in `world/` ([Server](#server-world)).

**Sealed envelope framing and replay window.**
`make -C core seal-test` (part of `make test`): `tests/seal.cpp` pins the 20-byte version 4 header of every kind (INIT,
REPLY, DATA, REFUSE), round-trips DATA with 1..1200-byte inner datagrams up to the 1236-byte limit, refuses every cut
below the minimum and every extension of a fixed-size frame, bad magic, version, kind, flags, a DATA counter of 0 or
2^63 and above, a nonzero handshake counter, and 30,000 damaged datagrams; then it runs the transport-security design's
replay table with its exact reasons (duplicate, old, zero, limit), checks that a jump of 1024 or more clears the window
and that the order is check, authenticate, mark (a forged huge counter that fails authentication changes nothing), and
compares 20,000 random-order decisions against a simple set. Framing only: the body and tag are opaque, so changed
ciphertext is still a well-formed frame; the AEAD is in `handshake.h`. Fourteen mutants must fail it: `SEAL_MAGIC`,
`SEAL_VERSION`, `SEAL_KIND`, `SEAL_FLAGS`, `SEAL_TRUNCATE`, `SEAL_OVERSIZE`, `SEAL_COUNTER_ZERO`,
`SEAL_COUNTER_LIMIT`, `SEAL_HANDSHAKE_COUNTER`, `SEAL_WINDOW_NONE`, `SEAL_WINDOW_EDGE`, `SEAL_WINDOW_CLEAR`,
`SEAL_WINDOW_DUPLICATE`, `SEAL_WINDOW_MARK_FIRST`.

**Handshake key schedule.**
`make -C core keyschedule-test` (part of `make test`): `tests/keyschedule.cpp` checks the vendored Monocypher against
the RFC 7748 X25519 vectors (sections 5.2 and 6.1) and RFC 7693's BLAKE2b-512 of `abc`, then runs the transport-
security design's Appendix A schedule through both roles. The values pinned are the protocol name's `ck0`, the
transcript hash after the server's static public key, the hash after the INIT header and `E`, `k1`, the hash after
`c1`, the hash after the REPLY header and `F`, `k2`, the hash after `c2`, and the session keys `c2s` and `s2c`; both
roles must produce the same chain, transcript and session keys. `c1` and `c2` enter as the appendix's transcript
bytes: the AEAD that produces and authenticates them lives in `handshake.h`, so this suite treats them as transcript
bytes and does not check their tags. It
refuses an all-zero or low-order point (a zero X25519 result), a static or ephemeral key that does not match the
handshake, a header that is not the expected INIT or REPLY header, a ciphertext of the wrong size, a step out of order
and a changed ciphertext (the final keys move), and checks that `Secret`, `SessionKeys` and a destroyed `Handshake`
wipe their secret bytes. Seven mutants must fail it: `HS_ZERO_SHARED`, `HS_KEYS_SWAPPED`, `HS_HEADER`, `HS_SIZE`,
`HS_PHASE`, `HS_NO_HEADER`, `HS_NO_CIPHERTEXT`. The design fixes neither rekeying nor how `--link-key` is mixed into
server links, so both are absent.

**Handshake plaintexts and AEAD.**
`make -C core handshake-test` (part of `make test`): `tests/handshake.cpp` pins the transport-security design's
Appendix A P1 and P2 bytes and seals/opens them with the vendored XChaCha20-Poly1305, reproducing `c1`, `c2` and the
first DATA datagram exactly; the full handshake runs through both roles and both sides derive the appendix's `c2s`
and `s2c`. The nonce is the counter little endian then 16 zero bytes and the associated data is the transcript `h`
(the 20-byte header for DATA), so a changed counter, header, transcript or direction fails. Authentication precedes
interpretation: every byte of `INIT` and `REPLY` flipped in turn is refused as `Auth` and leaves the handshake (chain,
handshake key, transcript, phase) and the caller's output unchanged; a valid tag over a malformed P1/P2 (nonzero
padding, unknown role) is refused as `Plaintext` and also does not advance. Wrong sizes, wrong phases and
0..1200-byte plaintext round trips at the 1236-byte limit are covered; a failed open wipes its output and a decoded
P1's token can be wiped. Twelve mutants must fail it: `HS_AUTH_SKIP`, `HS_NO_WIPE_ON_FAIL`, `HS_NONCE_COUNTER`,
`HS_AAD_NONE`, `HS_P1_SIZE`, `HS_P1_PADDING`, `HS_P1_ROLE`, `HS_P2_SIZE`, `HS_P2_PADDING`,
`HS_OPEN_ADVANCE_ON_FAIL`, `HS_CIPHER_SIZE`, `HS_NO_P1_WIPE`. The decoder checks only the fixed layout, zero padding
and the role; clock windows, token policy, build/protocol pinning and session limits are server policy and absent.

**Authenticated DATA datagrams and the session replay window.**
`make -C core session-test` (part of `make test`): `tests/session.cpp` builds a session from the Appendix A handshake
and reproduces the first DATA datagram byte for byte, then the server's first answer in the other direction. It pins
the direction's key (a datagram sealed by one side does not open at that side), the receiver's session index (a frame
naming another session is refused before the tag), the exact inner and frame lengths (1..1200 inner, 37..1236 total),
the counter limits (0, 2^63 and above refused; the largest counter usable once; a counter is recorded when sealed and
never reused), the replay window and reordering, and that the tag is checked before the window moves (a forged huge
counter does not lock the sender out). Every byte of a DATA datagram flipped in turn, and one-byte cuts and
extensions, are refused without moving the window; the 20-byte header is associated data, a failed open wipes its
output, and an unestablished session is refused. Ten mutants must fail it: `SEALED_READY`, `SEALED_LENGTH`, `SEALED_KIND`,
`SEALED_INDEX`, `SEALED_DIRECTION`, `SEALED_AAD_NONE`, `SEALED_COUNTER`, `SEALED_NONCE_REUSE`, `SEALED_REPLAY_NONE`,
`SEALED_REPLAY_MARK_FIRST`. Clock, trust, session limits, roaming and rekeying are policy and absent.

**Server dispatcher for version 4.**
`make -C core dispatch-test` (part of `make test`): `tests/dispatch.cpp` drives `dispatch.h`, the socket-free server
side of the sealed transport, with an injected clock, RNG and credential validator. The transport-security design's
Appendix A handshake and first DATA datagram pass through it byte for byte: the client's INIT is the appendix's, the
dispatcher's REPLY is the appendix's (same `E`, `F`, `c1`, `c2`, P2 fields and index) and the client's first sealed
DATA opens and is delivered as the appendix's inner bytes. The suite then covers the lifecycle: a pending session
becomes live at its first authenticated DATA; 1..1200-byte inner datagrams round trip and a 1237-byte frame is
refused; malformed frames are dropped and counted, and REPLY/REFUSE are the wrong kind for a server; the 60-second
clock window accepts both edges and answers a stale or future INIT with a 32-byte REFUSE
carrying the server's time; a changed `c1` tag never reaches the credential validator, establishes no session and
fills no cache, and a valid tag over an invalid P1 (nonzero padding, unknown role) or player id 0 is refused before
the credential; an INIT with index 0 is refused; a refused credential gets silence; a replayed INIT is refused by the
bounded client-key cache, which expires on time; a second INIT for the same player answers `in use` and a full table
answers `full`; server indexes are nonzero and distinct; pending and live sessions expire on their separate timers;
DATA with a bad tag, an unknown index, a cut or extension is dropped, a forged huge counter does not move the replay
window, a replay is refused, out-of-order counters inside the window are delivered, and the source address is
reported with each delivery without an inbound roaming decision. A response returned through `sendData` is sealed
with the session's s2c key and its next counter, and only to the address of the session's first authenticated DATA;
the client opens it, a replayed copy is refused, a missing/expired session, another address and a payload that does
not seal produce no datagram at all (never plaintext). Twenty-four mutants must fail it: `DISPATCH_PARSE`,
`DISPATCH_KIND`, `DISPATCH_CLOCK`, `DISPATCH_CLOCK_FUTURE`, `DISPATCH_CACHE`, `DISPATCH_CACHE_FIRST`,
`DISPATCH_CACHE_EXPIRY`, `DISPATCH_TOKEN`, `DISPATCH_VALIDATE_BEFORE_AUTH`, `DISPATCH_PLAYER_ZERO`,
`DISPATCH_INIT_INDEX_ZERO`, `DISPATCH_DATA_AUTH`, `DISPATCH_SESSION_CAP`, `DISPATCH_DUPLICATE`,
`DISPATCH_PENDING_TTL`, `DISPATCH_LIVE_TTL`, `DISPATCH_LIVE_ON_DATA`, `DISPATCH_INDEX_ZERO`, `DISPATCH_REFUSE_TIME`,
`DISPATCH_REPLY_INDEX`, `DISPATCH_SEND_NO_SESSION`, `DISPATCH_SEND_ADDRESS`, `DISPATCH_SEND_PLAINTEXT`,
`DISPATCH_SEND_FAIL_PLAINTEXT`. Trust, build/protocol pinning, invite, HTTP, roaming, rekeying, REFUSE rate limits
and the relay's `--relay-secure` defaults are not decided here.

**Client transport for version 4.**
`make -C core sealed-client-test` (part of `make test`): `tests/sealed_client.cpp` drives `sealed_client.h`, the
socket-free client counterpart to `dispatch.h`, against the real server dispatcher oracle with injected clock, RNG,
key source, P2 validator and send/deliver hooks. Appendix A INIT, REPLY and first DATA pass byte for byte, followed by
bidirectional sealed DATA. The suite covers bounded pending retries with fresh client indexes and ephemeral keys,
`pendingTimeoutMs`, key source refusal and zero-key refusal, forged REPLYs leaving pending state intact and never
calling `validateP2`, P2 validator refusal and `serverIndex == 0` refusal, REFUSE parsing and forged-REFUSE resistance
(never disrupting Pending or Live), stale/wrong address and stale index refusal, DATA authentication, replay refusal,
out-of-order acceptance and forged-counter lockout resistance, inbound plaintext version 2 refusal, wrapping broadcast
version 2 inner traffic without ever falling back to plaintext (Idle, Pending, oversize/empty, expired, closed), and
session inactivity and P2 lifetime expiry. Twenty-six mutants must fail it: `CLIENT_ADDRESS`, `CLIENT_CLOSE`,
`CLIENT_DATA_AUTH`, `CLIENT_DATA_REPLAY`, `CLIENT_INDEX_ZERO`, `CLIENT_INNER_ENVELOPE`, `CLIENT_KEY_SOURCE`,
`CLIENT_KIND`, `CLIENT_LIFETIME`, `CLIENT_PARSE`, `CLIENT_PENDING_TIMEOUT`, `CLIENT_PLAINTEXT_IN`,
`CLIENT_REFUSE_INDEX`, `CLIENT_REFUSE_STATE`, `CLIENT_REPLY_CORRUPT_PENDING`, `CLIENT_REPLY_INDEX`,
`CLIENT_REPLY_STATE`, `CLIENT_RETRY_CAP`, `CLIENT_RETRY_FRESH`, `CLIENT_SEND_FAIL_PLAINTEXT`,
`CLIENT_SEND_NOT_LIVE`, `CLIENT_SEND_PLAINTEXT`, `CLIENT_SERVER_INDEX_ZERO`, `CLIENT_SESSION_TIMEOUT`,
`CLIENT_VALIDATE_BEFORE_AUTH`, `CLIENT_VALIDATE_P2`. No release flag, key distribution, invite, trust, migration or
gameplay default is decided here.

`make -C core netstats-test` (part of `make test`): `tests/netstats.cpp` pins the rates, the `NET stats` line, the refusal words, the
`link-state.txt` layout and the launcher's 60 s checklist rule ([link-stats.md](../reference/features/link-stats.md)). Six mutants must fail it:
`NETSTATS_REST`, `NETSTATS_WRAP`, `NETSTATS_STALE`, `NETSTATS_REFUSAL`, `NETSTATS_PARSE`, `NETSTATS_SLOW`.

### Launcher (`launcher/`)

```sh
make -C launcher test   # production config round trip, DS codec/URIs, discovery,
                       # lobby packets, startup tickets, backup confinement;
                       # saves: format against independent vectors, install,
                       # copy-in, transfer over a lossy link; test saves:
                       # the pack against its manifest, refusals, use;
                       # fuzzers and mutants
make all               # mod, both proxies, launcher and Windows fixtures
make -C launcher update-test   # update check: versions, release list, checksum, download, staging, 20 mutants
make -C launcher publiclist-test   # public servers list: the directory list against the directory's own check, ping, order, join, hostile servers, 18 mutants; then a real directory and server
make -C launcher padnav-test   # controller navigation: pad mapping, repeat, focus, scenes, on-screen keyboard, 17 mutants
make -C launcher options-text-test   # every control of the launcher window and every launcher.ini key has a plain explanation (read from main.cpp), the text follows the style rules, 11 mutants
```

Saves: `saves_test.cpp` also re-signs files that end after a part word against independent vectors (`VectorTailA`,
`VectorTailB`), and for every tail length after an odd and an even number of words checks that an id 8 bytes longer
changes each byte in a pattern that repeats every 8 bytes up to the last one, that re-signing to another id and back
gives the file, and that re-signing twice is re-signing once. Mutant: `SAVE_TAIL` (the last `n % 8` bytes restart
the key, the rule before 2026-11-24).

Test saves: `testsaves_test.cpp` builds packs from the synthetic saves (`saves_vectors.h`) and checks the list,
an extracted pack, which pack is found, every refusal (each before anything changes, a linked save folder too) and a set used: the co-op saves
moved aside, every checkpoint re-signed for the player, the ordinary saves byte-for-byte unchanged, the exit codes.
It also repairs synthetic damaged checkpoints (every tail length 1..7, files ending after an odd and an even number of
words): a listed one repaired for its own account, a whole one, one that differs elsewhere and a profile never
changed, a repair whose result is not the listed file not made, every co-op account scanned, the damaged file backed
up first, a linked save folder passed over, a second run changing nothing, a listed checkpoint in a pack installed
repaired. `test_testsaves.py` runs it on a pack made by `tools/make_test_saves.py`. Mutants: `TESTSAVES_HASH` (a
file that does not match its SHA-256 used), `TESTSAVES_PATH` (a listed file that is not a checkpoint taken), `TESTSAVES_EXTRA` (an
unlisted file in the pack taken), `TESTSAVES_RESIGN` (installed without re-signing), `TESTSAVES_BACKUP` (the co-op
saves deleted, not moved aside), `TESTSAVES_ORDINARY` (installed into the ordinary saves), `TESTSAVES_RUNNING` (used
while the game runs), `REPAIR_ANY` (any checkpoint changed, not only a listed one), `REPAIR_UNVERIFIED` (the result
not checked against the listed file), `REPAIR_NO_BACKUP` (no copy of the damaged file kept), `REPAIR_LINKS` (linked
save folders followed), `REPAIR_INSTALL` (a listed checkpoint installed as it is).

`test_group.py` (part of `make -C launcher test`) starts the built `openstrand-server` with exactly the command line the
launcher makes for a group, signs in at the addresses the launcher writes for the host and for a joiner on the same
PC (two players), and lets three stand-in players (`coop-swarm`) holding the key and session of the launcher's mod
config meet through the relay; another key is not answered. Group mutants: `GROUP_PEERS` (the proxy lists a peer instead of the server), `GROUP_NO_RELAY`, `GROUP_KEY` (the
games' key is not the server's), `GROUP_ID` (a player number the config refuses), `GROUP_ROUTE` (a route that did not
answer), `GROUP_INVITE_KIND` (a group invite taken for a lobby invite), `GROUP_SAME_PC`, `DIAG_GROUP_KEY`, `GROUP_POLICY`
(the host's rules not given to a new world).

Test mode: `core_test.cpp` checks the configs written (none by default; the player's own choice in a solo and a
two-player game; in group play the server's rules only) and the policy read (`test_mode` on, off, absent). Mutants:
`GROUP_TEST_OWN` (a group game put in test mode by the player's own choice), `STRAND_TEST_MODE` (every server with
rules taken as test mode).

The server's rules (`strand.h`): `core_test.cpp` checks the account a game signs in as, the policy read (and eleven
documents refused), the rules in words with what the owner changed, choices kept per server beside the launcher's
own settings, and the join against answers given in the test: the rules read and the choices sent, remembered choices
with given ones over them, a full server, no account, an older server (joined), a wrong key, no answer, an unreadable
answer and a server error (not joined); the strand view's rows, offer, withdraw and a refusal in the server's words;
the friend list and the choice of whom they see read and changed (the bodies sent, a refusal in the server's words, a
choice that is none not read, an older server) and short keys as typed.
`test_group.py` does it on real sockets: the group server started with the host's rules (public), the joiner's
choices read, remembered and sent for the account their game signs in as and found on the server, their object listed as
held by the rules, their offer refused in the server's words, the host's account refused their object, their withdrawal;
then a wrong key, nobody listening and a full solo world (not joined), and a small HTTP server standing in for a
openstrand-server from before the API (joined, said so). Mutants: `STRAND_ACCOUNT` (a joiner on the host's PC acts as the
host's account), `STRAND_PARSE`, `STRAND_WRONG_KEY` (a server without the key taken for an older one),
`STRAND_OLD_SERVER` (an older server refused), `STRAND_SEND_FAIL` (the game started though the choices were refused),
`STRAND_FRIENDS_READ` (a choice of whom they see that is none taken from the server's answer), `STRAND_DEFAULTS` (fixed choices instead of the server's), `STRAND_PER_SERVER` (one server's choices for another),
`STRAND_SETTINGS_KEEP` (saving the settings drops the choices); `GROUP_KEY`, `GROUP_NO_RELAY`, `GROUP_SAME_PC`,
`GROUP_POLICY`, `STRAND_ACCOUNT`, `STRAND_WRONG_KEY`, `STRAND_OLD_SERVER` and `STRAND_SEND_FAIL` must also fail the
socket test. `test_group.py` runs the public rules with `identity=none`.

Player keys: `core_test.cpp` checks the key made once and kept, a damaged key file refused and left as it was; the
config with a ticket and a relay token (host, joiner, a joiner on the host's PC: the ticket, never a name), the host's
key as the owner's, the ticket hidden in diagnostics; and the join against a stand-in server that checks every
signature as the server does: a server that takes keys joined as the key's account, every call signed on the server's
clock, the ticket, token and relay id taken and written into the game's config, the secret half in no request; no
ticket (not started), a server that names another relay id, no key (nothing sent), a server without keys (unsigned,
no passes, as before), and the host's own passes. Mutants: `KEYS_KEEP` (a new key every start), `STRAND_SIGN`
(unsigned calls), `STRAND_NO_PASSES` (the game started without a ticket), `GROUP_TICKET`, `GROUP_RELAY_TOKEN` (the
config keeps the name and the group's key), `DIAG_TICKET`.

Notice tokens: `core_test.cpp` checks the token taken after the choices for the same account (signed on a server that
takes keys, and for the host's own game with and without keys), written into the group config with `strand_notices`
and nothing without one, a join that goes on when the server gives none or one that is not a token, no new token for
the choices alone, and the token hidden in diagnostics. Mutants: `GROUP_NOTICE_TOKEN` (the config leaves it out),
`STRAND_NOTICE_FATAL` (no token stops the game), `DIAG_NOTICE_TOKEN`. On the built `openstrand-server`, `test_group.py`
(identity none) and `test_identity.py` (keys) check that each game's token reads its own builds there, unsigned, and
that a made-up one reads nothing. `test_identity.py` (part of `make -C launcher test`) runs
the launcher's side as its `--dev-direct --dev-start --group-host`/`--group-join` paths do, against the built
`openstrand-server` on loopback with the command line made for public rules: the host's key given as the owner's; the host's
and a joiner's game given tickets, tokens and the relay ids of their keys, and signed in with them as two players;
`/k/NAME`, a key's name, a Steam ticket and a made-up ticket refused; unsigned calls, a call sent twice, changed after
signing, or signed by another key refused, their own taken; the owner's calls with the host's key only, the rules
changed on the running server; the joiner's friend list as the Who I see window changes it (the host added by the
short form of their key, with `friends`), read back, another key's own list empty and their refused to another key; and the
relay answering the joiner's token for their id only, never the group's key.
`GROUP_TICKET`, `GROUP_RELAY_TOKEN`, `STRAND_SIGN` and `KEYS_KEEP` must also fail it.

The strand options in group play: `core_test.cpp` checks that the host's and a joiner's config have `build_received`
on, and off when the player turned the setting off; and `offer_strand` on with the notice token (the host's game and a
joiner's), never without one. `test_identity.py` checks both in the host's and the joiner's config made with the
tokens of the built `openstrand-server`. Mutants: `GROUP_BUILD_RECEIVED` (the config leaves it out), `GROUP_BUILD_SETTING`
(on whatever the setting says), `GROUP_OFFER_STRAND` (the config leaves it out); `GROUP_BUILD_RECEIVED` and
`GROUP_OFFER_STRAND` must also fail `test_identity.py`.

Server owner (`owner.h`): `core_test.cpp` checks who sees the window (the host with the key they gave the server; not
another key, a joiner, a two-player session or a host without an owner key), and the owner's calls against a stand-in
server that checks every signature as the server does, with its clock 1000 s ahead and no player keys (Friends): every
call signed by the key on the server's clock; the players' and the queue's rows; rejecting all of one player (their that
wait for the owner, not what waits for their answer, nobody else's); member, removal, accept one, accept all of a player,
the rules (a preset and two settings); five actions that are none (nothing sent); the report; a refusal in the
server's words and nothing refused reported as done; no key; an older server; seven lists that are refused; the
removal question under `stay` and `go` (what each means, nothing stays, not a ban); a rule's row. Mutants:
`OWNER_UNSIGNED` (owner calls unsigned where players' are), `OWNER_CLOCK` (signed on the launcher's clock),
`OWNER_REJECT_ALL` (another player's rejected too), `OWNER_REFUSAL` (a refusal taken for done), `OWNER_REMOVE_TEXT` (the
question without what withdrawal means and that it is no ban), `OWNER_HOST_ONLY` (the window for anyone),
`OWNER_PARSE`. `test_owner.py` (part of `make -C launcher test`) runs the same calls as the window and the flags
(`owner::run`) against the built `openstrand-server` on loopback, started with the command line made for public rules and the
host's key as the owner's: two joiners sign in with their tickets and build (held: members only); the list with keys
short, counts and what waits with builder, kind and area; a joiner's key refused as the owner; a member made, all of
their accepted, all of the other's rejected and not their, one object accepted, a like counted; a rule changed on the
running server with the server's words and the preset's value, a value that is none refused; all of a player's
objects removed with their account kept; an owner call sent twice (the same nonce) refused, and one signed by a joiner.
`OWNER_UNSIGNED`, `OWNER_REJECT_ALL` and `OWNER_REFUSAL` must also fail it.

The kit's portable suites are vendored and reused (20,000 invite and 10,000
discovery fuzz rounds). Mutants cover config role, lobby secret, backup links and
running-game guard, output links, missing-config exit, ticket target/expiry/network, nested release/lab save roots,
invite CRC/prefix, discovery nonce/game/subnet broadcast. Each must reach an
assertion in the unchanged oracle, not fail to compile or crash.

Additional game-free checks on native Windows (never start the game):

```powershell
.\launcher\build\net-fixture.exe
.\launcher\build\discover-win-test.exe

New group-play features (built and tested without a game; not run live): `core_test.cpp` parses the
actual generated configs with `mod::parseConfig` for hosts and joiners, with and without tokens and identity-key
passes, and checks each key. `GROUP_NO_HANDOVER`, `GROUP_NO_HANDOVER_KEY`, `GROUP_NO_LOST_CARGO_NOTICES`,
`GROUP_NO_MATERIALS`, `GROUP_NO_SIGNS`, `GROUP_NO_RESCUE`, `GROUP_NO_SIGNALS`, `GROUP_NO_SHOUT` each omit one key;
`GROUP_FEATURES_ALWAYS` ignores the setting. All must fail the unchanged core oracle in `make test`.

Quick chat: `core_test.cpp` checks off by default, on for a host and a joiner who chose it, and nothing without the
token; the mutants `GROUP_QUICK_CHAT_ALWAYS` and `GROUP_NO_QUICK_CHAT` fail it.

Challenges tab: game-free in `challenges.*`, `challenges_test.cpp` (`make challenges-test`: 3 mutants, `CHALLENGES_EDIT_POINTS`, `CHALLENGES_SEND_FAILED`,
`CONFIG_ROUTE_DROPPED`).

### Server (`world/`)

The separate server directory has socket-free protocol and static page coverage in
`make -C world directory-test`, including signature, replay, clock-window, unsigned-request, expiry,
signed-answer, source-address, probe-rate, public-address, schema and owner-key mutants.
`make -C world directory-socket-test` checks registration between the real service and server, `keygen`/`call`,
replay after a directory restart, and the off-by-default endpoint. Neither target needs a game.
See the [directory API](../reference/server-directory.md) and [hosting guide](../hosting/server-directory.md).

Collections: `collection_test.cpp` (the DSK string and its fuzzer, under the sanitizers), `collections_test.cpp` (the
two calls, the policy, the transform, the spot), `relay_test.cpp` and `broadcast_test.cpp` (the spot the relay
reports), `test_collections.py` (the built server, stand-in games, the importer's game handed their imports as another
builder's, `lookup` naming "Name · collection"; a `MUTANT_COLLECTION_CREATOR_SELF` build must fail it). Twenty-two
mutants; the list is in [Tests](../verification/tools.md#collections).

`make test`: the core (`world_test.cpp`), the HTTP surface without sockets (`front_test.cpp`), the built server over a
real socket (`test_server.py`), and a mutant for every protection (`test_mutants.py`): a call without a session, a
change by someone who is not the builder, an object handed back to its builder, both caps, the like range, the secret
prefix and the bearer token. An object's own id, in `world_test.cpp`: an upload with an id of the game's shape keeps it,
the same id again from the same player answers the same object (no second one), another player's id is refused and
the object stays its builder's, six ids of other shapes are refused, an upload without an id still gets a new one; the
other player is handed it under that id with the original service's accounts taken out of `mt` and `rmt` (amounts,
the builder's own entry, a player of this world and `tags` kept), the world file has neither account nor the id field,
and an object of an older world file is handed without them. Six mutants must fail it (`WORLD_ID_SHAPE`,
`WORLD_ID_AGAIN`, `WORLD_ID_TAKEN`, `WORLD_ID_KEEP`, `WORLD_STRIP_STORE`, `WORLD_STRIP_SERVE`).

Server policy: `policy_test.cpp` (the three presets and twenty-five settings that are refused, `near_cap` among them; `build` nobody and
members and the limit: uploads answered in the game's shape and held, handed to nobody else and never exported,
refused to `offer` and `review` while the reason holds and shared when it goes (a member, a higher limit, a
withdrawal), a held one whose builder is to be asked first, waiting objects that count for the limit and kept ones
that do not; one player; the builder's id and name on every object;
`offer_builds` no, ask with its answer, and the server's default; kept objects that do not use up the number a
player asks for; review, accept, reject, a whole player, never; withdrawal with stay and with go, a remnant nobody
changes and whose likes reach nobody, keeping its name after its builder renamed themselves; the owner removing a
player and one of two builders from the same linked server; exports and link pages with nothing kept or waiting;
the saved world, a world file from before the policy, and eleven files that are refused). Eighteen mutants must fail
it (`POLICY_PLAYERS`, `POLICY_BUILD_NOBODY`, `POLICY_BUILD_MEMBERS`, `POLICY_LIMIT`, `POLICY_ASK`, `POLICY_REVIEW`,
`POLICY_PENDING_SERVED`, `POLICY_OFFER_NO_SERVED`, `POLICY_REMNANT_CHANGE`, `POLICY_REMNANT_LIKES`, `POLICY_PLAYER_ANY`,
`POLICY_WITHDRAW_STAY_REMOVES`, `POLICY_WITHDRAW_GO_KEEPS`, `POLICY_REMOVE_PLAYER_OTHERS`, `POLICY_EXPORT_PENDING`,
`POLICY_SAVE_LOST`, `POLICY_HELD_SERVED`, `POLICY_HELD_RELEASE`). `test_server.py` starts the built server as a
public server on loopback: an upload waits, the other player is handed nothing, by list or by id, until
`review --accept`, after a restart that keeps the preset; then `withdraw` leaves a remnant and `remove-player` takes
it; three start options are refused, and eight command lines that are refused leave the file as it was. Then a
server with `build=nobody`: the upload is answered 200 with an id of the game's shape, the other player is handed
nothing, `offer` is refused while nobody builds, and after `policy --set build=everyone` and `offer --all` the other
player finds it.

Which objects a game is handed: `curate_test.cpp` (the asked number of each kind for none, one, three and more than
there are, a kind not asked, a negative number, no numbers at all; the asker's own, a kept one and another area left
out; newest first, likes then newest, a friend first, and no friend first with `newest`; a builder capped at three
while another builder fills the rest, and no cap; 40 cairns on a 4 m grid of which two are handed, 20 m apart at least
(twelve with `spread=8`), three on a 4 m grid of which one, five 20 m apart all five, `spread=0`, exactly 20 m, another kind beside one, objects without a position; the same objects again
after newer and more liked ones came, one removed and one no longer shared replaced, fewer asked and a kind not asked
still remembered, an id twice, 1050 objects with 1000 remembered; then through the server's calls: the same answer
again, an object too close to a chosen one, a removed one replaced, the picks saved and the same answer from a
restored world after a newer object came, a world file without picks, five that are refused, 148 areas of which the
last 128 are kept). Nine mutants must fail it (`CURATE_OWN`, `CURATE_UNSHARED`, `CURATE_ORDER`, `CURATE_COUNTS`,
`CURATE_UNSTABLE`, `CURATE_BUILDER_CAP`, `CURATE_SPREAD`, `CURATE_SAVE_LOST`, `CURATE_UNBOUNDED`). `test_server.py`
builds 16 cairns on a 4 m grid and, a second later, two far away on a server on loopback: asked for three, the other
player gets the two newer ones and one of the grid, at least 20 m apart; two newer ones still do not change their
answer, nor does a restart (the picks are in the world file); after one of the three is removed the other two stay and
the newest takes its place.
Roads paved together: `highway_test.cpp` (two players' contributions added up per paver and resource for a third,
the most first among the contributors; each player's own apart from `n`; a total that grows; only the asked pavers and
resources; fifteen bodies of `devoteHighwayResources` and seven of `getHighwayResources` refused with nothing changed,
one of them with a good entry before the bad one; a call without a session; 1024 pairs of paver and resource and the
next one refused while an old one still grows, and a total capped at 10^9; under offer_builds no and ask, their yes over
the server's no, accept_offers review and never, build nobody and members (no member, member), and their no and yes
again for what they put in before; likes to two contributors counted, to themselves, to a player who put nothing in, to an
unknown id and to a player whose contributions are not shared dropped, and seven like bodies refused; one object
withdrawn leaving their contributions and everything withdrawn taking them and their likes, under go and stay;
remove-player; the saved world, a world file from before, and fourteen that are refused; the kind names `sign`,
`zipline`, `catapult`). Twelve mutants must fail it (`HIGHWAY_OWN`, `HIGHWAY_ASKED`, `HIGHWAY_RANGE`, `HIGHWAY_WHOLE`,
`HIGHWAY_KEYS`, `HIGHWAY_CHOICE`, `HIGHWAY_REVIEW`, `HIGHWAY_BUILD`, `HIGHWAY_LIKES`, `HIGHWAY_WITHDRAW`,
`HIGHWAY_REMOVE`, `HIGHWAY_SAVE_LOST`). `test_server.py` on loopback: Ann's two deliveries (in the game's wrapped body)
reach Bob as one total with Ann as contributor, a bad resource refused, Bob's like reaching Ann's `ul`, the world file
and a restart keeping them, and `remove-player` on the stopped world taking them.
The launcher's API: `api_test.cpp` through the HTTP surface (the policy in words for the three presets and a changed
setting; a key that has not signed in, made a player by its choices before its sign-in and the same player after it;
fourteen bodies and six keys that are refused and leave the world as it was; a full world; a player's objects in every
state with `waiting_for` and the reason a held one is held, their offer (yes and no), the owner's review, likes, a
withdrawal with stay and with go, another player's object, an import with their builder id, and every change refused as
a `GET`; a friend list and the choice of whom they see set before their game signs in, read back, eleven bodies that are
refused and leave the world as it was, a short key nobody here has, too many friends, the list and the choice in a
restored world and five world files that are refused, and a friend's two older cairns handed before a stranger's two
newer ones under `order=liked`). Ten mutants must fail it (`API_METHOD`, `API_KEY`, `API_STRICT`, `API_CHOICES_MEMBER`,
`API_CHOICES_ROOM`, `API_ALL_IMPLIED`, `API_MINE_OTHERS`, `API_MINE_IMPORTS`, `FRIENDS_SAVE_LOST`,
`CURATE_FRIENDS_NONE`), and `FRONT_PREFIX` must fail it too. `test_server.py` calls it
on the built server on loopback: the policy of a public server, a player's choices before their game signs in, their
upload waiting for their answer, their offer, the other player handed nothing, a `GET` of a withdrawal refused; after the
owner's `review --accept` and a restart, their withdrawal leaves a remnant, and the world file keeps every change.

What the game is told: `notices_test.cpp` through the HTTP surface (a first read with every one of their objects, the
display name and a version; then only what changed: held for a member's server, shared after they are made a member and
the owner accepts, a remnant; nothing when nothing changed, nothing of another player's even after a change of their;
every object again for a version of another process, a later stamp or garbage; the reasons held for the limit and for
nobody, kept for their choice, their no, the owner's review and a server that takes no offers, waiting for them and for the
owner; the reason saved and two world files refused; an import with their builder id never listed; no token, a wrong
one, one in the address, a `POST`, another path: nothing; the token as a sign-in ticket, a session and a relay token:
refused; the token call's bodies in the wrong form and a full world; a new token ending the older; unused and idle
expiry, a token kept good by reads, saved, taken again after a restart within the idle time, and a world file with a
token for an unknown account refused). Ten mutants must fail it (`NOTICES_OTHERS`, `NOTICES_IMPORTS`,
`NOTICES_TOKEN_TICKET`, `NOTICES_EXPIRY`, `NOTICES_STAMP`, `NOTICES_SINCE`, `NOTICES_KEPT_WHY`, `NOTICES_EPOCH`,
`NOTICES_SAVE`, `TICKET_REPLACE`), and `NOTICES_OFFER_OLD` (what applies to their older strand in every answer: the
server's no, their yes, the server's yes with their no, and their choice set back to the server's). `keys_test.cpp`: under keys the token is taken by a signed call for the signer
only (`API_UNSIGNED` and `API_SIGNER_PLAYER` fail it too) and read unsigned. `test_server.py` on loopback: a token,
a first read, a held ladder listed with its reason and nothing of another player's, the token in the address refused
and never in `--trace`; after `player-set` and `review --accept-player` on the stopped world and a start, the ladder
listed as shared in a full answer.

Identity: `identity_test.cpp` (Ed25519 against RFC 8032's tests 1, 2, 3 and SHA(abc), every one with a bit changed
in the message, the signature or the key; the account and key forms; the relay id; a signed call taken once, changed
on the way in each part, signed by another key or for another key, outside the window, and the nonces bounded per key
and in all), seven mutants (`SIGN_NO_VERIFY`, `SIGN_REPLAY`, `SIGN_WINDOW`, `SIGN_BODY`, `SIGN_TARGET`, `SIGN_SERVER`,
`SIGN_NONCE_CAP`). `keys_test.cpp` through the HTTP surface and the relay with real players' sides: under keys no
sign-in by name, Steam ticket or a key's name; a ticket for its own player, again within the grace and not after, an
unused one that expired, a new one ending the old, another player's, a full world; a session from before keys;
unsigned calls refused and nothing changed; a player made by their first signed call; a call for another player, sent
twice, changed, for another server, out of the window, to another address; no ticket or token under none; relay
tokens for their id only, not the group's key, expiring unused and after the last HELLO, ending the older one, and
real players' sides answered or not; the owner's calls with their key, another key and none (members, review, policy
with refused values, remove-player); the saved world with owner, tickets and tokens, a world file from before keys,
and two that are refused; identity none as before with a key's account refused by name; a friend list set and read
only by its player's key (unsigned, another key), a friend added by the short form of their key, the relay ids the
world gives the relay for a key's choice and friends (and nothing under identity none), four broadcast players on a
relay as the server runs it (only the friend shown, then everyone within a `near_cap` of 1), the list in a restored
world. Sixteen mutants must fail it (`IDENTITY_NAME_SIGN_IN`, `IDENTITY_KEY_NAME`, `IDENTITY_OLD_SESSION`,
`TICKET_EXPIRY`, `TICKET_REUSE`, `TICKET_AGAIN`, `TICKET_ANYONE`, `TICKET_REPLACE`, `RELAY_TOKEN_ID`, `RELAY_TOKEN_GROUP_KEY`, `RELAY_TOKEN_EXPIRY`,
`RELAY_ADMIT`, `API_UNSIGNED`, `API_SIGNER_PLAYER`, `API_OWNER`, `API_FRIENDS_ANY`), and `FRIENDS_SAVE_LOST` too. The loopback test with the built server and the launcher's side is
`launcher/test_identity.py`. The other tests run their public servers with `identity=none`.

Builder names: `names_test.cpp` (display names that are and are not one; cutting in whole characters; the label for
short and long names in letters of one, two and four bytes and for a home longer than twelve; this server's players by
name only, with and without a name; an export with `home` and one of seven fields from a server without a name; an
import named by its server, a document from before named by the link and else by the id, the server's own name over
the link's, an object passed on with its first server's name, a renamed server, a long name cut with the home kept,
the owner's list, the saved world and three world files that are refused, five records whose `home` is none and one
with another eighth field). Three mutants must fail it (`LOOKUP_HOME_MISSING`, `LOOKUP_LOCAL_SUFFIX`, `LOOKUP_CUT`).
`test_names.py` runs two built servers on loopback that take from each other, one with `--name North` and one without:
each game is told its own players by name only, a builder from the other as "Ann · North" and "Bea · south" (the
link's name), a long name cut with the home kept; the name in the policy and the world file, every import's home,
`origins`, `policy --name` on the stopped server, and five names refused at the start and one on the stopped server. `keys_test.cpp` checks the owner's
list (a key short, likes).

OpenStrand link: `link_test.cpp` (every filter term on the giving and on the taking side; ids of the game's shape
that differ from the original and are the same in every world; the same export twice; an id that collides with a
local one; nobody changing an import; likes kept; changed and removed objects with and without prune; forgetting
one server; the triangle of three servers with and without `imported=yes`; some thirty documents that are refused
whole, the object over 64 KiB and the 20001st object among them; the saved world; then one server asking another
through the two calls a socket would carry: both filters, new, changed and removed objects, the other side away, a
restart of either side, an object that grows too old, 1200 objects in three pages, a world that changes between
two pages, ten answers and twelve requests in the wrong form, pages bounded in bytes, and two servers that take
everything from each other and settle). `front_test.cpp` has the key: the right one, eight wrong ones, a session
token, and a server without links. Eighteen mutants must fail them (`LINK_KEEP_ID`, `LINK_DUPLICATE`,
`LINK_PASS_IMPORTED`, `LINK_ECHO`, `LINK_IMPORT_OWN`, `LINK_IMPORT_OWNER`, `LINK_FILTER_TYPE`, `LINK_FILTER_OWNER`,
`LINK_FILTER_AREA`, `LINK_FILTER_AGE`, `LINK_NO_PRUNE`, `LINK_FORGET_ANY`, `LINK_CAP`, `LINK_SIZE`, `LINK_STRICT`,
`LINK_LIKES`, `LINK_VERSION`, `FRONT_LINK_KEY`). `test_link.py` runs the built server: links that do not start (no
key, a short key, a name instead of an address, an import without an address), the four file commands on two world
files (the second import leaves the file byte for byte, six files that are refused leave it too), and three
servers on loopback: two that take from each other with filters, where objects appear, go when they are removed,
never come back to their builder's server, and are caught up after either server was away, and one with the wrong
key that gets nothing.

The relay: `relay_test.cpp` runs it with a clock of its own and a network in memory, against real player sides
(`ds::broadcast::Client`) and raw datagrams from addresses that are not players: enter at 150 m and leave past 200 m,
height counted, areas, no position; no update passed on to a far player; a source that never said HELLO or names
another player, the wrong key, a second address for a known id, a version 1 datagram (the retired pairs mode, counted
and dropped without an answer); ten seconds of silence, BYE; the rate cap and the player cap; a HELLO that arrives
late; a restarted server and a restarted game; and 100 players on a link that loses three datagrams in ten, in a
line, all in one place and all apart, with every roster and every delivery checked. Eleven mutants must fail it
(`RELAY_NO_TOKEN`, `RELAY_REBIND`, `RELAY_NO_HYSTERESIS`,
`RELAY_AREA`, `RELAY_NO_POSITION`, `RELAY_NO_TIMEOUT`, `RELAY_NO_LEAVE`, `RELAY_NO_RATE`, `RELAY_PLAYER_CAP`,
`RELAY_HELLO_STALE`, `RELAY_ROSTER_ONCE`). `test_relay.py` runs the built server on loopback UDP: a HELLO written
byte by byte in Python (envelope version 2) is answered and anything without the key, or of version 1, is not, then
swarms of stand-in players find each other through it (8 players, each seeing the other 7; two groups apart; the
wrong key), and stand-ins replaying a small recording written by the test: three of them and two plain ones see
each other, the plain ones take over 60 animation samples of 12 bytes and send none, the first replaying one walks the 8 m the
recording's speed gives in six seconds, and `--with-animation` is refused without a recording that has samples.

Sealed relay adapter and paired broadcast clients (in development; no default selects them): `sealed_test.cpp` drives
`sealed.h` and `core/sealed_broadcast.h`, the opt-in server and client boundaries over `Relay`, `ds::dispatch::Dispatcher`,
`ds::sealed_client::Client` and `ds::broadcast::Client`, with injected clocks, RNGs, validators, key sources and
in-memory transport (no socket and no game) through the relay's opt-in `setSealedReceiver` and `setSealedSender` seams.
A sealed client's INIT/REPLY/DATA reach the relay's player slots; the handshake's player id is bound by the inner HELLO
without its token; PUBLISH and HELLO naming another player are refused; a session does not roam, plaintext cannot take
its slot, and an authenticated second id cannot take a sealed slot's address; a sealed BYE needs no token; the
dispatcher's session table and one session per player and the relay's rate hold; and version 3 presence/version 2
broadcast stay on the existing listener. Every response to a sealed slot (WELCOME, ROSTER, FRAME, SHARE, SIGNALLED and
a relay refusal) goes back sealed with that session's next counter: two clients answer each other on their own
addresses, the counters stay contiguous, a replayed response is refused, and a missing/expired session, a source
mismatch or a payload that does not seal drops the response rather than sending plaintext. Two real paired
`SealedBroadcast` sessions exchange HELLO/WELCOME, ROSTER, PUBLISH/FRAME, STATE/SHARE, SIGNAL/SIGNALLED and BYE/LEAVE
bidirectionally over the in-memory relay while refusing inbound plaintext, stale addresses and server DATA replays,
recovering lost handshakes through bounded fresh retries, and never falling back to plaintext before live or after
expiry/close. Seventeen mutants must fail it
(`RELAY_SEALED_HELLO_ID`, `RELAY_SEALED_TOKEN`, `RELAY_SEALED_NAMED`, `RELAY_SEALED_ROAM`, `RELAY_SEALED_PLAINTEXT`,
`RELAY_SEALED_FIRST_HELLO`, `RELAY_SEALED_RATE`, `RELAY_SEALED_BYE`, `RELAY_SEALED_SEAM`, `SEALED_ADAPTER_VERSION`,
`SEALED_ADAPTER_ALL`, `RELAY_SEALED_SEND`, `RELAY_SEALED_REFUSE`, `RELAY_SEALED_CROSS`,
`SBCAST_PLAINTEXT_FALLBACK`, `SBCAST_PLAINTEXT_RECV`, `SBCAST_ID_MISMATCH`). Key distribution, invites, release flags,
encryption policy and the relay's secure-mode defaults are not decided here.

Sealed loopback UDP fixture: `make -C world wtest-sealed-socket-test` (part of `make test`; no game and no production
config flag) runs one in-process `Relay` + `SealedRelay` on an ephemeral `127.0.0.1` UDP socket, two real
`SealedBroadcast` clients on their own connected loopback sockets, and one plaintext `ds::broadcast::Client`. The
server X25519 key pair and the 32-byte P1 token are generated fresh for each run; the test injects the credential
validator and P2 trust explicitly and accepts only those synthetic values, and a third sealed client with a mismatched
token must never leave Pending. The two accepted peers must establish, learn each other from the sealed roster, and
relay live presence through sealed FRAME datagrams; the legacy listener must still answer the plaintext client on the
same relay and socket, and no plaintext may reach a sealed client (nor a version 4 datagram the legacy one). A 6 s
wall-clock deadline bounds the handshake and presence phase, and on a miss the fixture prints the relay, dispatcher,
credential and per-client counters. Four mutants must fail it: `RELAY_SEALED_SEAM`, `RELAY_SEALED_SEND`,
`RELAY_SEALED_BYE` and `SBCAST_PLAINTEXT_FALLBACK`. It is a regression fixture for the paths whose protections the
mutants above also cover. The fixture addresses only loopback.
Build the Winsock version with `make -C world build/sealed-socket-test.exe` and run the executable on Windows.

Broadcast mode: `broadcast_test.cpp` runs the relay with real broadcast players (`ds::broadcast::Client`, each on a
clock of its own) and raw datagrams: a walking, animating player seen by one within 30 m (every update, with its
animation), one at 40 m (one in 200 ms, with animation, and every pulse shown), one at 100 m (one in 200 ms, presence
only) and one far away (nothing); a teleport inside the interval; the shown state handed out on ENTER with no FETCH,
six changes while walking with no FETCH, an older version refused, FETCH answered and limited, FETCH for a player who
is not near, a game started again on either side; a PUBLISH, STATE and FETCH naming another player, and from an
address that never said HELLO; the order and the stamp window, and the sequence wrapping; pairs players, another mod
build and another game build in one place, and a server that pins the build; FRAMEs within a 400-byte budget and the
flush time; 24 players in one place. How many one player sees: ten walking, animating players 5 to 50 m from one with
a cap of 4 (the four nearest shown, though they have the highest ids; every update and pulse of those four and no
entry, SHARE or FETCH answer of the six others; a state change of one not shown not sent; the nearest leaving and the
fifth taking their slot with their name and no FETCH; nine shown without a cap; a cap and a margin out of range refused); a
cap of 1 with one player swinging 3 m about as far as the one shown (no change in 6 s), then coming 15 m nearer (they
are shown), the other coming back to 5 m farther (no change); friends only (two friends of five near, within a cap of
3), everyone from the server's record over the HELLO's friends (a friend 100 m away first, then the nearest), nobody
(no ROSTER, entry or SHARE), the HELLO's choice again when the record is dropped, a HELLO asking for nobody; 100
walking players with a cap of 16 and without (each shown 16 or 99, no entry from a player not shown); bug marks: one
F2 of a player with one player near and shown, one near who is shown nobody and one far away (the log line with the
relay id, the name and the UTC time; a MARKED to the first only, with the name their roster gave; none back to the
sender), a second within 2 s refused, one every 2 s until 30 in the hour, one more an hour after the first, a MARK
from an address that never said HELLO and two naming another player (nothing logged, nothing sent), a far player's
mark logged and sent to nobody, and a player the keys refuse whose marks go nowhere; pings and likes: a ping to the
players near who are shown the sender only, one 400 m from them refused, a like to its player only (with the server's
place of the sender), none to a player 80 m away, one not shown the sender, one far away or unknown, the rate, and
nothing from an address that never said HELLO or naming another player. Twenty-eight mutants (with `RELAY_SPOT_YAW` and
the four `RELAY_SIGNAL_*`) must fail
it (`RELAY_BCAST_BUILD`, `RELAY_BCAST_SPOOF`, `RELAY_BCAST_ORDER`,
`RELAY_BCAST_STAMP`, `RELAY_BCAST_ANIMATION_FAR`, `RELAY_BCAST_TELEPORT`, `RELAY_BCAST_INTEREST`, `RELAY_BCAST_ROSE`,
`RELAY_BCAST_BUDGET`, `RELAY_BCAST_ENTER_STATE`, `RELAY_BCAST_STATE_OLD`, `RELAY_BCAST_FETCH_FAR`, `RELAY_NEAR_CAP`,
`RELAY_NEAR_NEAREST`, `RELAY_NEAR_HYSTERESIS`, `RELAY_NEAR_HIDDEN`, `RELAY_NEAR_FRIENDS_FIRST`, `RELAY_SHOW_FRIENDS`,
`RELAY_SHOW_NOBODY`, `RELAY_SHOW_HELLO_FIRST`, `RELAY_MARK_FAR`, `RELAY_MARK_HIDDEN`, `RELAY_MARK_RATE`,
`RELAY_MARK_ANY_SOURCE`). `test_broadcast.py` runs the built server on loopback UDP with 26 players written byte by
byte in Python: options out of range refused; 16 in a group, 8 on a ring 80 m out and 2 far away, each publishing
20 times a second; every FRAME within a 600-byte budget and from a player near, more than three entries a FRAME,
every update with its animation within 30 m, one in 200 ms and no animation beyond, a STATE handed to the 23 players
near and nobody else, an update naming another player sent nowhere, a pairs player in the group near nobody, and a
server that pins the build refusing another; then 100 `coop-swarm` stand-ins in one place on a server with
`--broadcast-near 16` and on one with 0: 1600 and 9900 pairs shown and heard, and with the cap at most 26 kB a second
to each and less than a quarter of what each receives without it.

Fights with visitors: `fight_test.cpp` runs the relay with real players' sides (`ds::broadcast::Client`) and raw
datagrams: a fight with a 50 m radius offered to the players in reach once a second, and not to one 100 m away (near
for the relay, beyond the fight), the owner, or one who sees nobody; two joining and a third refused for a cap of 2,
one refused for being out of reach, another fight id refused; a visitor offered no more; the owner's state to both
visitors and nobody else; a visitor's report to the owner only, with the visitor as source; a report repeated, from a
player who has not joined, one naming another sender, and a visitor's POST naming themselves the owner: nothing anywhere;
the latest state handed at once to a visitor who joins later; the owner joining another fight refused, a visitor who
opens a fight of their own leaving their visit; a visitor 40 m beyond the radius kept and 60 m beyond it released; the
fight closed, replaced, its owner silent for 3 s while still saying HELLO, its owner's BYE and timeout; a visitor
leaving the server; a server with `fightVisitors` 0 saying Off; an owner asking for one visitor; and ten Sams: nine
visitors each with every one of 20 states and the owner with every one of their 20 reports each. Ten mutants must
fail it (`RELAY_FIGHT_REACH`, `RELAY_FIGHT_OWNER_GONE`, `RELAY_FIGHT_ONE_ROLE`, `RELAY_FIGHT_CAP`,
`RELAY_FIGHT_STATE_ANY`, `RELAY_FIGHT_UNJOINED`, `RELAY_FIGHT_SOURCE`, `RELAY_FIGHT_VISITOR_STATE`,
`RELAY_FIGHT_SILENT`, and `RELAY_BCAST_SPOOF` again). With a game's side (`mod/fights.h`) the same server runs in
`mod/fights_test.cpp` (in memory) and `mod/test_fights.py` (the built server).

Presence across linked servers: `presence_test.cpp` runs two and three relays in memory, each on a clock of its own
(up to 7 s apart), linked to each other, with real players' sides (`ds::broadcast::Client`) on each: the tag's
reference vectors, every byte of a datagram changed, the replay window, a list of 300 players in 22 parts, the name
state as the mod writes it and names that are cut; Bea in the north and Carl in the south seeing each other (ids of
the other server, names with the server's name, every update with its animation, every pulse, shown where they are)
while Fay far away in the north is never sent and Dup, who has Bea's id in the south, stays themselves; a player sent
while near and not once they walk away or into another area; 30 players on a 35 kB budget (the ten nearest at their
full rate, every other one now and then); the link cut (its players gone after 3 s, back when it returns), a player's
BYE (gone at once), a server that starts again, a link of which only one side knows the address; a triangle and a
line of three servers; Hal of another build sent and not near, a server that pins its build, a pairs player not sent,
gear changes, half the link's datagrams lost, a game that starts again, Gus taking back the id a linked player had; a
list played again, a forged one, one with the key from another address, a server with the wrong key. Thirteen mutants
must fail it (`LINK_PRESENCE_MAC`, `LINK_PRESENCE_REPLAY`, `LINK_PRESENCE_REMAP`, `LINK_PRESENCE_LOCAL_FIRST`,
`LINK_PRESENCE_STATE_ANY`, `LINK_PRESENCE_BUILD`, `LINK_PRESENCE_NAME`, `LINK_PRESENCE_INTEREST`, `LINK_PRESENCE_BUDGET`,
`LINK_PRESENCE_TIMEOUT`, `LINK_PRESENCE_GONE`, `LINK_PRESENCE_REEXPORT`, `LINK_PRESENCE_CLOCK`), and `RELAY_NEAR_LINKED`
(linked servers' players shown besides the cap): Bea in the north with a cap of 3, Nia of her own server 30 m away and
five southerners 5 to 25 m away, sees the three nearest southerners and nothing of the other three, and with friends
only the one southerner on her list, by their id in the south. `test_presence.py` runs
two built servers on loopback, one knowing the other's relay: eight option lines that are refused; Bea, Fay and Carl
written byte by byte (each sees the other once, under another id, as `Bea · north` and `Carl · south`, about 20
updates a second; Fay never reaches the south); the north stopped and Carl losing Bea 3 s later; a new north and
`coop-swarm --mode broadcast --names` stand-ins with the same ids on both servers, each seeing its own four and the
other's four, whose names read as the mod reads them end with ` · north` (or ` · south`); thirty stand-ins in the north
on a 20000-byte link, within it, and each of the four in the south shown 32 of their 33 (the `near_cap` of a friends
server), all live.

Across links (2026-11-21): `link_events_test.cpp` runs two worlds through their real `Front` and `EventPuller`: every
kind both ways, the filters on each side, each side's rules (also changed afterwards), a local record and a local
party leader that a link cannot overwrite, a party led on the other server (success and units only), levels under the
remapped ids and only with their structure's filter, paging taken whole, a key pinned to its server, a silent link and
repeated lists that do not make an event younger; mutants `LINK_EVENTS_EXPORT`, `LINK_EVENTS_IMPORT`,
`LINK_EVENTS_POLICY_OUT`, `LINK_EVENTS_POLICY_IN`, `LINK_EVENTS_OBJECT_OUT`, `LINK_EVENTS_OBJECT_IN`,
`LINK_EVENTS_AUTHORITY`, `LINK_EVENTS_LEADER`, `LINK_EVENTS_TIMEOUT`, `LINK_EVENTS_ATOMIC`, `LINK_EVENTS_PEER`.
`link_signals_test.cpp`, on the in-memory network of `presence_net.h`: a ping and likes each way with the same id on both servers,
the receiving server's checks against link datagrams forged with the key (a far ping, a player it does not hold, likes
for a player not shown, too far, far away, unknown or linked, the place it writes, its own rate), and both sides'
switch; mutants `LINK_SIGNAL_SEND_OFF`, `LINK_SIGNAL_TAKE_OFF`, `LINK_SIGNAL_SOURCE`, `LINK_SIGNAL_RATE`,
`LINK_SIGNAL_REACH`, `LINK_SIGNAL_HIDDEN`, `LINK_SIGNAL_LIKE_ANY`. `test_link_events.py` runs two built servers linked
for objects, events, presence and signals with a `coop-swarm --mode broadcast --names --pings` stand-in of the same id
on each: option lines that are refused; a ladder through the object filters and its level under the remapped id; the
event filters each way; an order started in the north whose give-up the south may not say, and a unit and success
from the south back to the north; each stand-in seeing the other with its home's name and receiving its pings; the
north restarted and its events gone from the south while the south's come back.

**Mutant inventory by area.** Every check below runs in `make -C world test` (or its subtargets) on Linux without
the game. Test files are in `world/` unless a folder is named.

- **Core world, HTTP front & object own ID** (`world_test.cpp`, `front_test.cpp`, `test_server.py`): Session, ownership,
  own-object echo, caps, like range, prefix (`FRONT_PREFIX`), bearer token; own-ID: `WORLD_ID_SHAPE`, `WORLD_ID_AGAIN`,
  `WORLD_ID_TAKEN`, `WORLD_ID_KEEP`, `WORLD_STRIP_STORE`, `WORLD_STRIP_SERVE`. Request and file limits: `WORLD_BODY_SIZE`,
  `WORLD_POST_SIZE`, `WORLD_UPDATE_SIZE`, `WORLD_IDS_UNCAPPED`, `WORLD_FULL`, `JSON_VALUES`. Indexes:
  `WORLD_ID_INDEX_RESTORE`, `WORLD_AREA_INDEX`.
- **World file saves** (`persist_test.cpp`, `make -C world persist-test`): atomic replace, a full disk, a failed move,
  the size a start reads, a change made during a save, the background saver and its last save on stop. Mutants:
  `PERSIST_SIZE`, `PERSIST_UNCHECKED`, `PERSIST_REMOVE_FIRST`, `SAVE_GENERATION`, `SAVER_NEVER`, `SAVER_STOP_UNSAVED`.
- **Per-address HTTP limits** (`limits_test.cpp`, `test_limits.py` (includes `keygen` and `call`)): `GATE_BLOCK`,
  `GATE_CONNECTIONS`, `GATE_RATE`, `GATE_STRIKES`, `GATE_UNBOUNDED`, `GATE_DRIP`.
- **Account HTTP limits** (`rate_limits_test.cpp`, `make -C world rate-limits-test`): buckets shared across addresses
  and credentials, account creation through game and launcher paths, concurrent creation, window expiry, policy
  persistence, loopback and bounded tables. Mutants: `PLAYER_RATE`, `PLAYER_ADDRESS`, `PLAYER_CREDENTIALS`,
  `PLAYER_EXPIRED`, `PLAYER_TRACKED`, `PLAYER_LOOPBACK`, `ACCOUNT_CAP`, `ACCOUNT_WINDOW`, `ACCOUNT_TRACKED`,
  `ACCOUNT_LOOPBACK`.
- **Server policy** (`policy_test.cpp`, `test_server.py`): 18 mutants: `POLICY_PLAYERS`, `POLICY_BUILD_NOBODY`,
  `POLICY_BUILD_MEMBERS`, `POLICY_LIMIT`, `POLICY_ASK`, `POLICY_REVIEW`, `POLICY_PENDING_SERVED`,
  `POLICY_OFFER_NO_SERVED`, `POLICY_REMNANT_CHANGE`, `POLICY_REMNANT_LIKES`, `POLICY_PLAYER_ANY`,
  `POLICY_WITHDRAW_STAY_REMOVES`, `POLICY_WITHDRAW_GO_KEEPS`, `POLICY_REMOVE_PLAYER_OTHERS`, `POLICY_EXPORT_PENDING`,
  `POLICY_SAVE_LOST`, `POLICY_HELD_SERVED`, `POLICY_HELD_RELEASE`.
- **Object curation** (`curate_test.cpp`, `test_server.py`): 9 mutants: `CURATE_OWN`, `CURATE_UNSHARED`, `CURATE_ORDER`,
  `CURATE_COUNTS`, `CURATE_UNSTABLE`, `CURATE_BUILDER_CAP`, `CURATE_SPREAD`, `CURATE_SAVE_LOST`, `CURATE_UNBOUNDED`.
- **Roads paved together** (`highway_test.cpp`, `test_server.py`): 12 mutants: `HIGHWAY_OWN`, `HIGHWAY_ASKED`,
  `HIGHWAY_RANGE`, `HIGHWAY_WHOLE`, `HIGHWAY_KEYS`, `HIGHWAY_CHOICE`, `HIGHWAY_REVIEW`, `HIGHWAY_BUILD`,
  `HIGHWAY_LIKES`, `HIGHWAY_WITHDRAW`, `HIGHWAY_REMOVE`, `HIGHWAY_SAVE_LOST`.
- **Lost cargo** (`lostcargo_test.cpp`): 28 mutants (including 2 for mission-kind split with shared lockers).
- **Case ledger** (`cases_test.cpp`, `make -C world cases-test`): movements, refusals, leases, absence, hello,
  feed pagination, persistence and caps, story units (idempotent make by id, delivered is final, no prune), with the
  `CASES_*` mutants and `WORLD_RELAY_INDEX` (a give to a relay id after the receiver's game came back with another). The mod core (`caseledger_test.cpp`, `make -C mod caseledger-test`) has 11 mutants, including
  `CASELEDGER_UNIT_BY_HASH`, `CASELEDGER_UNIT_DELIVERED_KEPT` and `CASELEDGER_ARRIVED_REPORTED`; the fake world
  (`mod/test_cases_group.py`) has seven properties (the story ones: `story_take`, `story_down`, `story_deliver`) and three
  mutant builds.
- **Shared lockers** (`lockers_test.cpp`): 11 mutants: `LOCKERS_OWN`, `LOCKERS_TAKEN`, `LOCKERS_PLACE`,
  `LOCKERS_PER_PLACE`, `LOCKERS_SECOND_TAKE`, `LOCKERS_LIKE_TWICE`, `LOCKERS_LIKE_SELF`, `LOCKERS_DELETE_ANY`,
  `LOCKERS_FOREVER`, `LOCKERS_RULE`, `LOCKERS_SAVE_LOST`.
- **Wasted cargo** (`wasted_test.cpp`): 12 mutants: `WASTED_PARSE`, `WASTED_OWN`, `WASTED_AREA`, `WASTED_SINCE`,
  `WASTED_FOREVER`, `WASTED_UNLIMITED`, `WASTED_RULE`, `WASTED_DELETE_UID`, `WASTED_DELETE_HIDDEN`, `WASTED_SAVE_LOST`,
  `WASTED_WITHDRAW`, `WASTED_REMOVE`.
- **Footpaths** (`footpaths_test.cpp`, `test_server.py`): 14 mutants.
- **Strand contracts** (`contracts_test.cpp`, `test_contracts.py`): 12 mutants: `CONTRACTS_DEL`, `CONTRACTS_SELF`,
  `CONTRACTS_UNKNOWN`, `CONTRACTS_CAP`, `CONTRACTS_SAVE_LOST`, `CONTRACTS_REMOVE`, `CONTRACTS_CURATE`,
  `CONTRACTS_LOCKERS`, `CONTRACTS_LOST`, `CONTRACTS_USERS`, `CONTRACTS_RULE`, `CONTRACTS_OTHERS_LIST`.
- **Launcher API & friends** (`api_test.cpp`, `test_server.py`): 10 mutants: `API_METHOD`, `API_KEY`, `API_STRICT`,
  `API_CHOICES_MEMBER`, `API_CHOICES_ROOM`, `API_ALL_IMPLIED`, `API_MINE_OTHERS`, `API_MINE_IMPORTS`,
  `FRIENDS_SAVE_LOST`, `CURATE_FRIENDS_NONE` (plus `FRONT_PREFIX`).
- **Notices (`.../coop/notices`)** (`notices_test.cpp`, `keys_test.cpp`, `test_server.py`): 11 mutants:
  `NOTICES_OTHERS`, `NOTICES_IMPORTS`, `NOTICES_TOKEN_TICKET`, `NOTICES_EXPIRY`, `NOTICES_STAMP`, `NOTICES_SINCE`,
  `NOTICES_KEPT_WHY`, `NOTICES_EPOCH`, `NOTICES_SAVE`, `TICKET_REPLACE`, `NOTICES_OFFER_OLD` (plus `API_UNSIGNED`,
  `API_SIGNER_PLAYER`).
- **Identity keys & signing** (`identity_test.cpp` (RFC 8032 vectors), `keys_test.cpp`, `launcher/test_identity.py`):
  `identity_test.cpp`: 7 mutants (`SIGN_NO_VERIFY`, `SIGN_REPLAY`, `SIGN_WINDOW`, `SIGN_BODY`, `SIGN_TARGET`,
  `SIGN_SERVER`, `SIGN_NONCE_CAP`). `keys_test.cpp`: 16 mutants (`IDENTITY_NAME_SIGN_IN`, `IDENTITY_KEY_NAME`,
  `IDENTITY_OLD_SESSION`, `TICKET_EXPIRY`, `TICKET_REUSE`, `TICKET_AGAIN`, `TICKET_ANYONE`, `TICKET_REPLACE`, `RELAY_TOKEN_ID`, `RELAY_TOKEN_GROUP_KEY`,
  `RELAY_TOKEN_EXPIRY`, `RELAY_ADMIT`, `API_UNSIGNED`, `API_SIGNER_PLAYER`, `API_OWNER`, `API_FRIENDS_ANY`, plus
  `TICKET_NAME`, `TICKET_STEAM_NAME`, `FRIENDS_SAVE_LOST`).
- **Kick and ban** (`ban_test.cpp`, `keys_test.cpp`): 8 mutants: `BAN_PASS`, `BAN_SIGN_IN`, `BAN_SAVE_LOST`,
  `BAN_KEEP_SESSION`, `BAN_KEEP_PASSES`, `BAN_API`, `BAN_RELAY_KEEP`, `RELAY_EVICT`.
- **Builder names** (`names_test.cpp`, `test_names.py`, `keys_test.cpp`): 3 mutants: `LOOKUP_HOME_MISSING`,
  `LOOKUP_LOCAL_SUFFIX`, `LOOKUP_CUT`.
- **OpenStrand link (objects)** (`link_test.cpp`, `front_test.cpp`, `test_link.py`): 18 mutants: `LINK_KEEP_ID`,
  `LINK_DUPLICATE`, `LINK_PASS_IMPORTED`, `LINK_ECHO`, `LINK_IMPORT_OWN`, `LINK_IMPORT_OWNER`, `LINK_FILTER_TYPE`,
  `LINK_FILTER_OWNER`, `LINK_FILTER_AREA`, `LINK_FILTER_AGE`, `LINK_NO_PRUNE`, `LINK_FORGET_ANY`, `LINK_CAP`,
  `LINK_SIZE`, `LINK_STRICT`, `LINK_LIKES`, `LINK_VERSION`, `FRONT_LINK_KEY`.
- **Relay (rosters, rates, caps)** (`relay_test.cpp` (100 players, 30 % loss), `test_relay.py`): 11 mutants: `RELAY_NO_TOKEN`,
  `RELAY_REBIND`, `RELAY_NO_HYSTERESIS`, `RELAY_AREA`,
  `RELAY_NO_POSITION`, `RELAY_NO_TIMEOUT`, `RELAY_NO_LEAVE`, `RELAY_NO_RATE`, `RELAY_PLAYER_CAP`, `RELAY_HELLO_STALE`,
  `RELAY_ROSTER_ONCE`.
- **Relay (broadcast, near cap, marks, signals, scans, steer, race)** (`broadcast_test.cpp`, `test_broadcast.py`):
  Broadcast/cap/marks/signals: `RELAY_BCAST_BUILD`, `RELAY_BCAST_SPOOF`, `RELAY_BCAST_ORDER`,
  `RELAY_BCAST_STAMP`, `RELAY_BCAST_ANIMATION_FAR`, `RELAY_BCAST_TELEPORT`, `RELAY_BCAST_INTEREST`, `RELAY_BCAST_ROSE`,
  `RELAY_BCAST_BUDGET`, `RELAY_BCAST_ENTER_STATE`, `RELAY_BCAST_STATE_OLD`, `RELAY_BCAST_FETCH_FAR`, `RELAY_NEAR_CAP`,
  `RELAY_NEAR_NEAREST`, `RELAY_NEAR_HYSTERESIS`, `RELAY_NEAR_HIDDEN`, `RELAY_NEAR_FRIENDS_FIRST`, `RELAY_SHOW_FRIENDS`,
  `RELAY_SHOW_NOBODY`, `RELAY_SHOW_HELLO_FIRST`, `RELAY_MARK_FAR`, `RELAY_MARK_HIDDEN`, `RELAY_MARK_RATE`,
  `RELAY_MARK_ANY_SOURCE`, `RELAY_SPOT_YAW`, `RELAY_SIGNAL_RATE`, `RELAY_SIGNAL_REACH`, `RELAY_SIGNAL_HIDDEN`,
  `RELAY_SIGNAL_LIKE_ANY`, `RELAY_RESCUE_REACH`, `RELAY_SCAN_LIKE`, `RELAY_STEER_RULE`, `RELAY_STEER_RATE`,
  `RELAY_STEER_REACH`, `RELAY_STEER_HIDDEN`, `RELAY_RACE_EVERY`, `RELAY_RACE_REACH`, `BCAST_CLIENT_RACE_OWN`.
- **Fight channel & link fights** (`fight_test.cpp`, `fight_link_test.cpp`, `mod/fights_test.cpp`, `mod/test_fights.py`,
  `mod/test_fights_group.py`): `fight_test.cpp`: 10 mutants (`RELAY_FIGHT_REACH`, `RELAY_FIGHT_OWNER_GONE`,
  `RELAY_FIGHT_ONE_ROLE`, `RELAY_FIGHT_CAP`, `RELAY_FIGHT_STATE_ANY`, `RELAY_FIGHT_UNJOINED`, `RELAY_FIGHT_SOURCE`,
  `RELAY_FIGHT_VISITOR_STATE`, `RELAY_FIGHT_SILENT`, `RELAY_BCAST_SPOOF`). `fight_link_test.cpp`: `LINK_FIGHT_SEND_OFF`,
  `LINK_FIGHT_TAKE_OFF`, `LINK_FIGHT_SOURCE`, `LINK_FIGHT_DEMOTE`, `LINK_FIGHT_RETRY`, `LINK_FIGHT_CLOSE`,
  `RELAY_FIGHT_HANDOFF`, `RELAY_FIGHT_TWO_OWNERS`.
- **Link presence** (`presence_test.cpp`, `test_presence.py`): 14 mutants: `LINK_PRESENCE_MAC`, `LINK_PRESENCE_REPLAY`,
  `LINK_PRESENCE_REMAP`, `LINK_PRESENCE_LOCAL_FIRST`, `LINK_PRESENCE_STATE_ANY`, `LINK_PRESENCE_BUILD`,
  `LINK_PRESENCE_NAME`, `LINK_PRESENCE_INTEREST`, `LINK_PRESENCE_BUDGET`, `LINK_PRESENCE_TIMEOUT`, `LINK_PRESENCE_GONE`,
  `LINK_PRESENCE_REEXPORT`, `LINK_PRESENCE_CLOCK`, `RELAY_NEAR_LINKED`.
- **Link events & link signals** (`link_events_test.cpp`, `link_signals_test.cpp`, `test_link_events.py`): Events:
  `LINK_EVENTS_EXPORT`, `LINK_EVENTS_IMPORT`, `LINK_EVENTS_POLICY_OUT`, `LINK_EVENTS_POLICY_IN`,
  `LINK_EVENTS_OBJECT_OUT`, `LINK_EVENTS_OBJECT_IN`, `LINK_EVENTS_AUTHORITY`, `LINK_EVENTS_LEADER`,
  `LINK_EVENTS_TIMEOUT`, `LINK_EVENTS_ATOMIC`, `LINK_EVENTS_PEER`. Signals: `LINK_SIGNAL_SEND_OFF`,
  `LINK_SIGNAL_TAKE_OFF`, `LINK_SIGNAL_SOURCE`, `LINK_SIGNAL_RATE`, `LINK_SIGNAL_REACH`, `LINK_SIGNAL_HIDDEN`,
  `LINK_SIGNAL_LIKE_ANY`, `LINK_SCAN_ACROSS`.
- **Map & pins** (`map_test.cpp`, `pins_test.cpp`): Map: `MAP_TOKEN`, `MAP_OFF`, `MAP_STALE`, `MAP_SELF`, `MAP_CHOICE`,
  `MAP_AREA`, `MAP_NEAREST`. Pins: `PINS_TOKEN`, `PINS_OFF`, `PINS_OWN`, `PINS_STALE`, `PINS_CHOICE`, `PINS_AREA`,
  `PINS_NEAREST`, `PINS_PLACE`, `PINS_RATE`, `PINS_KICK`.
- **Server-world tagging** (`serverworld_test.cpp`): 8 mutants: `WORLD_ID_UNTAGGED`, `COLLECTION_ID_UNTAGGED`,
  `WORLD_NO_HAND_BACK`, `WORLD_BACK_AS_OWN`, `WORLDIDS_TOKEN`, `WORLDIDS_ALL`, `WORLDIDS_UNSERVED`, `WORLD_REFRESH_AS_OWN`.
- **Live built, social likes & signs** (`built_test.cpp`, `structure_social_test.cpp`, `signs_test.cpp`): Built:
  `BUILT_TOKEN`, `BUILT_OWN`, `BUILT_SINCE`, `BUILT_UNSERVED`, `BUILT_GONE`, `WORLD_STAMP_INDEX`. Social: `SOCIAL_NAME`, `SOCIAL_STAMP`,
  `SOCIAL_CURSOR`. Signs: `SIGNS_TOKEN`, `SIGNS_SINCE`, `SIGNS_KINDS`, `SIGNS_OWN`, `SIGNS_UNSERVED`,
  `SIGNS_LIKES_UNSHOWN`, `SIGNS_LIKE_UNLISTED`.
- **World events, orders, supply, wear, voidouts, cargo** (`built_test.cpp`, `voidouts_test.cpp`): Events: `EVENTS_OFF`,
  `EVENTS_UNLIMITED`, `EVENTS_TOKEN`, `EVENTS_OWN`, `EVENTS_FOREVER`, `EVENTS_REPLAY_HOUR`, `EVENTS_PARTY`,
  `EVENTS_LEADER`, `EVENTS_ORDERS_RULE`, `EVENTS_SUPPLY_RULE`, `EVENTS_SUPPLY_UNLIMITED`, `SUPPLY_SAVE_LOST`,
  `EVENTS_WEAR_RULE`, `EVENTS_WEAR_DATA`, `EVENTS_WEAR_UNLIMITED`, `EVENTS_WEAR_STALE`, `EVENTS_WEAR_BUILDER`,
  `EVENTS_WEAR_AUTHORITY`. Voidouts: `VOIDOUT_PAYLOAD`, `VOIDOUT_EXPIRES`, `VOIDOUT_SAVE`, `VOIDOUT_PAGE`. Cargo:
  `CARGO_FOREVER`, `CARGO_OFF`, `CARGO_UNLIMITED`, `CARGO_TOKEN`, `CARGO_OWN`, `CARGO_SAVE_LOST`.
- **Vehicles, hand-overs & deliveries together** (`vehicles_test.cpp`, `handover_test.cpp`, `together_test.cpp`):
  Vehicles: `VEHICLES_FOREVER`, `VEHICLES_OFF`, `VEHICLES_BACK_ANYONE`, `VEHICLES_TAKE_OWN`, `VEHICLES_UNLIMITED`,
  `VEHICLES_TOKEN`, `VEHICLES_OWN`, `VEHICLES_SAVE_LOST`. Hand-over/loads: `HANDOVER_TWICE`, `HANDOVER_WITHDRAW_LATE`,
  `HANDOVER_NOT_YOURS`, `HANDOVER_FAR`, `HANDOVER_VOID_RELEASE`, `HANDOVER_FOREVER`, `HANDOVER_SAVE_LOST`,
  `HANDOVER_OFF`, `HANDOVER_TOKEN`, `HANDOVER_OWN`, `HANDOVER_REF`, `LOAD_ANYONE`, `LOAD_TWICE`, `LOAD_FAR`, `LOAD_OFF`.
  Together: `TOGETHER_FAR`, `TOGETHER_TWICE`, `TOGETHER_RULE`, `TOGETHER_TOKEN`, `TOGETHER_SELF`, `TOGETHER_AWAY`,
  `TOGETHER_OTHERS`, `TOGETHER_FOREVER`, `TOGETHER_SAVE_LOST`, `TOGETHER_UNLIMITED`.
- **Challenges & collections** (`challenges_test.cpp`, `test_challenges.py`, `collection_test.cpp` (sanitizers +
  fuzzer), `collections_test.cpp`, `test_collections.py`): Challenges: 6 mutants (`CHALLENGE_LIMITS`, `CHALLENGE_SAME`,
  `CHALLENGE_VERIFY`, `CHALLENGE_BEST`, `CHALLENGE_UNSIGNED`, `CHALLENGE_POLICY`). Collections: 22 mutants (listed in
  [verification/tools.md](../verification/tools.md#collections)) plus `MUTANT_COLLECTION_CREATOR_SELF`.
- **Statistics, rankings & dashboard** (`stats_test.cpp`, `broadcast_test.cpp`, `core/tests/broadcast.cpp`,
  `rankings_test.cpp`, `test_rankings.py`, `dashboard_test.cpp`, `test_dashboard.py`, `test_dashboard_ui.js` (Node)):
  Stats: `STATS_TOKEN`, `STATS_PRIVACY`, `STATS_REPLAY`, `STATS_SATURATE`, `STATS_TRAVEL_GAP`, `STATS_TELEPORT`,
  `STATS_SAVE`, `STATS_RELAY_HOOK`, `STATS_RELAY_LIKE`, `BCAST_STATS_ALONE`. Rankings: `RANKING_SEASON`, `RANKING_BEST`,
  `RANKING_ORDER`, `RANKING_OWN`, `RANKING_SAVE`, `RANKING_POLICY`, `RANKING_NAMES`, `RANKING_MEDALS_EMPTY`. Dashboard:
  access/privacy mutants in `test_mutants.py`.
- **Voice, travel, board, colours, ziplines, fast timers, swarm** (`voice_test.cpp`, `test_voice.py`, `travel_test.cpp`,
  `test_travel.py`, `board_test.cpp`, `colours_test.cpp`, `ziplines_test.cpp`, `mod/test_ziplines_world.py`,
  `fast_timers_test.cpp`, `swarm_test.cpp`): Voice: 10 mutants (`VOICE_RADIUS`, `VOICE_ECHO`, `VOICE_STALE`,
  `VOICE_AUTH`, `VOICE_RATE`, `VOICE_HIDDEN`, `VOICE_POLICY`, `VOICE_POSITION`, `VOICE_EPOCH`, `VOICE_ENDPOINT`).
  Travel: 8 mutants (`TRAVEL_TOKEN`, `TRAVEL_POLICY`, `TRAVEL_FRESH`, `TRAVEL_STATE`, `TRAVEL_AREA`, `TRAVEL_FRIENDS`,
  `TRAVEL_COOLDOWN`, `TRAVEL_KEYS_OFF`). Board: 4 mutants (`BOARD_OTHERS`, `BOARD_OFF`, `BOARD_FOREVER`, `BOARD_TOKEN`).
  Colours: 6 mutants (`COLOURS_JOIN`, `COLOURS_CHOICE`, `COLOURS_SAVE`, `COLOURS_TOKEN`, `COLOURS_STALE`,
  `COLOURS_UNIQUE`). Fast timers: `WORLD_FAST_TIMERS_DEFAULT_ON`. Swarm: `LOCKERS_SECOND_TAKE`, `HANDOVER_TWICE`.
