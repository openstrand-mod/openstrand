# Proximity voice chat

The protocol, server router, audio pipeline and Windows WASAPI worker for opt-in proximity voice chat in group play.
For contributors implementing, testing or auditing voice chat. For player setup instructions, see
[docs/players/voice.md](../players/voice.md). For verification status and the live acceptance checklist, see
[docs/verification/launcher-proxy.md](../verification/launcher-proxy.md#proximity-voice-chat).

- [Architecture and process boundary](#architecture-and-process-boundary)
- [Server router](#server-router)
- [Audio codec, distance attenuation and rate limits](#audio-codec-distance-attenuation-and-rate-limits)
- [Client gate and mixer](#client-gate-and-mixer)
- [Voice envelope version 1](#voice-envelope-version-1)
- [Launcher implementation](#launcher-implementation)
- [Known limits](#known-limits)
- [Game-free tests and mutants](#game-free-tests-and-mutants)

## Architecture and process boundary

The launcher (`deathstranding-coop.exe`) owns voice capture, encoding, UDP transport, jitter mixing and playback. The
game mod (`mod.dll`) remains responsible only for its existing authenticated broadcast `HELLO`s and player positions.
Voice shares the OpenStrand server's existing UDP relay port (49100 by default) over a separate launcher socket. It
never opens a game-memory handle, never sends microphone samples through the mod, and writes nothing to `mod.json`.

## Server router

`world/voice.*` implements a socket-free router; `world/main.cpp` dispatches `DSV1` datagrams to it alongside the
`DSR1` presence relay.

- **Eligibility:** the relay supplies each fresh local broadcast player's ID, roster epoch, build identity, area and
  latest known position. Linked-server players, pairs-mode players, players without a position and players whose latest
  `HELLO` is older than 1,500 ms are ineligible. A game restart, timeout, kick or ban invalidates the voice attachment.
  Audio frames never update player positions or extend game liveness.
- **Server policy:** `voice` defaults to `off` in every preset (`friends`, `solo`, `public`). The server owner must set
  `voice=on` via `--policy-set voice=on` at startup or the owner policy API while running; the setting is saved in
  `world.json` and shown in words before joining. The router checks the policy on every packet and every 250 ms tick.
  Turning `voice` off clears all attachments; turning it back on requires fresh attachments.
- **Attachments:** the launcher attaches with the player's existing relay token and a random nonzero 64-bit session
  nonce. No separate login or identity is introduced. The game must have joined the relay first. Another socket or
  nonce cannot replace an active attachment. The launcher repeats `ATTACH` every 500 ms; attachments expire after
  1,500 ms. The router holds at most 1,024 attachments and prunes expired ones on ticks. `WELCOME` replies are limited
  to 4 per second per authenticated attachment. Invalid credentials receive no reply. Voice cannot add players, consume
  the game's broadcast rate bucket or cross an OpenStrand link.

## Audio codec, distance attenuation and rate limits

- **Listener selection and gain:** for each audio frame, only other attached players are eligible. The listener must be
  shown the speaker by the relay (respecting its player cap, friends list and visibility choice) and must share the
  same area, game build and mod wire identity. Three-dimensional distance must be strictly less than 30 m. Gain is
  `round(65535 * (1 - distance / 30))`, clamped to at least `1` inside 30 m and `0` at or beyond 30 m. The speaker
  never receives their own audio. Selection uses the relay's positions at its normal cadence rather than audio-supplied
  positions.
- **Codec and bandwidth:** each frame holds 160 mono G.711 mu-law samples at 8 kHz (20 ms). The original MIT codec is
  in [`vendor/g711/`](../../vendor/g711/README.md) (whose README documents the rationale relative to Opus). Each
  208-byte datagram costs 83.2 kbit/s per audible speaker before IP/UDP headers (94.4 kbit/s with IPv4/UDP). The server
  forwards encoded bytes without decoding or mixing.
- **Rate and freshness:** senders are limited to 50 frames/s with a burst of 3. Sequence numbers use half-range wrap
  comparison. Frames older than 250 ms, more than 60 ms ahead of server time, replayed or out of order are dropped.
  Live audio is never retransmitted.
- **Transport security and logging:** voice uses the same trust model as the rest of the UDP relay (unencrypted, not
  independently MACed). Audio payloads and relay tokens must never be written to logs or diagnostics.

## Client gate and mixer

`launcher/voice.*` provides the codec wrapper, input gate and jitter mixer:

- **Input gate:** muted by default. Supports push-to-talk (PTT) or voice-activity detection (VAD, RMS threshold `600`
  on signed 16-bit PCM with a 200 ms release hold).
- **Jitter buffer and mixer:** accepts server-clock `DELIVER` frames, delays playback by 120 ms after capture (leaving
  headroom for two relay hops over the internet plus clock-offset error; 60 ms was insufficient), permits reordering
  within a bounded sequence window, rejects self, wrong-session, replayed and late packets, and buffers at most
  32 speakers x 16 frames. Lost frames render as silence. Stream nonce changes reset the speaker's queue; retired
  streams with older timestamps cannot replace the current stream. One frame renders per 20 ms of playout time; a
  missed callback discards the backlog. Per-speaker gain is applied before saturating the mixed sum.
- **Caller responsibilities:** filter incoming packets by the server's exact IPv4 address and UDP port before parsing,
  map the local monotonic clock to the server clock, and clear the mixer on mute or disconnect. The mixer never infers
  authentication from packet fields.

## Voice envelope version 1

Little-endian binary protocol. Every datagram begins with an exact 48-byte header; reserved bytes and fields unused by
a type must be zero. `launcher/voice_wire.h` rejects unknown types, wrong lengths, wrong versions, non-canonical token
padding and nonzero reserved bytes. The dedicated `DSV1` magic keeps voice independent of `mod::WireBuild`.

| Offset | Bytes | Field |
|---|---:|---|
| 0 | 4 | Magic ASCII `DSV1` |
| 4 | 2 | Version `1` |
| 6 | 1 | Type: `ATTACH=1`, `WELCOME=2`, `AUDIO=3`, `DELIVER=4`, `DETACH=5` |
| 7 | 1 | Reserved zero |
| 8 | 8 | Player ID (`DELIVER`: speaker's server-verified ID) |
| 16 | 8 | Recipient attachment nonce (`ATTACH`/`AUDIO`/`DETACH`: sender's nonce) |
| 24 | 8 | Capture time in server monotonic milliseconds (`WELCOME`: server time) |
| 32 | 4 | Source frame sequence (`0` allowed across wrap) |
| 36 | 2 | `DELIVER`: gain `1..65535`; `WELCOME`: radius in centimetres (`3000`) |
| 38 | 2 | Reserved zero |
| 40 | 8 | `DELIVER`: speaker's attachment nonce (stream ID); otherwise zero |

| Type | Direction | Total bytes | Payload and unused fields |
|---|---|---:|---|
| `ATTACH` 1 | Launcher to server | 80 | Appends 32-byte zero-padded relay token (`1..32` chars from `[A-Za-z0-9_-]`); stamp, sequence, gain and stream are `0` |
| `WELCOME` 2 | Server to launcher | 48 | Sequence and stream are `0` |
| `AUDIO` 3 | Launcher to server | 208 | Appends 160 G.711 mu-law samples; gain and stream are `0` |
| `DELIVER` 4 | Server to launcher | 208 | Appends 160 G.711 mu-law samples; server stamps recipient nonce, gain and speaker stream nonce |
| `DETACH` 5 | Launcher to server | 48 | Stamp, sequence, gain and stream are `0` |

The server accepts only `ATTACH`, `AUDIO` and `DETACH`; the client accepts only matching `WELCOME` and `DELIVER`. The
router derives the speaker from the authenticated attachment and verifies `AUDIO` ID, nonce and socket address. Version
1 has one codec only; adding Opus requires a new negotiated version or an explicit validated codec field.

## Launcher implementation

- **Pure client and resamplers (`launcher/voice_client.*`):**
  - Opt-in `launcher.ini` settings: `voice_mode` (`off` default, `ptt`, `vad`), `voice_ptt`, `voice_volume`
    (`0..200` %), `voice_input`, `voice_output`. Never written to `mod.json`.
  - Server rule `voice=on|off` is rendered in words by `world/api.cpp` and parsed into `Session::serverVoice`
    (`launcher/strand.cpp`). The worker refuses to start unless both the player opted in and `serverVoice` is true.
  - `CaptureResampler` converts 8..192 kHz, 1..8 channel `float32`/`int16`/`int32` audio to 8 kHz mono PCM with
    Hamming-windowed sinc anti-alias filtering and emits exact 160-sample (20 ms) frames; `reset()` drops any pending
    backlog on device discontinuity or reconnect.
  - `RenderResampler` upsamples 8 kHz mono mixed PCM to endpoint format with bounded buffering. `readyFrames()` reports
    how many complete endpoint frames are queued; the device layer writes only those so a shortfall becomes a device
    underrun rather than mid-stream inserted silence.
  - Playback is device-paced (`renderFramesNeeded`): keeps about 40 ms queued across the endpoint and resampler,
    renders the mixer frame due when queued (preventing endpoint buffering from eating the jitter budget), and restarts
    the playout clock on slip (`renderClockSlipped`: a stalled device drops its backlog; clock drift costs one brief
    glitch).
  - `ds::voice::Client` filters incoming datagrams strictly by server IPv4 and UDP port, estimates server clock offset
    from timed `ATTACH`/`WELCOME` exchanges, repeats `ATTACH` every 500 ms, clears queues on 1,500 ms timeout or
    `DETACH`, supports live mute/deafen/volume, and emits counter-only diagnostics (never tokens, IPs or audio).
- **Windows WASAPI + UDP worker (`launcher/voice_wasapi_win.*`):**
  - Uses Win32 `CreateThread`, COM MTA (`CoInitializeEx`), `IMMDeviceEnumerator` and `IAudioClient` in shared
    event-driven mode (`IAudioCaptureClient`, `IAudioRenderClient`), handling `AUDCLNT_BUFFERFLAGS_SILENT`,
    `AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY` and `AUDCLNT_E_DEVICE_INVALIDATED` with RAII COM cleanup on all exit
    paths.
  - Polls the chosen non-colliding PTT key (`T` default, `F4`, `Caps Lock`, `Right Alt`, `Mouse 4`, `Mouse 5`) via
    read-only `GetAsyncKeyState` without injecting input or changing window focus.
  - Opens no audio endpoint until the player opts in and hosts or joins a group server with `voice=on`. Switching mode
    to `Off`, clicking **Stop voice**, closing the game or closing the launcher stops and joins the worker thread,
    sends `DETACH`, and releases all audio devices.
- **Launcher UI (`launcher/main.cpp`):**
  - **Settings** tab: voice mode (**Off** / **Push to talk** / **Voice activation**), PTT key, playback volume %, and
    microphone/output dropdowns (enumerated lazily when opening Settings).
  - **Play** tab: compact voice status bar with **Mute**, **Deafen** and **Stop voice** buttons while active.

## Known limits

- Not built: echo cancellation, noise suppression, adaptive VAD, per-speaker volume sliders, audio encryption.
- Same unencrypted LAN/VPN/trusted-server transport model as the presence relay.
- Live Windows audio quality, WASAPI device compatibility, Settings UI layout, area/distance scaling in the real game,
  and CPU/latency under load are unknown until run live on Windows.

## Game-free tests and mutants

```sh
make -C world test
make -C launcher voice-test
```

- **`world/`:** `voice_test.cpp`, real UDP stand-ins in `test_voice.py`, policy text/default checks, and 10 voice relay
  mutants (radius, sender echo, stale/replayed frames, authentication, rate, visibility, policy, position freshness,
  game epoch and endpoint).
- **`launcher/`:** `voice_test.cpp` (5 mutants: `VOICE_JITTER_STALE`, `VOICE_JITTER_CAP`, `VOICE_JITTER_REPLAY`,
  `VOICE_MUTE`, `VOICE_WIRE_LENGTH`), `voice_client_test.cpp` (9 mutants: `VOICE_OPTIN`, `VOICE_SERVER_OFF`,
  `VOICE_SETTINGS_DEFAULT`, `VOICE_ANTIALIAS`, `VOICE_RESET_BACKLOG`, `VOICE_CLIENT_SOURCE`, `VOICE_CLIENT_TIMEOUT`,
  `VOICE_VOLUME`, `VOICE_RENDER_UNDERRUN`), `test_voice_client.py` (two real `ds::voice::Client` + resampler instances
  over UDP loopback against built `coop-world` at 0 m, 15 m and 31 m), `STRAND_VOICE` in `test_mutants.py`, and MinGW
  cross-compilation of `voice.o`, `voice_client.o`, `voice_wasapi_win.o` and `deathstranding-coop.exe`.
