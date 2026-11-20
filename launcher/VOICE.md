# Proximity voice foundation

Built and tested without a game; not run live. This is the staged relay, codec
and pure client logic deliverable. The launcher does **not** open audio devices
or offer a working voice Settings control yet. `voice.o` is compiled with MinGW;
no Windows program is run by these tests. The UDP stand-in test is included;
its execution is pending in an environment permitting sockets.

The voice process will be the launcher. The game mod remains responsible only
for its existing authenticated broadcast HELLOs and places. Voice uses the
server's existing UDP relay port and a separate launcher socket. It neither
opens a game-memory handle nor sends microphone samples through the mod.

## Implemented path

`world/voice.*` is a socket-free router; `world/main.cpp` dispatches `DSV1`
datagrams to it, alongside the existing `DSR1` relay. The relay supplies a fresh
local broadcast player's id, roster epoch, build, area and latest known place.
Linked-server players, pairs players, missing positions and positions whose
HELLO is older than 1500 ms are ineligible. A game restart, timeout, kick or ban
invalidates the voice attachment. An audio frame never changes a place or keeps
a game alive.

The server owner must set `voice=on`; every policy preset defaults to `off`.
The setting is saved with the world, included in the policy API and can be set
with `--policy-set voice=on` at startup or the existing owner policy API while
running. The router checks policy for every input and every 250 ms tick. Turning
it off clears attachments; turning it on requires fresh attachments.

A launcher attaches with that player's existing relay token and a random nonzero
64-bit session nonce. This token already authenticates game HELLOs; no new login
or identity is introduced. The game must have joined first. Another socket or
nonce cannot replace an active attachment. The launcher repeats ATTACH every
500 ms; an attachment expires after 1500 ms. The router keeps at most 1024
attachments and prunes them on ticks. WELCOME replies are limited to four per
second per authenticated attachment. Invalid credentials get no reply. Voice
cannot add players, consume the game's broadcast rate bucket, or travel over a
server link.

For each audio frame, only other attached players are eligible. The receiver
must be shown the speaker by the relay (including its existing cap, friends and
visibility choice), and must have the same area, game build and mod identity.
Three-dimensional distance must be less than 30 metres. Volume is
`round(65535 * (1 - distance / 30))`, at least 1 inside the radius and zero at or
beyond it. The sender never receives its own voice. This selection uses the
relay's places, with its existing update cadence, rather than an audio-supplied
position. Area meaning and distance scaling still require a real-game check.

One frame holds 160 mono mu-law samples at 8 kHz (20 ms). The original MIT codec
is in `vendor/g711/`; its README explains the alternative to Opus and tradeoffs.
Each 208-byte datagram costs 83.2 kbit/s per audible speaker before IP/UDP headers
(94.4 kbit/s with IPv4/UDP). The server forwards encoded bytes without decoding
or mixing. A sender gets 50 frames/s, with a burst of three; sequence numbers
use half-range wrap comparison. Frames older than 250 ms, more than 60 ms ahead,
or replayed/out of order are dropped. Retransmission is inappropriate for live
audio and is not provided. Authentication has the same trust/transport model
as the existing relay: these UDP packets are not encrypted or independently
MACed. Audio and tokens must never enter logs or diagnostics.

`launcher/voice.*` provides the codec, a gate muted by default (PTT, or activity
with RMS threshold 600 on signed 16-bit PCM and 200 ms release), and a mixer.
The mixer takes authenticated server deliveries on the server clock, delays
playback 60 ms, allows reordering within a bounded sequence window, rejects
self/session/replay/late packets, and buffers at most 32 speakers x 16 frames.
Loss produces silence. Stream changes reset the decoder queue; retired streams
with older stamps cannot replace the current stream. Render once every 20 ms;
a missed callback discards the backlog. Gain is applied before saturating the
sum. The caller must filter the server's IP and port before parsing deliveries,
map its monotonic clock to the server, and clear the mixer on mute/disconnect.
The mixer does not infer authentication from the packet's fields.

## Voice envelope version 1

Little endian. All datagrams start with this exact 48-byte header; reserved
bytes and fields not used by a type must be zero. `voice_wire.h` rejects unknown
types, lengths, versions, noncanonical token padding and nonzero reserved fields.
The dedicated magic keeps this protocol independent of the mod wire identity.

