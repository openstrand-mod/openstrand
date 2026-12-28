# Wire protocol

The exact binary formats, state machines, timing rules and safety boundaries for OpenStrand's real-time presence core
(`core/`), peer-to-peer relay envelope (version 1) and broadcast relay envelope (version 2). For contributors and
developers implementing or auditing the wire layer. For build and test results, see
[docs/verification/launcher-proxy.md](../verification/launcher-proxy.md#core-wire-protocol).

The direct two-player link was retired on 2026-12-07. The mod no longer sends or accepts `HELLO`, `ACK`, `PING`,
`PONG`, `BYE` or the other protocol 1 datagrams between two games, and the `ds::Core` class (the handshake, ping and
delay state machine) is gone. What stays in `core/`: the protocol 1 codec (the 128-byte layout, `State`, flags, the
`CARGO` event codec and the animation, environment and enemy samples), the relay envelope and the broadcast envelope.
Group play uses the relay and broadcast envelopes (their payloads are protocol 1 presence, animation and event bytes).
The sections from "Protocol 1 wire format" to "Several peers" describe the retired link's rules and are kept as the
reference for the codec and as history.

- [Scope and build identity](#scope-and-build-identity)
- [Build and test commands](#build-and-test-commands)
- [Protocol 1 wire format](#protocol-1-wire-format)
- [Pairing, clocks, transport and lifecycle](#pairing-clocks-transport-and-lifecycle)
- [Frame sampling and safety boundary](#frame-sampling-and-safety-boundary)
- [Cargo events](#cargo-events)
- [Story-progress handshake extension](#story-progress-handshake-extension)
- [Optional environment samples](#optional-environment-samples)
- [Optional animation samples](#optional-animation-samples)
- [Optional enemy poses](#optional-enemy-poses)
- [Several peers](#several-peers)
- [Relay envelope](#relay-envelope)
- [Broadcast envelope](#broadcast-envelope)
- [Tests, mutants and adapter requirements](#tests-mutants-and-adapter-requirements)

## Scope and build identity

Each client owns its world. The core (`core/core.h`, `core/core.cpp`) sends only the local player's presentation state
and samples a remote body. It does not replicate orders, inventory, cargo entities, combat, AI, vehicles or save data.
It contains no game headers, addresses, assets, sockets or Windows APIs. Game-free tests of `core/` do not by
themselves establish compatibility with the running game.

`core/build_id.py` pins the first 16 bytes of SHA-256 over `core.h`, then `core.cpp`, each prefixed by its UTF-8
filename, a NUL byte and an 8-byte little-endian content length. The committed generated header `core/build_id.h`
(`ds::ModBuild`) is verified on every normal test and cross-compile build. After reviewing a production source change
in `core/`, run `python3 core/build_id.py --write`. In-process mod builds extend this manifest to every source of
`mod.dll` (`mod/build_id.py` generates `mod::WireBuild` at build time). The compiler and dependencies are not attested; the hash is a
compatibility pin, not authentication or proof of a trusted binary.

## Build and test commands

```sh
make -C core test mingw
ASAN_OPTIONS=detect_leaks=0 make -C core sanitize
# With a custom coop-anything playbook checkout:
make -C core HUB=/path/to/coop-anything test
```

Requirements: C++17 (`g++`) and Python 3; cross-compilation uses `x86_64-w64-mingw32-g++` (`mingw` builds an AMD64 COFF
object, not a runnable Windows test). In a traced environment, LeakSanitizer fails its process inspection;
`ASAN_OPTIONS=detect_leaks=0` disables leak checking only while keeping AddressSanitizer and UndefinedBehaviorSanitizer
active. The [coop-anything](https://github.com/cranebeaker/coop-anything) checkout at `HUB` supplies the shared lossy
link model and RNG (`tools/fuzz/src/net.cpp`, `net.h`, `rng.h`).

## Protocol 1 wire format

All eleven packet types share the same 128-byte header and travel as one UDP datagram each. All types except
`ANIMATION` and `ENEMIES` are exactly 128 bytes. Integers are explicitly little endian; signed values use two's
complement. No packed structs, float bit patterns, pointer casts or native padding appear on the wire. Reserved bytes
must be zero. Fields unused by a packet type are ignored after common validation; the encoder fills them with default
values (including health and stamina `255`). Receivers do not require ignored fields to be zero.

| Offset | Bytes | Field and allowed range |
|---|---:|---|
| 0 | 4 | Magic ASCII `DSP1` (`0x31505344`) |
| 4 | 2 | Protocol version, exactly `1` |
| 6 | 1 | Kind, `1..11` (see [Packet kinds](#packet-kinds)) |
| 7 | 1 | Sender role: `host=1`, `client=2`; peer must have the opposite role |
| 8 | 2 | Datagram length (see [Packet kinds](#packet-kinds)); must match the received length |
| 10 | 2 | Reserved zero |
| 12 | 4 | Steam game build, exactly `13300582` |
| 16 | 16 | Exact `ModBuild` source hash in `core/build_id.h` (adapters send `WireBuild`) |
| 32 | 8 | Nonzero shared session ID; must equal configured session |
| 40 | 8 | Nonzero sender connection nonce |
| 48 | 8 | Recipient nonce echo: `0` on `HELLO`, exact recipient nonce otherwise |
| 56 | 4 | `PRESENCE` sequence, modulo 2^32; first value arbitrary, subsequent delta `1..2^31-1` |
| 60 | 2 | State flags, bits `0..13` only (see below) |
| 62 | 1 | Adapter action ID `0..31` (not a game memory ID) |
| 63 | 1 | Normalised animation phase, `0..255` mapping `0..1` inclusive |
| 64 | 8 | Sender monotonic timestamp in milliseconds, `0..2^53` |
| 72 | 12 | `x`, `y`, `z`: three signed `i32` centimetres, each `-10,000,000..10,000,000` |
| 84 | 6 | `vx`, `vy`, `vz`: three signed `i16` cm/s, each `-10,000..10,000`; speed `<= 100.02 m/s` after quantisation |
| 90 | 2 | Signed `i16` yaw, `-32767..32767` maps to `-pi..pi`; `-32768` rejected |
| 92 | 1 | Normalised health, `0..255` |
| 93 | 1 | Normalised stamina, `0..255` |
| 94 | 1 | `BYE` reason: `0=normal`, `1=local shutdown`, `2=incompatible`, `3=adapter unavailable` |
| 95 | 1 | Reserved zero |
| 96 | 8 | `PING`/`PONG` `t0`: initiator send time, ms, `0..2^53` (`HELLO`/`HELLO_ACK`: see below) |
| 104 | 8 | `PONG` `t1`: responder receive time, ms, `0..2^53` |
| 112 | 8 | `PONG` `t2`: responder send time, ms, `0..2^53` |
| 120 | 4 | FNV-1a 32-bit checksum over the whole datagram, treating bytes `120..123` as zero |
| 124 | 4 | Reserved zero |

### Packet kinds

| Kind | Name | Length (bytes) |
|---:|---|---|
| 1 | `HELLO` | 128 |
| 2 | `HELLO_ACK` | 128 |
| 3 | `PRESENCE` | 128 |
| 4 | `PING` | 128 |
| 5 | `PONG` | 128 |
| 6 | `BYE` | 128 |
| 7 | `CARGO` | 128 |
| 8 | `CARGO_ACK` | 128 |
| 9 | `ENVIRONMENT` (optional) | 128 |
| 10 | `ANIMATION` (optional) | 128 plus payload, at most 1,252 |
| 11 | `ENEMIES` (optional) | 128 plus payload, at most 1,252 |

The checksum covers the whole datagram, payload included.

### Value envelopes and flags

- **Position envelope:** +/-100 km on each axis, 1 cm resolution. This is a conservative protocol envelope for
  kilometre-scale regions, not a measured engine coordinate limit. Adapter convention is metres, Y up, yaw in radians
  around Y. Convert and validate before supplying state; never reinterpret raw engine floats.
- **Velocity envelope:** up to 100 m/s to accommodate vehicles; adjust only with live evidence and a compatible
  protocol/build change.
- **Local vs remote clamping:** local finite position, velocity, phase, flags and action inputs are clamped; local
  velocity magnitude is capped at 100 m/s; yaw wraps. Any `NaN` or infinity drops the entire local sample. Incoming
  values outside the envelope are dropped, never silently clamped into a plausible remote pose.
- **Health and stamina:** bounded bytes (`0..255`); mapping from game maxima is adapter work.
- **State flags:** bit 0 sprinting, bit 1 crouching, bit 2 carrying cargo, bit 3 in vehicle, bit 4 in private room, bit
  5 explicit teleport, bit 6 `ProgressMismatch` (see [Story-progress handshake
  extension](#story-progress-handshake-extension)), bit 7 down, bit 8 caught by BTs, bit 9 calling out, bit 10 riding along
  on somebody's truck, bit 11 sitting down to rest, bit 12 holding the breath (what a BT does not hear), bit 13
  playing a job whose players the enemies of the world leave alone. Higher bits are invalid.
- **Teleport and motion bounds:** the teleport flag authorises a position discontinuity. The first teleport is accepted,
  then at most one every 5 s by receiver time. An ordinary position delta cannot exceed
  `100 m/s * min(sender elapsed, 2 s) + 0.5 m`. The initial sample establishes a baseline. Teleport flags must mark
  actual discontinuities and must not remain set on every tick. Lost teleport announcements are not made reliable: the
  adapter must reannounce a failed relocation after the cooldown or reconnect with a fresh nonce; remote motion may
  freeze until recovery rather than accepting an unflagged jump.

## Pairing, clocks, transport and lifecycle

Create `Core(Config, StateProvider, Transport)` with opposite roles, the same nonzero random out-of-band session ID,
and different random nonzero initial nonces. Never reuse a session/nonce tuple across processes. Inject monotonic
milliseconds into all calls from a single serialised owner thread. Different clock origins are supported; clock
discontinuities and drift are not. Restrict clocks to 2^53 ms. The adapter must queue networking onto the game-safe
thread, validate buffer ownership and filter the configured source endpoint before calling `receive`; no network
discovery or untrusted peer admission is implemented in the core.

### Handshake and timeouts

- `HELLO` retries every 250 ms. A valid opposite-role `HELLO` receives `HELLO_ACK` echoing the sender's nonce.
- Only an ACK to a previously sent `HELLO` with the current recipient echo establishes pairing.
- Duplicate `HELLO`/`HELLO_ACK` does not clear snapshots or extend liveness.
- A different nonce cannot replace a connected peer; timeout or explicit disconnect is required.
- Build, protocol version and session checks run before pairing.
- `receive` returns a typed error and `reason(error)` provides text including `game/mod build mismatch`,
  `protocol version mismatch` and `wrong session`. Surface these in the adapter UI or log rather than reporting only a
  timeout. No rejection amplification packets are sent for malformed or mismatched data.

### Times out of order

`tick`, `receive` and `frame` take the caller's monotonic milliseconds; the caller should pass the same reading to
every call in one pass. The core tolerates out-of-order readings: a `tick` timestamp earlier than the last receive's is
not treated as silence (the 3 s timeout still counts from that receive), and a teleport received at a timestamp earlier
than the last teleport's counts as inside its 5 s cooldown (mutant `clockOrder`). All other time comparisons (render
age, delay slew, `PONG`, environment and enemy rates) are ordered.

### Clocks, send rates and disconnection

- `PING` is sent once per second with `t0`; `PONG` echoes `t0` with `t1` and `t2`. Only a single outstanding ping is
  matched; replays, negative processing duration, negative RTT and RTT above 2 s are rejected.
- `RTT = (t3 - t0) - (t2 - t1)`; remote-minus-local offset = `((t1 - t0) + (t2 - t3)) / 2`. The first matched sample
  anchors the remote clock; later samples update RTT while keeping the timeline stable. Before anchoring, presence uses
  arrival time.
- Accepted presence timestamps must strictly increase; after anchoring, a timestamp must map within +/-2 s of arrival
  and later than the previous buffered sample. Asymmetric delay biases the offset estimate. If a clock jumps, reconnect
  explicitly.
- Reconnect resets offset, sequence, snapshot buffer, teleport history and local send state, and increments the local
  nonce (overflow fails closed).
- Persistent reordering cannot grow memory: the buffer holds at most 64 accepted snapshots. Duplicate or older sequences
  never refresh state or liveness.
- Connected `PRESENCE` sends run at most at 20 Hz on quantised-significant change, with a 500 ms unchanged-state
  refresh. Read failures, cutscenes and loading suppress `PRESENCE` while handshake and ping traffic continue; no stale
  local transform is sent.
- A silent peer times out after 3 s without accepted `PRESENCE` or matched `PONG` (`PING` replays do not extend
  liveness), then retries pairing with a fresh nonce.
- `BYE` immediately clears state and rotates the nonce; explicit `disconnect` sends `BYE` once. No reliable delivery or
  close acknowledgement is promised for `BYE`. Repeated `BYE` or old-session traffic cannot affect the new connection.
- **UDP ports (retired with the link):** the link bound `49000 + slot` and the keys `udp_port` and `peer_udp_port` named other ports; both are ignored now.

## Frame sampling and safety boundary

`sample(buffer, now, delayMs, extrapolateMs)` is pure; `Core::render` invokes it with a configurable `0..1000 ms` delay
(default 120 ms) and a 150 ms extrapolation cap.

- **Interpolation:** between eligible snapshots, the sampler interpolates position and velocity, shortest-path yaw, and
  cyclic animation phase when the action ID is unchanged. Discrete flags and actions come from the earlier sample.
- **Height transitions and snapping:** height blends on slopes and steps (at most 1 m per interval and 8 m/s vertical).
  A larger or faster height change (ledge, fall, lift), a private-room boundary, a gap over 8 m, or a teleport holds
  the old pose and snaps at the new sample time, setting `snapped`.
- **Extrapolation:** there is no vertical extrapolation. Horizontal dead reckoning stops at 150 ms and freezes at that
  endpoint; velocity integration never accumulates across frames.
- **Staleness and hiding:** after 500 ms without a pose, mark stale; after 1500 ms, hide the body (a partner entering a
  cutscene or loading freezes then disappears despite live `PONG`s). A private-room flag hides immediately. Local
  loading or cutscene state also hides the remote body in `frame`. After resuming, require a valid transform and an
  explicit teleport when changing location or region.
- **Adapter responsibilities:** apply sampled positions directly; do not add a second smoothing filter that sweeps
  through a floor or across a teleport. The sampler knows nothing of collision geometry, world streaming, bridges,
  support surfaces or region identity. The adapter must verify a compatible loaded region and valid placement, hide on
  uncertainty, and keep the remote body visual-only (no gameplay collision, damage, inventory access, AI authority or
  save effects).
- **Security boundary:** malformed packets cannot invoke game functions, address arbitrary memory, select arbitrary
  animation IDs, allocate unbounded snapshots, carry game files or mutate world/save state through this API. FNV-1a
  detects accidental corruption only. **Protocol 1 is not authenticated:** an attacker who can spoof the accepted
  endpoint and learn or guess the session ID and nonces can forge checksums and build pins, impersonate a peer, move
  the visual body within the envelope (including one valid teleport per 5 s), consume CPU, send `BYE` or deny service.
  Do not expose this transport on the internet. On hostile networks the adapter needs per-frame receive budgets and
  authenticated transport.

## Cargo events

Shared-world events travel as `CARGO=7` and `CARGO_ACK=8` on the 128-byte layout after the handshake, with the
standard session, nonce and build checks.

| Field | `CARGO` (7) | `CARGO_ACK` (8) |
|---|---|---|
| `56` sequence | Event number `1, 2, 3...` per connection | Event number acknowledged |
| `62` action | Event type (below) | Ignored |
| `72` position, `90` yaw | World position and yaw in adapter axes | Ignored |
| `96` `t0` | Cargo item hash, `0..2^32-1` | Ignored |
| `104` `t1` | Nonzero sender event id, stable across reconnections, `< 2^53` | Ignored |
| `112` `t2` | Shared object id (`< 2^53`; `0` = none) | Ignored |

Event types: `1` cargo placed in the world; `2` shared cargo taken (the partner removes its copy); `3` structure
built; `4` structure dismantled; `5` map ping, a marker at `position` with `t2` = the ping's id and `t0` = 0. Adapters
define further types, such as `6`, `7`, `10`, `16` and `24`. The shared object id in `t2` is the same in both worlds,
chosen by whoever placed the object.

Delivery is reliable, ordered and at most once per connection. The sender retransmits the oldest unacknowledged event
every 200 ms. The receiver accepts only the next expected sequence, acknowledges it, and re-acknowledges repeats of
older sequences (in case an earlier `CARGO_ACK` was lost). Gaps are neither delivered nor acknowledged. On reconnection,
sequence numbers restart at `1` and undelivered events are retained and renumbered. The receiver remembers the last
4,096 delivered event IDs for the lifetime of the `Core` object so an event whose ACK was lost across a reconnect is
not delivered twice (mutant `cargoOnce`; mutants `cargoOrder` and `cargoAck` remove ordering and ACK matching).

All `t`-fields must stay below 2^53 or the receiver rejects the frame as an invalid time. The core's own event IDs mix
33 bits from the nonce above a 20-bit counter (`cargo_id_fits_random_nonce`).

## Story-progress handshake extension

`HELLO` and `HELLO_ACK` overlay bytes `96..119` (unused clock fields):

- Bytes `96..99`: little-endian `u32` episode resource index (`0xffffffff` = unknown).
- Bytes `100..103`: little-endian `u32` progress ID (`0xffffffff` = unknown).
- Byte `104`: sender's progress policy (`0` warn, `1` refuse). The mod always sends `0` (warn); the `progress_mismatch`
  key that chose it was removed in 0.3.5.
- Bytes `105..119`: reserved zero.

These fields are descriptive observations; they never replicate or modify story state. A known difference in either
comparable field is a mismatch; fully known equal fields are equal; all other cases are unknown. Unknown is never
inferred equal and never refused. If either peer requests refusal, a known mismatch rejects both `HELLO` and
`HELLO_ACK` before pairing. Otherwise pairing proceeds, `Core::progressStatus`, `localProgress` and `peerProgress`
expose the handshake snapshot, and presence bit 6 (`ProgressMismatch`) marks a warning. The receiver computes its
rendered warning from the handshake rather than trusting the peer's flag. Duplicate ACKs neither change metadata nor
create a new connection. Reconnect clears metadata, re-evaluates progress and increments `connectionSerial`.

Providers may defer initial pairing via `readyForSession` (the game adapter waits for the first readable local pose and
bounded progress observation so the title screen cannot stand in for a loaded save). Failed progress discovery yields
an explicit unknown observation and permits pairing. The adapter refreshes observations once per second; the accepted
handshake snapshot stays fixed until reconnect.

## Optional environment samples

`ENVIRONMENT=9` is a 128-byte latest-value sample with no acknowledgement, retransmit queue or cargo sequence
dependency. Standard build, session, endpoint and handshake/nonce checks apply.

- **Authority:** only the host sends; only the client receives.
- **Fields:** `sequence` (bytes `56..59`) is a strictly advancing nonzero serial; `stamp` (`64..71`) is sender
  monotonic milliseconds; `t0` (`96..103`) is integer milliseconds since midnight in `[0, 86400000)`. `t1`, `t2` and
  presence/cargo fields are reserved/default (position, velocity, yaw, flags, action, phase and reason zero; health and
  stamina `255`). Weather has no payload.
- **Rates and expiry:** the host sends at most one sample per 30 s, including across reconnects (a lost sample waits
  for the next period). The client requires an established ping clock mapping, a timestamp within 2 s of mapped local
  time, a fresh sequence and a strictly advancing remote stamp. `latestEnvironment` expires after 2 s and resets on
  disconnect. Environment samples never refresh liveness. The adapter independently controls native-call eligibility
  and keeps its own 30 s apply limit across reconnects. No extrapolation is performed. A first sample sent before clock
  anchoring may be rejected; allow the next period before diagnosing failure.

## Optional animation samples

`ANIMATION=10` carries porter animation controls (`mod/controls.h`), held cases, vehicle joints and towed floating
carriers on the presence timeline. It appends a variable-length payload after the 128-byte header (bytes `96..119`
reserved zero), up to 1,252 bytes total (under a 1,280-byte path MTU):

```text
[u8 n][held: n bytes][rose: n bytes]
[u8 m][m x (u8 index, f32 little endian)]
[u8 k][k x (u32 item, u8 tag, 3 x i16 mm, u48 rotation)]
[u8 j][u16 skeleton (present only when j > 0)][j x (u16 index, 4 x i16 rotation, 3 x i16 mm)]
[u8 c][c x (3 x i32 mm, u48 rotation, u8 flags)]
```

- **Booleans:** `n <= 32` bytes of bit flags. `held` is each bit when sampled; `rose` marks any bit that transitioned
  off-to-on on any frame since the previous sample (preserving one-frame pulses).
- **Floats:** sparse list (`m` entries); zero is omitted, indices strictly increase and stay below `192`, values are
  finite, nonzero and `|v| <= 1e6`.
- **Held cases:** `k <= 2` cases in the hands, relative to the porter's root; `item` nonzero; each coordinate within
  +/-3 m; `tag` and `u48` rotation packing belong to the adapter.
- **Vehicle joints:** `j <= 48` joints; indices strictly increase and stay below `skeleton`.
- **Floating carriers:** `c <= 2` towed carriers as offsets from the porter's root in game axes, each coordinate within
  +/-100 m.
- **Length:** datagram length must match the parsed structure exactly.

Either side sends while connected and ungated, at most every 50 ms, and an unchanged sample at most every 500 ms
(`sendAnimation` returns whether it sent so the caller knows when to reset `rose`). The stamp is the local pose sample
time. Receivers require ping clock mapping, a stamp within 2 s of mapped local time, a fresh sequence and an advancing
stamp, and buffer up to 64 samples. `takeAnimation` returns the sample due at the presence delay, OR-merging `rose`
across every sample passed since the previous take (delivering each pulse once), or nothing if none is due or the due
sample is over 1 s old. When the next sample has also arrived, `takeAnimation` returns `between`, `next` and `fraction`
(`0..1`) for continuous blending. Animation samples never refresh liveness; disconnect clears the buffer.

## Optional enemy poses

`ENEMIES=11` carries enemy positions from the host to the client so the client adapter can align its enemies. Header
bytes `96..119` are zero. After the 128-byte header:

- `u8 count` (`0..12`).
- `count` entries of 22 bytes each: 56-bit adapter identity (nonzero, `< 2^52`, strictly increasing within the sample),
  position as three `i32` centimetres in game axes (each within +/-100 km), heading as `i16` (`pi / 32767`), and one
  byte of adapter flags (low 4 bits only).
- Total datagram length is exactly `129 + 22 * count` bytes.

Delivery is unreliable (no retries, no ACK). Only a connected host sends (`sendEnemies`, at most every 100 ms; invalid
samples are refused). Only a client accepts from its host; samples that are not strictly newer (sequence and stamp) or
whose stamp does not map within 2 s of the receiver's clock are refused. `latestEnemies` returns the newest sample with
its age, or nothing once older than 1 s or after reconnect. Enemy samples do not extend presence liveness.

## Several peers

The core can run one unchanged `Core` per other player without changing `core.h`, `core.cpp` or protocol 1 (the mod's
pairs mode did, until it was removed in 0.3.5; the mod now uses the [broadcast envelope](#broadcast-envelope)). The
adapter chose per-pair parameters:

- **Role:** each player has a 64-bit relay ID. In any pair, the lower ID is `Host` and the higher is `Client`
  (`pairRole`). Host-only packets (`ENVIRONMENT`, `ENEMIES`) are never sent between peers and are dropped before the
  core if received.
- **Session:** `pairSession(session, a, b)` mixes the group session ID with both player IDs symmetrically (never zero),
  so a datagram misrouted to another pair's core fails as `wrong session`. This is a consistency check, not
  authentication.
- **Nonce:** fresh OS entropy per session object.
- **Story progress:** carries `unknown` progress and `warn` policy so peers with independent saves never warn or refuse.
- **Build identity:** adapter `WireBuild` travels in bytes `16..31`, checked on arrival; the core sees its own pin.
- **Reliable events (`CARGO`):** name (type `10`) is always exchanged. Opt-in visual settings allow gear (`others_gear`,
  type `7`) and carried cargo (`others_carry`, types `6` and `16`). All other types (and disabled visual types) are
  acknowledged by the core so the ordered stream continues, then discarded by the adapter so another player cannot
  modify the local world.
- **Teleport flag:** held per session until a `PRESENCE` carrying it has been sent to that peer, then cleared (history: the pairs mode).

Routing is performed by the carrier, which delivers each datagram tagged with its sender ID; unknown sender IDs are
dropped. Upstream bandwidth scales linearly with the number of nearby players `N` (up to 20 Hz presence plus up to
20 Hz animation per peer). [Broadcast envelope](#broadcast-envelope) avoids this N-way fan-out.

## Relay envelope

`core/relay.h` (header-only, game-free; envelope version 1) wraps protocol 1 datagrams when routed through an OpenStrand
server (`openstrand-server --relay-port`). Each game still runs one `Core` per nearby peer. `relay.h` is not part of
`core/build_id.py` (it is in `mod/build_id.py`).

Every datagram begins with an 8-byte little-endian header; reserved bytes must be zero.

| Offset | Bytes | Field |
|---|---:|---|
| 0 | 4 | Magic ASCII `DSR1` |
| 4 | 2 | Envelope version, exactly `1` |
| 6 | 1 | Type, `1..7` |
| 7 | 1 | Reserved zero |

| Type | Direction | Size (bytes) | Purpose |
|---|---|---:|---|
| `HELLO` 1 | Player to server | 112 | Join, keep-alive, position, roster acknowledgement |
| `WELCOME` 2 | Server to player | 32 | Answer to a `HELLO` |
| `REFUSED` 3 | Server to player | 24 | Refusal of a `HELLO` |
| `ROSTER` 4 | Server to player | 20 + events | Players entering and leaving |
| 5, 6 | | | Retired (`DATA` and `RELAYED` of the pairs mode, removed in 0.3.5): refused as an unknown type |
| `BYE` 7 | Player to server | 48 | Leaving |

Bodies after the 8-byte header:

- `HELLO`: `u64` player id (nonzero); `token[32]`; `u32` hello sequence; `u32` roster stream; `u32` roster ack; `u32`
  area; `u8` flags (`1` = position present); `reserved[3]`; `i32[3]` position (cm); `nickname[32]`.
- `WELCOME`: `u64` player id; `u32` echoed `HELLO` sequence; `u32` roster stream; `u16` enter metres; `u16` leave
  metres; `u16` timeout seconds; `u16` nearby player count.
- `REFUSED`: `u64` player id; `u32` echoed `HELLO` sequence; `u8` reason (`1` server full, `2` id in use at another
  address); `reserved[3]`.
- `ROSTER`: `u32` roster stream; `u32` first event sequence; `u8` count (`1..24`); `reserved[3]`; `count` x (`u8`
  event `1=enter, 2=leave`, `u64` player id, `u8 n` `0..32`, `nickname[n]`).
- `BYE`: `u64` player id; `token[32]`.

### Field rules and validation

- **Token:** group secret (or relay token under player keys), at most 32 characters from `[A-Za-z0-9_-]`,
  zero-padded. Travels unencrypted: it keeps strangers who reach the address from joining, not someone who can read
  the traffic.
- **Position:** core `State` axes (metres, Y up), signed `i32` centimetres within +/-100 km. When flag bit 0 is clear,
  all three coordinates must be zero and the player is near nobody (loading or cutscene).
- **Area:** `u32` map/area identifier defined by the adapter (`0` if none); players in different areas are never near.
- **Nickname:** up to 32 bytes, no control bytes, zero-padded in `HELLO`; relayed verbatim in `ENTER`.
- **Player ID:** nonzero 64-bit ID chosen by the adapter and stable for a session.
- **Refusal rules:** `parse` rejects whole datagrams shorter than 8 or longer than 1,268 bytes, wrong
  magic/version/type, nonzero reserved bytes, wrong fixed size, player ID `0`, position out of envelope or nonzero
  without flag, invalid text bytes or nonzero trailing padding, or `ROSTER` events not filling
  the exact length. Encoders throw on the same violations.

### Reliable roster stream

`ENTER` and `LEAVE` events are numbered from `1` within a server-chosen *stream*. The server resends unacknowledged
events (up to 24 per datagram, oldest first) on each event and with every `WELCOME`. The client applies only the next
expected sequence and echoes the last applied sequence (`ack`) and stream number in every `HELLO`. A `WELCOME` with a
different stream number means the server reset state for this player (timeout or restart): the client emits `LEAVE` for
everyone and restarts at `0`. Sending `HELLO` with stream `0` requests a fresh stream. `WELCOME` and `REFUSED` carry
the `HELLO` sequence they answer; the client accepts them in order, once, and only for a `HELLO` it sent.

## Broadcast envelope

`core/broadcast.h` (header-only) and `core/broadcast_client.*` (`ds::broadcast::Client`) define envelope version 2.
Instead of running a `Core` per pair, each game publishes presence and animation once per tick to the OpenStrand server
(`world/relay.h`), which packs nearby players' updates into `FRAME` datagrams stamped on the server clock. Slowly
changing visual state (name, gear, carried items, case placement) is cached by the server and distributed as versioned
`SHARE` messages. `ds::broadcast::Client` reuses protocol 1's encoder, decoder and sampler without instantiating `Core`.

Envelope version 3 on the same UDP port is spoken only between relays of linked servers (`world/presence.h`;
[server-api.md](server-api.md#udp-presence-v3---link-presence)); games never send or receive version 3 and see
linked-server players as ordinary version 2 sources.

A player's `HELLO` selects version 1 or 2. The server isolates versions from each other and in broadcast mode groups
only players with identical game build and mod wire identity (checked once in `HELLO`). All datagrams use the same
8-byte header with version `2`, little-endian integers, zero reserved bytes, and a maximum length of 1,200 bytes
(fitting within a 1,280-byte MTU with IPv4/UDP headers).

### Base message types (1..10)

| Type | Direction | Size (bytes) | Purpose |
|---|---|---:|---|
| `HELLO` 1 | Player to server | 140 | Keep-alive, position and clock ping, every 500 ms |
| `WELCOME` 2 | Server to player | 76 | Answer to a `HELLO`, with the server's time |
| `REFUSED` 3 | Server to player | 24 | As v1; reason `1` server full, `2` id in use, `3` incompatible build |
| `ROSTER` 4 | Server to player | 20 + events | As v1 |
| `PUBLISH` 5 | Player to server | 32 + parts | The player's presence and animation |
| `FRAME` 6 | Server to player | 20 + entries | Other players' presence and animation |
| `STATE` 7 | Player to server | 24 + payload | One kind of the player's state |
| `SHARE` 8 | Server to player | 44 + payload | One kind of another player's state |
| `FETCH` 9 | Player to server | 24 | Request for another player's state |
| `BYE` 10 | Player to server | 48 | As v1 |

Bodies after the 8-byte header:

- `HELLO`: bytes `8..111` as v1 `HELLO`, except byte `65` = visibility choice (`0` everyone, `1` friends, `2`
  nobody); `u32` game build; `u8[16]` mod build; `u64 t0` player clock (ms).
- `WELCOME`: bytes `8..31` as v1 `WELCOME`; `u64 t0` echoed; `u64` server time (ms); `u32[4]` versions of this
  player's state held by server (`0` = none); `u16` full-rate metres; `u16` animation metres; `u16` far interval ms;
  `u16` nearby players separated by another build or mode; `u16` `FRAME` budget; `reserved[2]`.
- `PUBLISH`: `u64` player id; `u32` sequence; `u8` parts bitmask (`1` presence, `2` animation); `reserved`; `u16`
  animation bytes; `u64` stamp on server clock (ms); `presence[52]` (if bit 0); animation payload `1..1100` bytes (if
  bit 1).
- `FRAME`: `u64` server time; `u8` count (`1..255`); `reserved[3]`; `count` entries of: `u64` source; `u32` sequence;
  `u64` stamp; `u8` parts; `reserved`; `u16` animation bytes; `u16` state generation; `reserved[2]`; `presence[52]`
  (if bit 0); animation payload (if bit 1).
- `STATE`: `u64` player id; `u8` kind (`1` name, `2` gear, `3` carried, `4` places; with `others_looks` the gear blob starts with one extra type `7` event whose `ref` high word is 1: the sender's suit colour, exos variation, cap and glasses, `looks.h`); with `others_gearlooks` further type `7` events follow it, whose `ref` high word is 3 (a variation of a piece), 4 (a shader variable of a piece), 5 (the BB's stress and pod state), 7 (which parts of a character's backpack are drawn), 8 (how its joints are turned) or 9 (where they are), `gearlook.h`; with `others_held` one more type `7` event follows those (or the looks, or the blob's front when neither is on) whose `ref` high word is 2: the code and class of what the sender holds in the right and left hand, `held.h`; the gear set comes last, so the blob's order is looks, gear looks, held, gear set; a player who plays as a character sends one more type `7` event in front of all of them, whose `ref` high word is 6 and whose `item` is the character's id and the event's version, `charwire.h`. Each high word belongs to one reader; `reserved`; `u16` bytes
  (`1..1100`); `u32` version (nonzero); payload.
- `SHARE`: `u64` source; `u8` kind; `reserved`; `u16` bytes; `u32` version; `u16` state generation; `reserved[2]`;
  `u32[4]` source's current versions for all four kinds; payload. Version `0` with 0 bytes means the source holds
  nothing of that kind (in `FETCH` replies only).
- `FETCH`: `u64` player id; `u64` source (request all state kinds for `source`).

- **`presence[52]`:** bytes `60..63` (flags, action, phase) and `72..119` (position, velocity, yaw, health, stamina,
  reason, reserved, vehicle block) of a protocol 1 `PRESENCE` frame. The receiver reconstructs the 128-byte frame and
  runs protocol 1's decoder. The server inspects only the teleport flag and position.
- **Animation payload:** protocol 1's `encodeAnimationPayload`. The server validates shape (at most 32 bool bytes,
  `held` and `rose` present) and may widen bool bytes to merge pulses when downsampling distant players.
- **State and generation:** each state kind carries a version incremented on change. The 16-bit `generation` counts all
  accepted state changes across all four kinds for that source; `FRAME` entries and `SHARE` carry it so receivers detect
  missed updates. Sequence (`u32`) and generation (`u16`) use serial-number comparison; timestamps stay `<= 2^53`.
- **Visibility (`HELLO` byte 65):** `ClientConfig::show` (`show_others` in `mod.json`). The server's stored preference
  takes precedence; `0` matches older v2 clients, while older servers reject `1` or `2` as a nonzero reserved byte.
- **Validation:** `parse` rejects whole datagrams outside `8..1200` bytes, bad magic/version/type, nonzero reserved
  bytes, wrong fixed sizes, player ID `0`, out-of-range parts/kind/count/show/length, malformed animation payload,
  `SHARE` version disagreeing with its version list, or `FRAME` entries not filling the exact length. Shared v1 fields
  run through v1's parser. Encoders and `appendEntry` throw on violations or overflow past 1,200 bytes.

### Server forwarding behaviour

Full rules and server flags are in [server-api.md](server-api.md#broadcast-mode). In summary: the server
identifies the sender by its registered socket address (never trusting the ID in `PUBLISH`, `STATE` or `FETCH`),
requires strictly advancing sequence and stamp within `[server_now - 2 s, server_now + 0.5 s]`, forwards every update
within full-rate distance and downsampled updates beyond it (always forwarding teleports, merging animation pulses,
omitting animation beyond animation distance), packs entries up to the flush delay and `FRAME` budget, caches the
latest state per kind (sent on `ENTER`, on change, and on `FETCH` at most once per 250 ms per pair), and sends only to
players shown that source (up to `near_cap` / `--broadcast-near`, friends first, then nearest with hysteresis).

### Player client (`ds::broadcast::Client`)

Socket-free, clock-free, single-threaded:

- **Clock:** `HELLO` sends `t0`; matching `WELCOME` echoes `t0` and `serverTime`. Offset (`server - local`) is derived
  from the minimum RTT of the last 16 samples and slews at most 1% of elapsed time (`ClockSlew`). `serverNow(now)` is
  valid after the first `WELCOME`.
- **Upstream:** `setLocal(state, available, gated, sampledAt, jumped)` and `offerAnimation(animation, now)` emit at most
  one `PUBLISH` per tick (presence at most 20 Hz on wire-visible change, 500 ms refresh; animation every 50 ms / 500 ms
  unchanged, merging pulses if superseded before sending; teleport flag once on the next presence `PUBLISH`). Nothing
  sends while offline or gated. Alone, the client publishes nothing unless `ClientConfig::soloPresence` is set (sends
  presence-only every 500 ms for server travel statistics, without animation). `setState(kind, bytes)` bumps version on
  change, sends immediately, and re-sends after any `WELCOME` whose stored version differs.
- **Downstream:** roster behaves as in v1 (`takeEvents`, `nearby`). Entries from unrostered sources are dropped
  (`unknown`). Per source: enforces sequence/stamp order, stamp within 2 s of server clock, protocol 1 decoder, motion
  bound (`100 m/s + 0.5 m`, rebasing after 1 s of continuous violation), and 5 s teleport cooldown. `render(source,
  now)` interpolates on the server clock using a per-source adaptive delay: the 95th percentile arrival lateness plus
  `DelayMarginMs`, or (when larger) the 95th percentile send interval (capped at 250 ms) plus 25 ms, clamped to
  `[delayMs, DelayMaxMs]`. `takeAnimation` returns the sample due at the same render time with merged pulses. `live`
  means a presence sample accepted within 3 s.
- **State sync:** `state(source, kind, &revision)` returns latest bytes. A `FRAME` entry with a newer generation starts
  a `FETCH` after 300 ms, repeated every 500 ms until `SHARE` versions match. Older generations and stale `SHARE`s are
  ignored.
- **Offline/reset:** 5 s without `WELCOME` clears the roster; a changed stream resets roster and clock. `bye()` sends
  `BYE` once.

### Fight channel

Types `11..16` carry fights with visitors ([fights.md](features/fights.md);
[server-api.md](server-api.md#fight-channel)). One game owns a fight and up to a server-capped number
of visitors join it. The server enforces owner-to-visitors state delivery and visitors-to-owner report delivery; the
client re-checks both. Same 8-byte header, little endian, zero reserved bytes, max 1,200 bytes.

| Type | Direction | Size (bytes) | Purpose |
|---|---|---:|---|
| `FIGHT` 11 | Player to server | 44 | Open, keep or close a fight |
| `OFFER` 12 | Server to player | 44 | A fight the player may join |
| `JOIN` 13 | Player to server | 32 | Join or leave a fight |
| `STATUS` 14 | Server to player | 24 | The state of a fight or a visit |
| `POST` 15 | Player to server | 36 + payload | The owner's state or a visitor's report |
| `DELIVER` 16 | Server to player | 36 + payload | A `POST` passed on |

Bodies after the 8-byte header:

- `FIGHT`: `u64` player id; `u32` fight id (nonzero); `u8` op (`1` open/keep, `2` close); `u8` kind (nonzero: `1`
  catcher fight, `110..114` story bosses); `u8` max visitors (`1..32`); `u8` handoff flag (`0` or `1`); `u16` radius
  metres (`1..1000`); `reserved[2]`; `i32[3]` place (cm, core axes, within 100 km); `u32` area.
- `OFFER`: as `FIGHT`, with owner id first and current visitor count (`0..32`) in place of `op`.
- `JOIN`: `u64` player id; `u64` owner; `u32` fight id; `u8` op (`1` join, `2` leave, `3` yield); `u8` takeover eligibility (`0`
  or `1`, byte 29); `reserved[2]`. Yield is the owner's: `owner` names one of its eligible visitors, the fight id is the
  owner's own, and the server hands the fight to that visitor as below, keeping the old owner in it as a visitor.
- `STATUS`: `u64` owner; `u32` fight id; `u8` status (`1` Open, `2` Joined, `3` Full, `4` NoFight, `5` Far, `6` Busy,
  `7` Closed, `8` Gone, `9` Released, `10` Left, `11` Off); `u8` current visitor count; `reserved[2]`.
- `POST`: `u64` player id; `u64` owner (the owner themselves for their state, the fight's owner for a visitor's report);
  `u32` fight id; `u32` version (nonzero); `u16` bytes (`1..1100`); `reserved[2]`; payload.
- `DELIVER`: as `POST`, with server-verified `source` in place of player id.

Payloads belong to the mod (`mod/fights.h` for catcher fights, `mod/storyboss.h` for story bosses `110..114`) and are
protected by the mod wire identity because the server offers fights only to matching builds.

The story boss payloads (`mod/storyboss.h`) carry two optional parts for the human bosses (kinds `113` Higgs and `114` Cliff), both
inside the opaque payload (the server never reads them, so no server change and no new message type): the owner's State (format
110) with flags bit 1 appends a 26-byte mirror block (flags, state, a `u32` flags word, three `i32` centimetres, a `u16` yaw, three
`i16` centimetres a second), and a visitor's Report (format 111) with flags bit 2 appends one count byte (1..4) and that many 21-byte
hits (`u32` sequence, `u16` attack, `f32` amount, `u32` part, three `i16` centimetre offsets from the boss's root, `u8` kind: 0, or
6 for Higgs's phase-2 scripted finish). Both are strict:
a short or long payload, an unknown flag bit, a block on a catcher's payload, a non-finite number or a count out of range is
dropped and counted as malformed. A payload without the part is unchanged, so an older build of the same wire identity is not told.

- **Compatibility:** older servers reject types `11..16` as unknown (counted as malformed); the owner never receives
  `STATUS Open` and presence continues normally. Types `1..10` are unchanged.
- **Client API (`ds::broadcast::Client`):** `hostFight(info, now)` sends `FIGHT` immediately and every `FightKeepMs`
  (1 s) while online; `closeFight()` sends close once. `joinFight(owner, fight, now)` sends `JOIN` immediately and
  every `FightJoinEveryMs` (500 ms) until answered (refused while hosting; leaves any prior visit first). `leaveFight()`
  leaves. `postFight(bytes)` posts a new version when owner or joined visitor. `fightOffers(now)` returns offers heard
  within `FightOfferMs` (3 s). `takeFightNews()` returns `STATUS` and accepted `DELIVER` messages. Role checks count
  mismatched or out-of-order deliveries in `fightRefused`. A visit ends on `Full`, `NoFight`, `Far`, `Busy`, `Closed`,
  `Gone`, `Released`, `Left`, offline timeout or stream change.
- **Why whole states and cumulative reports:** broadcast mode has no per-pair reliable stream. Owner posts are full
  states (late visitors receive the latest immediately) and visitor reports are cumulative (applied as deltas), so loss,
  duplication and reordering are harmless.

### Fight ownership transfer

Broadcast kind `115` (`TRANSFER`) lets a coordinating relay hand off an opt-in running fight to an eligible visitor.
`FIGHT`/`OFFER` byte 23 is the handoff flag (`0` or `1`), and `JOIN` byte 29 is the visitor's takeover eligibility
(`0` or `1`); remaining reserved bytes stay zero. Eligible visitors repeat `JOIN` every 500 ms to refresh eligibility
and acknowledge transfers.

| Offset | Bytes | Field |
|---|---:|---|
| 0..7 | 8 | Broadcast v2 header, type `115` (`TRANSFER`) |
| 8..43 | 36 | `FIGHT`/`OFFER` layout with new owner at byte `8`, new `FightInfo` at byte `16`, byte `20` zero |
| 44 | 8 | `u64` previous owner |
| 52 | 4 | `u32` previous fight id |
| 56 | 2 | `u16` snapshot size (`0..1076`) |
| 58 | 2 | Reserved zero |
| 60 | snapshot size | Committed fight snapshot (at most 1,076 bytes) |

An owner may also hand its fight over while staying (`JOIN` yield): the server checks that the named player is a visitor
of that fight, eligible and in reach, and that the owner's latest post is a hand-off snapshot, then transfers exactly as
above with that visitor as the successor and the old owner added to the new fight's visitors. The old owner's client
takes the `TRANSFER` naming the visitor it asked for as a visit of the new owner's fight (joined, `JOIN` sent). A
refused yield is dropped and counted (`yieldsRefused`); an older server drops op `3` as out of range.

The client accepts `TRANSFER` only if it matches its current owner/visitor role and previous owner/fight, resets
delivery versions, and switches to the single successor (duplicates are ignored). The mod imports the committed
snapshot before applying further reports; opaque visit tokens keep its damage ledger independent of remapped player IDs
across linked servers. The relay retries `TRANSFER` until the successor keeps/posts and visitors join the new fight.
`STATUS Gone` also revokes an owner's role if its coordinating link drops.

### Bug marks

Types `17` and `18` carry **F2** bug marks in group play ([bug-marks.md](features/bug-marks.md);
[server-api.md](server-api.md#bug-marks)).

| Type | Direction | Size (bytes) | Body after the 8-byte header |
|---|---|---:|---|
| `MARK` 17 | Player to server | 24 | `u64` player id; `u32` mark number (nonzero); `reserved[4]` |
| `MARKED` 18 | Server to player | 24 | `u64` source (server-verified); `u32` mark number (nonzero); `reserved[4]` |

Rate limit: at most one mark per `MarkEveryMs` (2 s) and `MarksPerHour` (30) per hour (`MarkHourMs`) on both client
(`mark(n, now)` returns `false`, counted in `marksHeld`) and server. `takeMarks()` yields `MarkNews` (`source`, `name`,
`mark`, capped at `MarkNewsMax` = 64) from rostered sources only; self or stranger marks increment `markRefused`. Older
servers refuse types `17..18` as unknown and the mark remains in the local log.

### Pings and likes

Types `19` and `20` carry pings, likes, quick chat, blood rescue, player carrying and Odradek scans in group play
([pings.md](features/pings.md);
[server-api.md](server-api.md#signals-pings-likes-quick-chat-rescue-carry-scans-races-struggle-assist)).

| Type | Direction | Size (bytes) |
|---|---|---|
| `SIGNAL` 19 | Player to server | 44 (kind 69: 48 + 32 per mark) |
| `SIGNALLED` 20 | Server to player | As `SIGNAL` |

- `SIGNAL` body after the 8-byte header: `u64` player id; `u8` kind (see below); `reserved[3]`; `u32` serial
  (nonzero); `u64` target; `i32[3]` place (cm, core `State` axes, within 100 km).
- `SIGNALLED`: the same layout with server-verified `source` in place of player id. For likes and quick chat, `place`
  is where the server has the sender.

Supported `SIGNAL` kinds (unlisted numbers are refused by `signalKindKnown`):

| Kind | Meaning | `target` | Reach limit |
|---:|---|---|---|
| `1` | Ping (broadcast to nearby viewers) | `0` | `PingReachMetres` (300 m) from sender |
| `2` | Like (targeted) | Liked player id (nonzero, not self) | `LikeReachMetres` (50 m) |
| `3` | Quick chat (broadcast to nearby viewers) | Phrase `1..8` | Nearby viewers |
| `61` | `BloodGive` (helper offer; `61..64` reserved) | Target player id (nonzero, not self) | `RescueReachMetres` (8 m) |
| `62` | `BloodGiven` (answer; see below) | Helper player id (nonzero, not self) | `LikeReachMetres` (50 m) |
| `69` | Odradek scan (`69..72` reserved; carries tail below) | `0` | Nearby viewers |
| `73` | `CarryAsk` (`73..76` reserved) | Target player id (nonzero, not self) | `CarryReachMetres` (8 m) |
| `74` | `CarryAccept` | Carrier player id (nonzero, not self) | `LikeReachMetres` (50 m) |
| `75` | `CarryEnd` (either side; see below) | Other player id (nonzero, not self) | `LikeReachMetres` (50 m) |
| `76` | `CarryHold` (carrier heartbeat) | Carried player id (nonzero, not self) | `LikeReachMetres` (50 m) |
| `80` | Cases changed (case ledger poke; no payload; [case-ledger.md](../design/case-ledger.md#the-poke)) | `0` | `CasePokeReachMetres` (50 m), own rate 4 a second, 120 a minute |

In `BloodGiven` the serial's high byte is the share of blood given in percent and its low 24 bits are the offer's
serial. In `CarryEnd` the serial's high byte is the reason and its low 24 bits are the carry's serial.

Rate limit: at most one signal per `SignalEveryMs` (500 ms) and `SignalsPerMinute` (20) per minute across all signal
kinds (kind `80` has its own rate), enforced on both client (`signalsHeld`) and server. `takeSignals()` returns `SignalNews` (`source`, `name`,
`kind`, `serial`, `place`, capped at `SignalNewsMax` = 64) from rostered sources only, keeping targeted kinds only when
`target` is the local player; invalid deliveries increment `signalRefused`. Older servers reject types `19..20` or
newer kinds as out of range.

**Odradek scan tail (kind `69`):** appends `u16 marks` (`0..ScanMarksMax`, 32), `u16 range` (`1..1000` m), then
`marks` x 32 bytes: `u8 kind` (`1` BT, `2` cargo), `reserved[3]`, `i32[3]` place (cm, `State` axes, within
`range + ScanSlackMetres` (50 m) of the scan's place), `id[16]` (BT locator UUID, or cargo item hash in the first 4
bytes). Any size mismatch, mark count `> 32`, range outside `1..1000`, unknown mark kind, out-of-range mark, nonzero
reserved byte or nonzero `target` rejects the whole datagram. `scan(serial, place, range, marks, now)` shares the
signal rate limit; `takeScans()` delivers `ScanNews` (capped at `ScanNewsMax` = 16) separately from `takeSignals()`
(mutants `BCAST_WIRE_SCAN`, `BCAST_CLIENT_SCAN_APART`).

### MULEs in the same place

Types `106` and `107` carry the poses of the enemies a game holds, grouped by cell, in group play: trap members and, with
`group_enemy_authority`, the world's MULEs and gazers ([enemies.md](features/enemies.md#mules-that-react-to-every-sam-group_enemy_authority);
[server-api.md](server-api.md#mule-steering)). The name is from the retired `group_enemy_positions`, which used them first.
Numbers `106..107` sit above the contiguous range (`typeKnown`; `TypeLast` stays on the contiguous range).

| Type | Direction | Size (bytes) |
|---|---|---|
| `STEER` 106 | Player to server | `24 + 12*g + 22*p` |
| `STEERED` 107 | Server to player | As `STEER` |

- `STEER` body after the 8-byte header: `u64` player id; `u32` sequence; `u8 g` groups (`1..4`); `u8 p` poses
  (`0..12`); `reserved[2]`; `g` x (`i32` cell x, `i32` cell y, `u16` the sender's flat distance to the cell centre in
  decimetres, `u8` poses in group, `reserved`); then the poses group by group, `p` x 22 bytes as `ENEMIES` (`u56` key
  `1..2^52-1`, `i32[3]` cm game axes within 100 km, `i16` heading `pi / 32767`, `u8` flags `0..15`: 1 alive, 2 attacking
  (`mod/enemyattack.h`: the authority's copy attacks, no other game takes it meanwhile), 4 holds a porter).
- `STEERED`: the same layout with server-verified `source` in place of player id.

Cells must appear in strictly increasing `(x, y)` order within +/-100 km (`cell = floor(x / 128), floor(y / 128)` on
game flat axes; core `State` axes are `(x, z, y)`). Keys must strictly increase within each group and appear at most
once per datagram; group pose counts must sum to `p` (mutant `BCAST_WIRE_STEER`). Rate limit: at most one `STEER` per
`SteerEveryMs` (400 ms) on client (`steersHeld`, mutant `BCAST_CLIENT_STEER_RATE`) and server. `takeSteers()` returns
`SteerNews` (capped at `SteerNewsMax` = 32) from rostered sources only, never self (mutant
`BCAST_CLIENT_STEER_STRANGER`). Datagram and byte counters are tracked in `steers`, `steerBytes`, `steered` and
`steeredBytes`. Delivery is unreliable.

Key spaces in a `STEER`'s `u56` key (no protocol change): a trap member's key has bit 51 set; a world MULE's key under `group_enemy_authority` has bit 50 set
and bits 48 and 49 and 51 clear, bits 40 to 47 carry the authority's epoch and the low 40 bits are a hash of the 16 bytes of
the UUID ([enemies.md](features/enemies.md#mules-that-react-to-every-sam-group_enemy_authority)). A world gazer's key has bit 49 set. A receiver treats a pose of a world shape as a world MULE's or gazer's when that
option is on and drops every other key that is not a trap member's (a raw 52-bit locator key from an older build
included).

### Driven vehicles (DRIVE)

Types `122` (`DRIVE`, player to server) and `123` (`DRIVEN`, server to player) carry what the owner of a driven truck or bike
feeds it, so another game drives a real copy the same way ([server-api.md](server-api.md#driven-vehicles-drive)). (`118..121` belong to
the shots and sound types of other branches.) The layout is `ACT`'s: `24 + n`, `n` in `1..1100` (`DriveHeader`, `DriveMax`), the
same reserved and length rules, and the server's record of the sender as `source` in `DRIVEN`. The payload is the mod's own
(`mod/drivewire.h`: 84 bytes of version, kind, flags, the sender's clock, the 48 input bytes (no value over 4, and the brake up to 10:
the game's own hard braking), the chassis linear and angular velocities, and what the vehicle has besides its engine: parts, wheel size, wagons, wings out and jets burning) and neither the server nor the client parses it. Client: `drive(payload, n, now)` sends at most one `DRIVE` per
`DriveEveryMs` (50 ms) while online (mutant `BCAST_CLIENT_DRIVE_RATE`); `takeDrives()` returns `ActNews` (capped at `DriveNewsMax` = 128)
from rostered sources only, never self, only a later sequence (mutant `BCAST_CLIENT_DRIVE_ORDER`). Counters: `drives`, `driveBytes`,
`drivesHeld`, `driven`, `drivenBytes`, `driveRefused`. An older server refuses both types as unknown.

### Enemy animation (ACT)

Types `116` (`ACT`, player to server) and `117` (`ACTED`, server to player) carry the animation controls of the enemies
a game holds (the authority of a trap) to the games that show puppet copies ([server-api.md](server-api.md#enemy-animation-act)).
Like `106..107` they sit above the contiguous range (`typeKnown`).

| Type | Direction | Size (bytes) |
|---|---|---|
| `ACT` 116 | Player to server | `24 + n`, `n` in `1..1100` |
| `ACTED` 117 | Server to player | As `ACT` |

- `ACT` body after the 8-byte header: `u64` player id; `u32` sequence; `u16 n` payload bytes (`1..ActMax` = 1100);
  `reserved[2]` (zero); `n` payload bytes. The payload is the mod's own and opaque: neither the server nor the client
  parses it. (The mod's payload is a container of animation samples, hits, acks, conditions and an able byte, or a plain animation
  payload: [jobs.md](features/jobs.md#authority-the-engaged-sams-game-owns-a-member).) A datagram is at most `ActHeader + ActMax` = 1124 bytes.
- `ACTED`: the same layout with the server's record of the sender as `source` in place of the player id.
- A player id of `0`, `n` of `0` or above `ActMax`, a nonzero reserved byte, or an `n` that does not match the datagram
  rejects the whole datagram (mutant `BCAST_WIRE_ACT`).

A monster that a player leads ([the wild things](../design/wild.md#how-a-monster-is-led)) goes as one of these samples, from its leader's game: its place, heading and controls like any
enemy's, and one block more, number 7, of 14 bytes: `u8` how many strikes have landed; `u8` bits 0..3 the kind (0 octopus, 1 lion, 2 whale, 3 titan), 4..5 which strike it is or was last, 6 one is under way, 7 its strikes
cost blood; three `i32` centimetres (x, y, up): where it lands. The receiver throws its own player when the count goes up and he stands there. An older version leaves an unknown block out.
It is believed only of a player in the same run, for a monster of the job that somebody may lead: the first to say so leads it until 1.5 s without a sample (of two within two seconds, the lower number), its strikes count at most once in 1.2 s, and they cost blood only where the job has a player as
the monster, whatever bit 7 says.

Client: `act(payload, n, now)` sends at most one `ACT` per `ActEveryMs` (50 ms) while online (`actsHeld` counts those
not sent; mutant `BCAST_CLIENT_ACT_RATE`); the sequence rises with each one sent. `takeActs()` returns `ActNews`
(`player`, `sequence`, `payload`; capped at `ActNewsMax` = 64) from rostered sources only, never self, and only a
sequence later than the last taken from that source (`later`; mutant `BCAST_CLIENT_ACT_ORDER`); the order restarts when
a source leaves the roster. Counters: `acts`, `actBytes`, `actsHeld`, `acted`, `actedBytes`, `actRefused`. Delivery is
unreliable.

### Shots (SHOT)

Types `118` (`SHOT`, player to server) and `119` (`SHOTTED`, server to player) carry a player's own gunfire to the games near, which replay it
([shot-sync.md](features/shot-sync.md)). They are `ACT` and `ACTED` in every layout and rule (24-byte header, `n` in `1..ShotMax` = 1100,
opaque payload, the same rejections), with a sequence of their own; the payload is the mod's `SH` container (`mod/shotrules.h`: up to 14 shots of
54 bytes). Client: `shot(payload, n, now)` at most one per `ShotEveryMs` (50 ms; counters `shots`, `shotBytes`, `shotsHeld`);
`takeShots()` gives `ActNews` from rostered sources only, never self, in sequence order (`ShotNewsMax` = 128; counters `shotted`,
`shottedBytes`, `shotRefused`; mutants `BCAST_CLIENT_SHOT_RATE`, `BCAST_CLIENT_SHOT_ORDER`).
### Sound and voice (SOUND)

Types `120` (`SOUND`, player to server) and `121` (`SOUNDED`, server to player) carry what one player's body sounded and said to
the players near them ([sound-sync.md](features/sound-sync.md)). The numbers follow `SHOT` 118 and `SHOTTED` 119 of the shot sync (a separate branch);
a build that has both uses four distinct types. Like `116..117` they sit above the contiguous range (`typeKnown`).

| Type | Direction | Size (bytes) |
|---|---|---|
| `SOUND` 120 | Player to server | `24 + n`, `n` in `1..1100` (the mod's payload is at most 772) |
| `SOUNDED` 121 | Server to player | As `SOUND` |

- The layout is `ACT`'s (`player`, `sequence`, `n`, reserved bytes, payload), and the same rejections apply (mutant `BCAST_WIRE_ACT` covers the shared parser;
  `SOUND` has its own client rate and order mutants). The payload is the mod's own and opaque to the client and the server; its format is
  `mod/soundrules.h` (`'S' 'D'`, version 1, a count, then event items and voice items, strictly decoded).
- The server (`Relay::sound`) forwards a `SOUND` as a `SOUNDED` to the players near the sender who are shown them (never to linked servers),
  at most one per `relayActEveryMs` per sender, and only when it has a place for the sender (`soundsRefused` counts the rest; mutants
  `RELAY_SOUND_RATE`, `RELAY_SOUND_HIDDEN`). It never reads the payload.
- Client: `sound(payload, n, now)` sends at most one `SOUND` per `SoundEveryMs` (100 ms) while online (`soundsHeld`; mutant `BCAST_CLIENT_SOUND_RATE`).
  `takeSounds()` returns `ActNews` from rostered sources only, never self, in sequence order (`BCAST_CLIENT_SOUND_ORDER`), capped at 128. Counters: `sounds`,
  `soundBytes`, `soundsHeld`, `sounded`, `soundedBytes`, `soundRefused`. Delivery is unreliable.

## Tests, mutants and adapter requirements

What each suite checks, in full: [Core suites](../contributing/testing.md#core-core).

Every protection in `core/` has a named mutant that must fail its test oracle (exit code 1 and expected oracle message,
never a crash or unrelated failure). Mutants are compiled only under `DS_TESTING` or explicit mutant macros; production
headers expose no protection-disabling API.

| Suite | Command | Mutants |
|---|---|---:|
| Codec | `make -C core test` (`tests/test.cpp`, `tests/run.py`) | see below |
| Environment | `make -C core environment-test` | 5 |
| Animation | `make -C core animation-test` | 3 |
| Enemies | `make -C core enemies-test` | 6 |
| Relay v1 | `make -C core relay-test` | 10 |
| Broadcast v2 | `make -C core broadcast-test` | 33 |
| Sealed framing v4 | `make -C core seal-test` | 14 |
| Handshake key schedule | `make -C core keyschedule-test` | 7 |
| Handshake plaintexts and AEAD | `make -C core handshake-test` | 12 |
| Authenticated DATA datagrams | `make -C core session-test` | 10 |
| Server dispatcher v4 | `make -C core dispatch-test` | 20 |

- **Codec** (the history of this list: the link's lifecycle, handshake and lossy-session tests went with the `Core` class): parser/clamp/boundary, 500 seeded lossy sessions
  (20..150 ms delay, 10% loss, 5% dup, 3.5 s outage at t=6..9.5 s, 10,007..13,500 ms clock offset, compared against
  the analytic trajectory at `now - 120 ms`: error `< 2 m`, p99 `< 0.8 m`, final `< sqrt(0.001) m`), 150,000 random +
  150,000 checksum-valid mutated datagrams, reliable cargo fuzz. Named mutants cover version, range, teleport
  cooldown, duplicate rejection, interpolation delay, session, build, magic, checksum, reserved fields, nonce,
  timestamp, motion speed, floor snapping, extrapolation cap, staleness, provider gating, timeout, buffer bound, send
  rate, lengths, kinds, roles, handshake/PONG replay, local clamps/NaN, `clockOrder`,
  `cargoOnce`/`cargoOrder`/`cargoAck`, and progress readiness/refusal/policy/unknown/warning.
- **Environment:** roundtrip, reserved, range, authority, nonce, duplicate/reorder, age, disconnect, rate, 200 lossy
  sessions.
- **Animation:** roundtrip, empty/full, length, oversize, checksum, reserved, range/NaN/order, delay, pulse-once,
  rates, joints, carts, 100 lossy sessions; mutants `animationRange`, `animationOrder`, `animationRose`.
- **Enemies:** layout, role, ordering, freshness, staleness, rate, 200 lossy sessions; mutants `enemiesRange`,
  `enemiesRole`, `enemiesOrder`, `enemiesFresh`, `enemiesStale`, `enemiesRate`.
- **Relay v1 (the shared base of the broadcast envelope):** byte-for-byte layout, truncation/extension, bad fields,
  40,000 damaged datagrams, the retired types 5 and 6; mutants `RELAY_WIRE_VERSION`, `RELAY_WIRE_LENGTH`,
  `RELAY_WIRE_RANGE`, `RELAY_WIRE_TEXT`.
- **Broadcast v2:** byte-for-byte layout, 40,000 damaged datagrams, `Client`
  clock/roster/state/interpolation/fights/marks/signals/scans/steers; mutants `BCAST_WIRE_*`, `BCAST_CLIENT_*`,
  `BCAST_STATS_ALONE`.
- **Sealed framing v4:** `make -C core seal-test` (part of `make test`): `tests/seal.cpp` pins the 20-byte header of
  every kind, round-trips 1..1200-byte inner datagrams, refuses truncation, extension, bad magic, version, kind, flags
  and counters, runs the transport-security design's replay table with its exact reasons, and checks the
  check-then-authenticate-then-mark order and reordering against a simple model. Framing only: the body and tag are
  opaque, so changed ciphertext is still a well-formed frame (the AEAD is in `handshake.h`). Mutants `SEAL_MAGIC`,
  `SEAL_VERSION`, `SEAL_KIND`, `SEAL_FLAGS`, `SEAL_TRUNCATE`, `SEAL_OVERSIZE`, `SEAL_COUNTER_ZERO`,
  `SEAL_COUNTER_LIMIT`, `SEAL_HANDSHAKE_COUNTER`, `SEAL_WINDOW_NONE`, `SEAL_WINDOW_EDGE`, `SEAL_WINDOW_CLEAR`,
  `SEAL_WINDOW_DUPLICATE`, `SEAL_WINDOW_MARK_FIRST`.
- **Handshake key schedule:** `make -C core keyschedule-test` (part of `make test`): `tests/keyschedule.cpp` runs the
  RFC 7748 X25519 and RFC 7693 BLAKE2b-512 vectors, then the transport-security design's Appendix A schedule through
  both roles: `ck0`, the transcript hash after `S`, the INIT header and `E`, `k1`, the hash after `c1`, the REPLY
  header and `F`, `k2`, the hash after `c2`, and `c2s`/`s2c`. The appendix's `c1` and `c2` enter as transcript bytes:
  the AEAD that produces them is a later stage, so this suite does not check their tags. It refuses all-zero and
  low-order points (a zero X25519 result), a static or ephemeral key that does not match the handshake, a header that
  is not the expected INIT or REPLY header, a ciphertext of the wrong size and a step out of order, and checks that
  `Secret`, `SessionKeys` and a destroyed `Handshake` wipe their secret bytes. Mutants `HS_ZERO_SHARED`,
  `HS_KEYS_SWAPPED`, `HS_HEADER`, `HS_SIZE`, `HS_PHASE`, `HS_NO_HEADER`, `HS_NO_CIPHERTEXT`.
- **Handshake plaintexts and AEAD:** `make -C core handshake-test` (part of `make test`): `tests/handshake.cpp` pins
  the Appendix A P1 and P2 bytes and seals/opens them with the vendored XChaCha20-Poly1305, reproducing `c1`, `c2`
  and the first DATA datagram; the full handshake through both roles derives the appendix's `c2s` and `s2c`. The
  nonce is the counter then 16 zero bytes and the associated data is the transcript `h` (the 20-byte header for
  DATA). Every byte of `INIT` and `REPLY` flipped in turn is refused as `Auth` with the handshake and the caller's
  output unchanged; a valid tag over malformed P1/P2 (nonzero padding, unknown role) is refused as `Plaintext`;
  wrong sizes and phases are refused; 0..1200-byte plaintext round trips reach the 1236-byte limit; a failed open
  wipes its output and a decoded P1's token can be wiped. Mutants `HS_AUTH_SKIP`, `HS_NO_WIPE_ON_FAIL`,
  `HS_NONCE_COUNTER`, `HS_AAD_NONE`, `HS_P1_SIZE`, `HS_P1_PADDING`, `HS_P1_ROLE`, `HS_P2_SIZE`, `HS_P2_PADDING`,
  `HS_OPEN_ADVANCE_ON_FAIL`, `HS_CIPHER_SIZE`, `HS_NO_P1_WIPE`.
- **Authenticated DATA datagrams:** `make -C core session-test` (part of `make test`): `tests/session.cpp` builds a
  session from the Appendix A handshake and reproduces the first DATA datagram exactly; the direction's key, the
  receiver's session index, 1..1200-byte inner and 37..1236-byte frame lengths, the counter limits and no reuse, the
  replay window with reordering, the check -> authenticate -> mark order (a forged huge counter does not move the
  window), every byte flipped in turn and one-byte cuts and extensions refused, the header as associated data, and
  an unestablished session. Mutants `SEALED_READY`, `SEALED_LENGTH`,
  `SEALED_KIND`, `SEALED_INDEX`, `SEALED_DIRECTION`, `SEALED_AAD_NONE`, `SEALED_COUNTER`, `SEALED_NONCE_REUSE`,
  `SEALED_REPLAY_NONE`, `SEALED_REPLAY_MARK_FIRST`.
- **Server dispatcher v4:** `make -C core dispatch-test` (part of `make test`): `tests/dispatch.cpp` drives
  `dispatch.h`, the socket-free server side of the sealed transport, with an injected clock, RNG and credential
  validator. The design's Appendix A INIT, REPLY and first DATA pass through it byte for byte; then the lifecycle,
  clock window and clock REFUSE, authenticate-before-identity (a changed `c1` tag never reaches the validator or the
  cache), valid-tag malformed P1, index 0, credential refusal, the bounded replay cache and its expiry, one session
  per player, the bounded table, nonzero distinct server indexes, the pending/live timers, DATA replay and
  reordering, the forged-counter lock-out, cut/extension refusal, and the source address reported without a stored
  roaming decision. Mutants `DISPATCH_PARSE`, `DISPATCH_KIND`, `DISPATCH_CLOCK`, `DISPATCH_CLOCK_FUTURE`,
  `DISPATCH_CACHE`, `DISPATCH_CACHE_FIRST`, `DISPATCH_CACHE_EXPIRY`, `DISPATCH_TOKEN`,
  `DISPATCH_VALIDATE_BEFORE_AUTH`, `DISPATCH_PLAYER_ZERO`, `DISPATCH_INIT_INDEX_ZERO`, `DISPATCH_DATA_AUTH`,
  `DISPATCH_SESSION_CAP`, `DISPATCH_DUPLICATE`, `DISPATCH_PENDING_TTL`, `DISPATCH_LIVE_TTL`, `DISPATCH_LIVE_ON_DATA`,
  `DISPATCH_INDEX_ZERO`, `DISPATCH_REFUSE_TIME`, `DISPATCH_REPLY_INDEX`, `DISPATCH_SEND_NO_SESSION`,
  `DISPATCH_SEND_ADDRESS`, `DISPATCH_SEND_PLAINTEXT`, `DISPATCH_SEND_FAIL_PLAINTEXT`. Trust, invite, HTTP, roaming,
  rekeying and the relay defaults are not decided here.
- **Client transport v4 (opt in, in development):** `make -C core sealed-client-test` (part of `make test`):
  `tests/sealed_client.cpp` drives `sealed_client.h` against the real `dispatch.h` server oracle with injected clock,
  RNG, key source, P2 validator and send/deliver hooks. Appendix A INIT, REPLY and first DATA pass byte for byte;
  bounded pending retries draw fresh client indexes and ephemeral keys; forged REPLYs never reach `validateP2` or
  corrupt pending state; unauthenticated REFUSEs are accepted only while Pending for the active index and never tear
  down a Live or Pending handshake; stale addresses, stale indexes, replays, forged huge counters and inbound
  plaintext version 2 datagrams are refused; `sendInner` wraps version 2 broadcast envelopes without ever falling back
  to plaintext; session inactivity and P2 lifetime timers expire cleanly. Mutants `CLIENT_ADDRESS`, `CLIENT_CLOSE`,
  `CLIENT_DATA_AUTH`, `CLIENT_DATA_REPLAY`, `CLIENT_INDEX_ZERO`, `CLIENT_INNER_ENVELOPE`, `CLIENT_KEY_SOURCE`,
  `CLIENT_KIND`, `CLIENT_LIFETIME`, `CLIENT_PARSE`, `CLIENT_PENDING_TIMEOUT`, `CLIENT_PLAINTEXT_IN`,
  `CLIENT_REFUSE_INDEX`, `CLIENT_REFUSE_STATE`, `CLIENT_REPLY_CORRUPT_PENDING`, `CLIENT_REPLY_INDEX`,
  `CLIENT_REPLY_STATE`, `CLIENT_RETRY_CAP`, `CLIENT_RETRY_FRESH`, `CLIENT_SEND_FAIL_PLAINTEXT`,
  `CLIENT_SEND_NOT_LIVE`, `CLIENT_SEND_PLAINTEXT`, `CLIENT_SERVER_INDEX_ZERO`, `CLIENT_SESSION_TIMEOUT`,
  `CLIENT_VALIDATE_BEFORE_AUTH`, `CLIENT_VALIDATE_P2`.
- **Sealed relay adapter and paired broadcast clients (opt in, in development):** `make -C world wtest-sealed-test`
  drives `sealed.h` and `core/sealed_broadcast.h`, the server-side and client-side opt-in boundaries over `Relay` and
  `ds::broadcast::Client`: the handshake's player id binds through the inner HELLO without its token, other named ids
  are refused, a session does not roam, plaintext cannot take a sealed slot, an authenticated second id cannot replace
  one through its address, and the version 3 presence/version 2 broadcast listeners are untouched. With the relay's
  opt-in `setSealedSender` seam every response to a sealed slot (WELCOME, ROSTER, FRAME, SHARE, SIGNALLED, a relay
  refusal) is sealed with that session's s2c key and next counter; a missing or expired session, a source address other
  than the session's first authenticated DATA or a payload that does not seal drops the response, never plaintext. Two
  paired `SealedBroadcast` clients exchange HELLO/WELCOME, ROSTER, PUBLISH/FRAME, STATE/SHARE, SIGNAL/SIGNALLED and
  BYE/LEAVE over the in-memory relay without ever falling back to plaintext on either side. No default selects it;
  key distribution, invites, encryption policy, release flags and the `--relay-secure` policy are later decisions.

### Adapter integration checklist

Any adapter integrating `core/` into a game process must satisfy these invariants (measured live results live in
[docs/VERIFICATION.md](../VERIFICATION.md) and
[docs/verification/launcher-proxy.md](../verification/launcher-proxy.md)):

1. Verify the pinned executable build and isolation/save/network gates before enabling networking.
2. Read only the real local player entity (not cameras or remote bodies), with generation/lifecycle checks, game-thread
   dispatch, verified axis/unit/yaw/velocity conversions, cutscene/loading/private-room gating, at most 32 safe action
   IDs and normalised animation phase.
3. Return `false` from `StateProvider::readLocal` whenever state is unavailable; emit an explicit teleport on real
   relocations or region changes.
4. Keep the remote body strictly cosmetic: no gameplay collision, damage, inventory access, AI authority or save
   effects, with proven cleanup across loads.
5. Use a bounded nonblocking datagram transport on slot-derived ports with configured peer filtering, OS entropy,
   surfaced `reason(error)` diagnostics, serialised core calls and an extended build hash covering the full mod DLL.
