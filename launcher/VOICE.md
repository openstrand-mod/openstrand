# Proximity voice chat

Built and tested without a game; not run live. The server relay router, codec,
pure client protocol/resampler/jitter logic, launcher Settings UI, and Windows
WASAPI + UDP worker are implemented and compiled (`deathstranding-coop.exe`
with MinGW). No Windows program or audio device has been run by these tests.

The voice process is the launcher. The game mod remains responsible only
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
playback 120 ms after capture (two relay hops to a rented server over the
internet plus clock-offset error; 60 ms left no room for that), allows reordering within a bounded sequence window, rejects
self/session/replay/late packets, and buffers at most 32 speakers x 16 frames.
Loss produces silence. Stream changes reset the decoder queue; retired streams
with older stamps cannot replace the current stream. One frame is rendered per
20 ms of playout time; a missed callback discards the backlog. Gain is applied before saturating the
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

## Launcher implementation

- **Pure client and resampler (`launcher/voice_client.*`):**
  - Opt-in Settings (`voice_mode=off|ptt|vad`, `voice_ptt`, `voice_volume` 0..200%,
    `voice_input`, `voice_output`), default Off; never written to `mod.json`.
  - Server policy `voice=on|off` is shown in words before joining (`world/api.cpp`)
    and read into `Session::serverVoice` (`launcher/strand.cpp`). The worker refuses
    to start unless both the player opted in and the server allows voice.
  - `CaptureResampler` converts 8..192 kHz, 1..8 channel `float32`/`int16`/`int32`
    endpoint audio to 8 kHz mono PCM with Hamming-windowed sinc anti-alias filtering
    and aggregates exact 160-sample (20 ms) frames; `reset()` discards all pending
    backlog on device discontinuity or reconnect.
  - `RenderResampler` upsamples 8 kHz mono mixed PCM to endpoint format with bounded
    buffering. `readyFrames()` says how many endpoint frames the queue can fill;
    the device layer writes only those, so a short queue becomes a device underrun
    rather than silence inserted mid-stream.
  - Playback is paced by the device's demand (`renderFramesNeeded`): the worker
    keeps about 40 ms queued in the endpoint and the resampler, renders the mixer
    frame due when it is queued (so the endpoint buffer does not eat the jitter
    budget), and restarts the playout clock when it slips (`renderClockSlipped`:
    a stalled device drops its backlog; drift between the device and tick clocks
    costs one short glitch).
  - `Client` filters incoming datagrams strictly by the server's IPv4 address and
    UDP port, estimates server clock offset from timed `ATTACH`/`WELCOME` exchanges,
    repeats `ATTACH` every 500 ms, clears queues on 1500 ms timeout or `DETACH`,
    supports live mute/deafen/volume, and formats counter-only diagnostics (never
    tokens, IPs, or audio payloads).
- **Thin Windows WASAPI + UDP worker (`launcher/voice_wasapi_win.*`):**
  - Uses Win32 `CreateThread`, COM MTA (`CoInitializeEx`), `IMMDeviceEnumerator`,
    and `IAudioClient` in shared event-driven mode (`IAudioCaptureClient`,
    `IAudioRenderClient`), respecting `AUDCLNT_BUFFERFLAGS_SILENT`,
    `AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY`, and `AUDCLNT_E_DEVICE_INVALIDATED`
    with RAII COM cleanup on every exit path.
  - Polls the chosen non-colliding PTT binding (`T` default, `V`, `F4`, `Caps Lock`,
    `Right Alt`, `Mouse 4`, `Mouse 5`) with read-only `GetAsyncKeyState` (never
    injects input or changes focus).
  - Opens no audio endpoint until the user opts in and joins/hosts a group server
    with `voice=on`. Switching to `Off`, clicking **Stop voice**, closing the game,
    or closing the launcher stops and joins the worker, sends `DETACH`, and
    releases all devices.
- **Launcher UI (`launcher/main.cpp`):**
  - Settings tab: Voice mode (`Off` / `Push to talk` / `Voice activation`),
    PTT key, playback volume %, microphone and playback endpoint dropdowns
    (populated lazily when opening Settings).
  - Play tab: compact voice status bar with Mute, Deafen and Stop voice buttons
    while active.
- **Known limits (not yet built):** echo cancellation, noise suppression, adaptive
  VAD, per-speaker volume sliders, and audio encryption (same unencrypted LAN/VPN
  transport model as the rest of the relay). Headphones are recommended for live tests.

## Verification and live acceptance

`MUTANT_JOBS=2 make -j2 test` in `world/` includes `voice_test.cpp`, real UDP
stand-ins in `test_voice.py`, policy text/default checks, and 10 voice relay
mutants (radius, sender echo, stale/replayed frames, authentication, rate,
visibility, policy, position freshness, game epoch and endpoint). In `launcher/`,
the same command runs `voice_test.cpp` (5 mutants), `voice_client_test.cpp`
(9 mutants covering opt-in, server policy, settings default, anti-aliasing,
backlog reset, remote source filter, attach timeout, playback volume and
playback underrun padding),
`test_voice_client.py` (two real `ds::voice::Client` + resampler instances over
UDP loopback against the built `coop-world` at 0 m, 15 m and 31 m), `STRAND_VOICE`
in `test_mutants.py`, and MinGW compilation of `voice.o`, `voice_client.o`,
`voice_wasapi_win.o` and `deathstranding-coop.exe`.

For live Windows acceptance, the caller should run two group
games from their own saves with this server, `voice=on`, and two opted-in
launchers. Record each game's broadcast area/position and the voice worker's
`VOICE stop ...` counters (capture/encode/send/receive/render, gain, queue depth,
drops; no audio payloads). Drive both games through `pad.script`: stand at 0, 15,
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
Settings UI layout on screen, CPU/latency under game load and this end-to-end
WASAPI path are unknown until run on Windows.