| Offset | Bytes | Value |
|---|---:|---|
| 0 | 4 | ASCII `DSV1` |
| 4 | 2 | version 1 |
| 6 | 1 | type: ATTACH 1, WELCOME 2, AUDIO 3, DELIVER 4, DETACH 5 |
| 7 | 1 | reserved |
| 8 | 8 | player id; DELIVER: speaker's authenticated id |
| 16 | 8 | recipient attachment nonce (AUDIO/ATTACH/DETACH: sender's nonce) |
| 24 | 8 | capture time in server monotonic milliseconds; WELCOME: server time |
| 32 | 4 | source frame sequence; zero allowed across wrap |
| 36 | 2 | DELIVER: gain 1..65535; WELCOME: radius in centimetres (3000) |
| 38 | 2 | reserved |
| 40 | 8 | DELIVER: speaker's attachment nonce (stream); otherwise zero |

ATTACH is 80 bytes, appending the 32-byte zero-padded relay token (1..32 ASCII
letters, digits, `-`, `_`). Its stamp, sequence, gain and stream are zero.
WELCOME is 48 bytes, with sequence and stream zero. AUDIO and DELIVER are
208 bytes, appending 160 G.711 mu-law samples; AUDIO gain and stream are zero.
DETACH is 48 bytes with stamp, sequence, gain and stream zero. The server accepts
only ATTACH, AUDIO and DETACH; the client accepts only matching WELCOME and
DELIVER. The router derives the speaker from the authenticated attachment,
checks the AUDIO id/nonce/address, and stamps the destination nonce and gain.
There is only one codec in version 1. Adding Opus needs a new negotiated version
or an explicitly checked codec field, never interpretation of an existing frame.

## Remaining launcher implementation

1. Add local Settings `Voice: Off / Push to talk / Voice activation`, default
   Off. Show the server's voice policy before joining. Do not write this into
   `mod.json`; the option belongs to the launcher. Persist PTT binding (avoid
   the existing game bindings), microphone/output choices and playback volume.
   Selecting Off must release capture/render devices, detach and clear queues.
2. Start one bounded launcher worker after a group game joins. Use the session's
   player id/relay token, keep its own socket and nonce, filter the remote
   address, estimate clock offset from timed ATTACH/WELCOME round trips, and
   reattach after timeout. Stop and join the worker on leaving or launcher exit.
   No audio device may be opened before the user's opt-in. No permanent token
   or audio recording is needed.
3. Implement thin `voice_wasapi_win.*` on the worker: initialize COM MTA, obtain
   `IMMDeviceEnumerator`, the chosen capture/render endpoints and `IAudioClient`
   in shared event-driven mode. Capture through `IAudioCaptureClient`; render
   through `IAudioRenderClient`. Honour silent/discontinuity flags and device
   invalidation, and release every COM interface/event on all exit paths.
   Convert the endpoint's supported format to/from bounded 8 kHz mono PCM using
   the Windows audio converter (or a separately tested resampler with anti-alias
   filtering). Do not assume every device accepts 8 kHz or 16-bit PCM. Aggregate
   partial capture packets into exactly 160 samples, apply Gate, then encode.
   Render Mixer output with its fixed 20 ms cadence and endpoint buffering.
   Capture backlog must be discarded on reactivation, never transmitted late.
4. Compile that adapter with MinGW and link `ole32`, `uuid` (and the converter's
   required Windows libraries). Add tests for worker lifetime, conversion and
   reconnects. The current MinGW target compiles only the pure logic; it does
   not establish that WASAPI works. Add mute/deafen/per-speaker controls and
   record counters/levels only. Headphones are recommended for initial tests;
   echo cancellation, noise suppression and adaptive VAD are not implemented.

## Verification and live acceptance

`MUTANT_JOBS=2 make -j2 test` in `world/` includes `voice_test.cpp`, real UDP
stand-ins in `test_voice.py` and radius, sender echo, stale/replayed frames,
authentication, rate, visibility, policy, position freshness, game epoch and
endpoint mutants. The policy suite checks default,
strict parsing and persistence, with a default-on mutant. In `launcher/`, the
same command includes known codec vectors, a waveform round trip, strict wire
parsing, gate decisions, ordered/reordered/lost/late frames, session/stream
changes, caps, attenuation, clipping and jitter protection mutants.

After the remaining worker and WASAPI work, the caller should run two group
games from their own saves with this server, `voice=on`, and two opted-in
launchers. Record each game's broadcast area/position and the voice worker's
capture/encode/send/receive/render counters, gain, queue depth and late drops
(no audio payloads). Drive both games through `pad.script`: stand at 0, 15,
29 and 31 metres separation, including vertical separation. Verify near-full,
half, faint and silent output respectively using loopback RMS measurement;
verify no self output. With a third far player verify no receive counter
increase; repeat with another area, an unshown player and voice off locally and
on the server. PTT release must stop new sends immediately; VAD must release
after 200 ms. Introduce loss and reordering, then resume after a device or
network interruption: no old speech burst, bounded queues, no game input/focus
changes. Close one game: its microphone must stop and others' queues expire.
Disable policy while speaking and verify delivery stops, then re-enable and
verify reattachment is required. Audio quality, Windows device compatibility,
CPU/latency under game load and this end-to-end path are unknown until run.
