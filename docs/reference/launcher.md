# Launcher

The implementation, protocols, generated configurations, CLI flags and test suites for the Windows launcher
(`launcher/`, built as `openstrand.exe`). For contributors and developers. For player instructions, see
[docs/players/launcher.md](../players/launcher.md), [docs/players/test-saves.md](../players/test-saves.md) and
[docs/players/voice.md](../players/voice.md). For proximity voice internals, see [voice.md](voice.md). For verification
records, see [docs/verification/launcher-proxy.md](../verification/launcher-proxy.md#launcher).

- [Overview and standard alignment](#overview-and-standard-alignment)
- [Two-player lobby, discovery and generated config](#two-player-lobby-discovery-and-generated-config)
- [Shared world (two-player lobby)](#shared-world-two-player-lobby)
- [Group play on an OpenStrand server](#group-play-on-an-openstrand-server)
- [Challenges tab](#challenges-tab)
- [Jobs tab](#jobs-tab)
- [Diagnostics, session logs and firewall check](#diagnostics-session-logs-and-firewall-check)
- [Setup integration](#setup-integration)
- [Steam launch, launcher ticket and data layout](#steam-launch-launcher-ticket-and-data-layout)
- [Test saves pack format and CLI](#test-saves-pack-format-and-cli)
- [Playthroughs](#playthroughs)
- [Game-free tests and mutants](#game-free-tests-and-mutants)
- [Live check procedure](#live-check-procedure)
- [Remaining standard work](#remaining-standard-work)

## Overview and standard alignment

`openstrand.exe` is a native Win32/C++17 application cross-compiled with MinGW-w64 (`make -C launcher all`)
requiring no GUI framework or extra runtime. It follows the
[coop-mod-kit standard](https://github.com/TommoDotCommo/coop-mod-kit/blob/main/STANDARD.md):

- **A1:** tabs **Play**, **Saves**, **Challenges** (the one game-specific tab), **Jobs**, **Settings**, **Group settings**, **About**.
- **A2 / A3:** **Host**, **Join** and **Solo** with one primary action; lobby as a state of **Play**.
- **B1/B2/B5–B9, C3–C5, D3:** network discovery, CRC-checked invites, readiness and start handshake.
- **E1, F1, G3:** settings saved on change, isolated co-op saves and backups, per-user protocol URI registration.

The UI uses standard Win32 controls with keyboard focus and resizes to 1280x720. **Enter** confirms the focused
action, **Esc** returns to **Play** (with confirmation before leaving a lobby), and **F1** opens the quick guide.

## Two-player lobby, discovery and generated config

Two-player lobbies are legacy; new development targets group play on an OpenStrand server.

- **Player name:** 1–32 printable ASCII characters (required by `mod/config.cpp`).
- **Discovery and invites (`launcher/vendor/coop_invite.h`, `coop_discover.h`):**
  - Join scans every up IPv4 adapter's directed broadcast on the configured default port and the next three ports,
    online Tailscale peers (including shared-in nodes) and recent hosts, refreshing every 5 s while open.
  - Invites use the kit's CRC-checked Crockford base32 v1 payload with prefix `DS` and probe game ID `DSDC`. All routes
    probe in parallel; a 300 ms preference orders LAN before Tailscale before internet. Scans complete within a 1.2 s
    reply window after Tailscale lookup.
  - Mismatched versions remain visible and unjoinable. Invite-only replies hide the host name and require the lobby
    secret. The launcher answers `CPQ2`/`CPS2` (and `CPQ1`) with rate limiting while its lobby owns the game port.
  - A 16-byte `DSL1` launcher exchange negotiates the session, observed peer address, readiness and acknowledged Start;
    it is not a game-protocol packet and never contacts the publisher's service.
- **Ports and two-player `mod.json` (`core.cpp`):**
  - Mod ports are `49000 + slot` by default. The host selects any port `1024`–`65435` (`--port`, Settings; default `49000`);
    the guest uses the next port with opposite host/client slots. A host port outside `49000`–`49014` is given to the mod as
    `udp_port` and `peer_udp_port` (slots 0 and 1). The upper bound keeps the server port (host port + 100) valid. Both configs share the nonzero 32-bit invite secret as `session` and list the peer's numeric IPv4 address in
    `COOP_NETWORK_PEERS`.
  - Generated keys (`launcher/core.cpp` `config`): `role` (`host` or `client`), `peer`, `slot`, `peer_slot`,
    `nickname`, `provider: "game"`, `session`, `required: true`, `logging: true`, `game_thread`, `puppet_probe`,
    `partner: "own"` (falls back to the resident double until the own body exists), `partner_gear`, `partner_marker`
    (no ping key), `partner_vehicle`, `partner_cart`, `carry_visual`, `partner_tag`, `help_page`, `server_info`,
    `notices` (false in solo play), `share_environment: "rain"` (rain only, never time of day), `share_enemies`,
    `share_orders`, `share_order_units`, `share_roads`, `share_saved_structures`, and `discovery_sha256` (the pinned
    executable's SHA-256). With the shared world (not in solo play): `online_server`. With a chosen challenge: `route`.
    The launcher has no test mode setting (removed 2026-12-04): it never writes `test_mode` for a lobby, and an old `test_mode` line in `launcher.ini` is ignored. Not written: `passenger_key` (the mod's default, **J**),
    `partner_likes` (**L**), `auto_continue` and `virtual_pad` (all off).
- **Host save handoff (`saves.h`, `saves.cpp`):**
  - Pull protocol over the lobby socket: `DSS1` query, offer (size, CRC-32, title), `get(index)`, 1 KiB chunks. Every
    datagram carries the lobby secret and nonce and accepts only the two lobby endpoints; the host keeps no per-guest
    state.
  - Files are accepted only when CRC-32 matches and the payload parses as a valid checkpoint. Inside the encrypted
    block, the owning account is `steam_<64-bit id>`, re-signed for the guest's currently signed-in Steam account
    (container and cipher after `mi5hmash/DeathStrandingSaveDataResigner`, MIT). The block's first 8 bytes stay
    plain; every byte after them is XORed with a 16-byte key (MurmurHash3 x64-128 of the block's 4 salt bytes and 12
    fixed ones) that repeats to the block's last byte, including the bytes after the last whole 8-byte word.
  - Existing guest co-op saves move to `backups\before-join-<time>`; offering an identical save changes nothing.

## Shared world (two-player lobby)

When **Settings** → **Shared world** is enabled (off by default; `--shared-world` enables it for one launch), the host
starts `openstrand-server.exe` beside the launcher for the two-player session ([group-server.md](../hosting/group-server.md)):

- The host's setting travels in the lobby packets and overrides the guest's (both launchers must match version).
- Listens on TCP the host port + 100 (`49100` for UDP `49000`), bound to loopback if both games are on one PC and `0.0.0.0`
  otherwise, with path prefix `w<secret>`. The host's Windows Firewall must allow `openstrand-server.exe` on that port.
- Host signs in at `127.0.0.1`, guest at the host's IP; same-PC runs append `/k/host` and `/k/guest` to distinguish
  accounts under one Steam login.
- Persists `world\world.json` in the co-op data folder and exits automatically 6 hours after the last request.
- Not used in solo sessions.

## Group play on an OpenStrand server

In group play there is no partner link and no lobby. One player hosts `openstrand-server.exe` (or players join a rented Linux
server) and every game connects to that server alone.

### Hosting and joining flow

- **Host:** **Play** → **Host a game** (a group server unless `legacy_lobby` is on; `host_story` is `own` or `shared`; `shared` in a launcher that was never started, `own` when a used launcher has no value) and **Settings** → **Rules of a new group world** (`group_policy`:
  `friends`, `solo` or `public`; see [server-rules.md](../hosting/server-rules.md)).
  1. Generates `group_secret` once (random nonzero 32-bit integer in `launcher.ini`; delete the line to rotate).
  2. Starts `openstrand-server.exe` before writing `mod.json`: `--port P --bind 0.0.0.0 --prefix wKEY --data world\world.json
     --idle-exit 21600 --policy RULES --relay-port P --relay-key wKEY --owner HOSTKEY`, where `P` is the host port + 100
     (`49100` by default; TCP and UDP). `--policy` sets rules for a new world only; existing worlds retain their saved
     policy (the owner changes it with `openstrand-server policy` while the server is stopped). An already-running server stays
     running and the duplicate start exits. The server exits after 6 hours idle. Windows Firewall must allow
     `openstrand-server.exe` on `P` TCP and UDP (the launcher does not check or modify server firewall rules).
  3. On a keyed server (`identity=keys`), waits up to 10 s for the server to answer and requests a sign-in ticket and
     relay token before writing `mod.json`.
  4. Writes `mod.json` and launches the game through Steam.
- **Joiner:** pastes a `DSG-...` group invite (code, join URL or `openstrand://` link; clipboard is offered
  automatically):
  1. Probes TCP connectivity to port `P` across all invite routes in parallel for up to 1.5 s and selects the first
     responding route in invite order (LAN before Tailscale). Refuses to start if none answers.
  2. Queries the server's launcher API ([server-api.md](server-api.md#launcher-api)), displays rules
     and existing counts, and prompts for sharing choices (`offer_builds`, `offer_old`). Cancel starts nothing.
  3. Writes `mod.json` with that server address (also placed in `COOP_NETWORK_PEERS`) and launches the game. A joiner
     on the host's own PC connects on loopback and signs in as `/k/p<id>` (never the host's account).

  There is no Ready or Start, and the host's launcher need not be open, only the server.

### Group invite (`DSG-`), player ID and player keys

- **`DSG-` invite:** reuses the CRC-checked Crockford base32 v1 payload of `DS-`, encoding `group_secret`, server port
  `P` (`1024`–`65535`; an older launcher accepts only `49100`–`49114`) and LAN/Tailscale routes. Older launchers without `DSG` support treat it as a hostname and fail
  without joining a lobby. Whoever has the invite can join: it is the only secret, and it travels unencrypted.
- **`player_id` (`launcher.ini`):** generated once from 49 random bits of the OS RNG (`1` to `562949953421312`, fitting
  the 15-digit limit of `mod.json`). Never derived from the Steam ID. On keyed servers, `player_id` is replaced by the
  relay ID derived from the player's key.
- **`player.key` (`world/identity.h`, `launcher/strand.h`, `vendor/monocypher/`):** an Ed25519 key pair created once
  beside `launcher.ini`. The secret half never leaves the PC; **Settings** shows the first 16 hex digits of the public
  key in groups of four. An unreadable `player.key` is a hard error and is never replaced automatically. Backups do
  not copy `player.key`. Under `identity=keys`:
  - All launcher API calls except policy reading are Ed25519-signed on the server's clock.
  - Before launch, the launcher fetches a sign-in ticket (valid 30 min until game sign-in; written into `online_server`
    as `.../wKEY/t/TICKET/auth/ds`) and a relay token (written into `relay_key`).
  - The host passes `--owner HOSTKEY` regardless of preset so owner calls (`/coop/owner/...`) are always signed.

### Generated group `mod.json` keys

Every group start writes `mod.json` without `peer`:

| Keys | When written |
|---|---|
| Connection: `server`, `relay`, `relay_key`, `session`, `player_id`, `relay_mode`, `online_server` | Always |
| `slot`, `nickname`, `provider`, `required`, `logging`, `game_thread`, `puppet_probe`, `discovery_sha256` | Always |
| `others`, `others_gear`, `others_carry`, `others_vehicles`, `others_carts`, `partner_tag`, `help_page`, `server_info` | Always |
| `group_pings`, `route_together` | Always |
| `strand_token`, `strand_notices`, `offer_strand`, `chat`, `player_map`, `player_hud`, `player_stats`, `travel`, `player_colours` | With a notice token |
| `group_roads`, `group_enemies`, `group_orders`, `group_together`, `case_ledger`, `share_world_cargo` | With a notice token |
| `server_world` | With a notice token, when the server names a world |
| `build_received`, `build_social` | Per the player's `build_received` setting |
| `group_handover`, `handover_key` | With a notice token and other players drawn; no setting |
| `group_signals`, `group_shout`, `group_rescue`, `lost_cargo_notices`, `group_materials`, `group_signs`, `group_load` and the other boxes of Group settings | Per the player's own box (materials, signs and loading on by default; the rest off); signals, rescue and shouts need other players drawn, shouts also signals; the rest need the notice token |
| `quick_chat` | Per the player's `quick_chat` setting, with a notice token |
| `jobs`, `strandbox`, `job_token` | With **Publish jobs from Strandbox on group servers (opt-in)** and a job token |
| `route` | When a challenge is chosen on the Challenges tab |
| `free_build`, `test_mode` | Per the server's rules (`test_mode` never from the launcher's own settings) |

### Job publishing opt-in

**Settings** → **Publish jobs from Strandbox on group servers (opt-in)** is off by default
(`launcher.ini`, `[launcher] publish_jobs=0`). `--publish-jobs` enables it for one launch. It applies to group
hosting and joining, including the headless group flow; it is independent of the Group settings.

Before writing the game's config, the launcher requests `POST …/coop/job-token` with the identified `player` and
`publish: true`, signed under `identity=keys`. It keeps the credential in memory and writes `job_token` with
`jobs: true`, `strandbox: true` and `strandbox_key: 117` (**F6** unless the player chose another key or none, Group settings; Strandbox's own key: the player needs neither test
mode nor the debug menu to open it) to `mod.json`. The mod reads the server's job policy; publishing remains subject
to that policy. A refused, unavailable, malformed or read-only credential stops an opted-in launch with a message.
Older servers can still be joined with the setting off.

The launcher never prints the credential or saves it in `launcher.ini`; diagnostics hide it. Turning the setting
off omits `job_token` on the next config write, including a previously fetched token. It does not revoke a token
already held by a running game. Local job drafts remain available without publishing. The launcher's jobs tab is
not built.

### Group configuration details

- **Connection:** `relay_mode` is `"broadcast"`. The address is `127.0.0.1` for the host and the selected route for a
  joiner. `online_server` is `http://<addr>:P/wKEY/auth/ds`, `.../wKEY/t/TICKET/auth/ds` under keys, or ends in
  `/k/p<id>` for a same-PC joiner without keys. On keyed servers `relay_key` is the relay token and `player_id` the
  key-derived relay ID. The launcher refuses 0 drawn bodies before writing.
- **Always:** `others` is the player's number of drawn bodies (15 by default, at most 32), `others_carry: 4`,
  `others_vehicles` and `others_carts` (other players' vehicles and floating carriers), `group_pings` (**B**, **L**)
  and `route_together` (**K** at a challenge's start), `discovery_sha256` (the pinned executable's SHA-256).
- **With a notice token:** the token comes from `POST .../coop/notice-token` (signed under keys). `strand_token` reads
  only that player's own objects' states; a newer join invalidates the previous token. With `offer_strand` the game
  reads the player's `offer_old` choice with the same token every 5 s and uploads the structures in his save one at a
  time, only while that choice is yes. Older servers without this endpoint give no token: these keys are omitted and
  the game still launches.
- **`build_received`:** on by default, per player. Off writes `"build_received": false` and omits `build_social`. Not
  written for the two-player shared world.
- **Hand-over and the former umbrella (`group_features.cpp`):** `new_group_features` was dissolved on 2026-12-04. `group_handover` and `handover_key` (`72`, or the key chosen in Group settings that the mod accepts) are written in every group session with a notice token and other players drawn; the case ledger's give runs in that path. `group_load` is on by default. `group_materials` and `group_signs` are on by default; `group_signals`, `group_shout`, `group_rescue` and `lost_cargo_notices` are off by default and have a box each under **New — please test** on Group settings. The mod refuses shouts without signals, so a shout box alone writes nothing. A `new_group_features=1` in an older `launcher.ini` is read once (those four boxes start ticked unless their own key is there) and never written again. **H** is both the hand-over key and the carry key: with `group_carry` and `group_handover` on and the same key, the mod gives each press to carrying while a carry goes on or a player near is down or caught, and to the hand-over otherwise. Shared lockers need no mod key.
- **`share_story_cases`:** always on in group play (owner, 2026-12-04): the launcher has no switch for it, ignores the key in an older `launcher.ini` and writes `"share_story_cases":true` with the server's notice token. A hand-written `mod.json` can still set it to `false`.
- **`quick_chat`:** `quick_chat=1` in `launcher.ini` (off by default), set by **Group settings** → **Quick chat wheel**. Written
  beside `chat`, so only with a notice token; never in solo or two-player configs.
- **`test_mode`:** in group play, written as `"test_mode":{}` solely from the server policy (`strand::usePolicy`). The launcher has no checkbox (removed 2026-12-04) and writes it for no solo or two-player game.

### Choices, My strand, Who I see and Collections

- **Remembered choices (`[server-ID]` in `launcher.ini`):** keyed by server world ID so address changes keep choices.
  Join defaults prefer the server's stored choice for the player, then the launcher's remembered choice, then the
  server's policy defaults (`offer_builds`, `offer_old`). Account identity is the remote player's 64-bit Steam ID
  (Steam must run), `p<id>` for a same-PC joiner, or the Ed25519 key account under `identity=keys` (Steam need not run
  for the API call). Older servers without the launcher API show an explicit notice and still allow joining.
- **My strand on this server (`strand.h`, `strand.cpp`):** operates on the server last hosted or joined in this launcher
  session. Lists the player's own structures (excluding structures imported across an OpenStrand link) with kind, area,
  state, likes and ID, and provides **Offer selected/all**, **Withdraw selected/all** (with server withdrawal rule
  confirmation), **My choices for this server**, **Who I see** (`GET`/`POST .../coop/friends`, short keys `a1b2 c3d4
  e5f6 a7b8`, visibility choice `everyone`/`friends`/`nobody`/game default; on a server without player keys friends are
  not recognised on the relay, and the window says so), and **Collections**:
  - `makeCollection`, `importCollection`, `readCollection`, `saveCollection`, `loadCollection` (`strand.h`).
  - **Make a collection of selected** and **Collect near me** (1–2000 m, default 100 m; requires the game running and
    having moved within the last 10 min) copy the `DSK1-...` string to the clipboard and save
    `collections\<name>-<UTC time>.dsk` without overwriting existing files.
  - **Import a collection...** validates the `DSK1-` string locally before sending, supports **Here** or **Original
    place**, and reports accepted counts, states and skipped items. Under `identity=none`, the launcher passes its
    `player_id` for **Here** and **Collect near me**; under keys, the server uses the key's relay ID.
- **Colour:** the launcher sends the automatic colour in the notice-token request and the server assigns one per player. The choice and its `your_colour` key were removed on 2026-12-04, because the game draws no colour ([player-colours.md](features/player-colours.md)); an old `your_colour` line is ignored.

### Server owner window and headless CLI (`owner.h`, `owner.cpp`)

Shown on **Play** only for the host who holds the server's `--owner` key for the server last hosted in this session.
Every call to `/coop/owner/...` is signed with that key on the server's clock, even on a Friends server. Displays
server name (`--name`), ID, preset, player count, **Players** (short key or `no key` without revealing Steam IDs,
linked builders as `Name · Home`, counts and likes, **Make member** / **Not a member** / **Accept all** / **Reject
all** / **Remove all** with `stay` vs `go` explanation and non-ban notice), **Waiting / held** queue (**Accept
selected** / **Reject selected**, skipping items awaiting builder confirmation), and **Rules** (live per-key edits and
preset reset; applies to subsequent uploads).

Headless test flags (all imply `--dev-direct` or go with it; exit `0` on success, `3` on refusal with no dialog):

- **Owner calls (no `--dev-start`; targets local server on `--port` with `--dev-session N` or kept `group_secret`):**
  one of `--owner-list`, `--owner-member PLAYER yes|no`, `--owner-remove PLAYER`, `--owner-accept OBJECT`,
  `--owner-reject OBJECT`, `--owner-accept-player PLAYER`, `--owner-reject-player PLAYER`, or `--owner-preset NAME`
  and/or repeated `--owner-set KEY=VALUE`, paired with `--owner-report FILE|-`. Emits one JSON line (`ok`, `action`,
  `message`, `server`, `name`, `policy`, `players`, `waiting`). `PLAYER` uses the report's `zygo_...` ID.
- **Group host/join (`--dev-direct --dev-start`, optional `--prepare-only`):** `--group-host` (`--dev-session N`,
  `--group-policy friends|solo|public`), `--group-join DSG-...`, or `--group-join A.B.C.D[:P]` (with `--dev-session N`,
  skipping the TCP probe), plus `--strand-builds yes|no|ask`, `--strand-old yes|no`, `--strand-policy FILE|-` (emits
  JSON: `fetched` in `ok|old|wrong-key|unreachable|bad`, `start`, `message`, `account`, `keyed`, `choices`, `policy`).
  With `--prepare-only`, `--group-join` still fetches tickets/tokens on keyed servers, while `--group-host` fetches
  them only if its server is already running.

### Group play limits

- Draws at most 15 nearby other players per game; server holds at most 1,024 players (`world/README.md`).
- Legacy two-player world sync does not run in group play.
- Launcher does not show a live group roster, has no Leave button (close the game), does not check the host's firewall
  for `openstrand-server.exe`, does not auto-refresh **Server owner**, and exposes kick/ban only via the server API or SSH
  ([rented-server.md](../hosting/rented-server.md)).

## Option text and Group settings

Every control of the launcher window and every `launcher.ini` key has an entry in `options_text.cpp` (portable, no window):
a short label, one or two plain sentences, when the option applies (now, next game start, only as host, when clicked, next
launcher start), who it affects (only the player, everyone in the group, the host) and, for a feature that is not complete, "Unfinished" with what is
missing (`Status::Unfinished` and `missing`; a built feature has no label, tried or not, and its verification is in
[STATUS.md](../../STATUS.md)). `options_text.h` assembles the sentences (`help`, `helpLine`).

- **Help strip:** a strip under the pages shows the text of the control under the mouse while the mouse moves, otherwise of the
  control with the focus, so keyboard and controller navigation read it too (`updateHelp` in the 100 ms timer). The
  same text is each control's tooltip.
- **One name per control:** the `control(page,Identifier,...)` helper records the identifier it was called with; the option text
  is looked up by that name. A control added through the helper needs an entry in `options_text.cpp`.
- **Check:** `options_text_test.cpp` reads `main.cpp` as text and fails when a control, or a key the launcher writes or reads in
  `launcher.ini` (including the keys of the update, voice, public list, job queue, challenge and group choices code), has no
  entry, when an entry names nothing that exists, when a text is empty, longer than the help strip, or uses an internal name,
  when an unfinished option does not say what is missing, when a built option is labelled, when a word for how far a feature was tried comes back, and
  when the "everyone must agree" mark is lost; it also fixes which options are unfinished and that a key the mod does not act on is not offered.
- **Group settings page:** `GroupChoices` (`group_features.h`) holds the choices; `groupChoicesFromIni`, `groupChoicesPairs` and
  `groupChoicesConfig` read, keep and write them; `extras()` lists the 19 built features that have a check box each, `keyOptions()` the keys of
  the five key pickers, `sessionKeys` settles the route and hand-over keys against each other, and `routeKeyConfig`, `keyChoicesConfig` and `strandboxKeyConfig` write the keys that depend on the rest of the config. [Keys the launcher writes from its Group settings](configuration.md#keys-the-launcher-writes-from-its-group-settings)
  lists them. The audit of all options is [launcher-options.md](launcher-options.md).

## Jobs tab

`launcher/jobs.h` and `jobs.cpp` implement the server calls, policy checks and next-launch queue; `main.cpp` binds
them to the **Jobs** tab. The launcher uses the shared `mod/jobs.*` reader to validate imported `DSJ1-` strings and
server documents. Import does not publish. Player instructions: [Jobs](../players/jobs.md#launcher-jobs-tab).

The tab lists community jobs from the current group server, fetches a selected version and checks its id, version
and digest. It copies paste strings and sends like/unlike requests. Queuing checks the job's modes and the server's
`job_actions`, `job_saves`, `job_fallback` and `hostile` rules. `job_board=off` hides results and ranks; the list
remains available.

`launcher.ini` stores `queued_job`, `queued_job_server` and `queued_job_mode`. At launch `jobs::configKeys` checks
the server identity and current rules again, then writes the job and mode to the mod config. A queued hostile job
sets `hostile` for that launch. Playing a queued job requests a run-only token unless publishing is separately
enabled; it does not enable Strandbox publishing.

`jobs::launched` clears the queue only after a successful group launch. Failed, solo and two-player launches keep
it. The mod loads `job` once at startup; loading it does not start a run. Live evidence:
[Launcher verification](../verification/launcher-proxy.md#jobs-tab).

## Challenges tab

`challenges.h` / `challenges.cpp` (paired with `mod/route.cpp`) implements the **Challenges** tab
([route-challenges.md](features/route-challenges.md)): manages locally recorded routes (**K** in game) and rule edits
(corridor width, start/finish zones, grace, time limit in minutes, minimum cases, no vehicles), **Copy string**, **Run
it next game**, **Publish on the group server**, `DSR1-` paste inspection, the last-used group server's challenge list
and best times, and submission of finished runs. Selected challenges persist as `challenge=` in `launcher.ini` and write
`route` into every generated `mod.json`.

## Diagnostics, session logs and firewall check

- **Diagnostics zip (`--diagnostics-zip` / About → Send diagnostics):** runs embedded Windows PowerShell exporter
  (`dist/diag.ps1`, `dist/diag-rules.json`; see [installer.md](installer.md#diagnostics-exporter)) hidden, collecting
  both log layouts (capped at 60 MiB of input by default), masked settings, text report,
  hardware/OS/WER/Defender/overlay info, network checks, hashed mod-file listing and `manifest.json` onto the Desktop;
  when that takes no file, into Downloads, then `diagnostics` in the co-op data folder. A failure shows the exporter's
  own step and reason and names the text report to send instead. The launcher's session log records the result, the
  time taken, the folders that refused the zip and whether the launcher ran as administrator.
  Nothing is uploaded. Developers inspect zips with [`tools/diag_report.py`](release.md#diagnostics-reader).
- **Text diagnostics (`--diagnostics`, headless):** writes `diagnostics-<time>.txt` (capped at 256 KiB) in the co-op
  data folder with launcher version, game folder/build status, installed files, mod config, data folder listing, and
  tails of recent mod/proxy/crash logs. Redacts session codes, invites, group keys (in invites, URLs and `relay_key`),
  sign-in tickets and `strand_token`; truncates non-loopback IPv4 addresses to two octets; replaces the Windows user
  name with `<user>`. Reads nothing outside the co-op data folder (never a save).
- **Session logs:** UTF-8 chained logs in `%LOCALAPPDATA%\OpenStrand\logs\` alongside game, proxy and Windows
  server logs ([common/README.md](../../common/README.md)). `[launcher] max_log_mb` in `launcher.ini` accepts `5`–`2000`
  (default `200`). Unhandled exceptions write a `.crash` marker and minidump.
- **Windows Firewall check (`firewall_win.h`):** read-only check (no administrator rights) on startup and lobby open for
  rules naming `ds.exe` on the two session UDP ports (a block rule wins). `--firewall-status` prints the one-sentence
  status headless with exit code `0` unknown, `1` off, `2` allowed, `3` blocked, `4` no rule. Never modifies firewall
  rules.

## Setup integration

Setup and the launcher share `launcher/install.h` / `install.cpp` ([installer.md](installer.md)).
Started from an extracted package (`coop-mod.json`, `avrt.dll`, `redirect-data\mod\mod.dll` beside the executable), the
launcher prompts once per start to install, update or repair, writing `.coop-receipt.json` beside each installed file
and refusing to overwrite a foreign or modified `avrt.dll`.

Headless Setup CLI verbs:

```powershell
.\openstrand.exe --setup status [--json] [<game folder>]
.\openstrand.exe --setup install <game folder> --yes
.\openstrand.exe --setup uninstall <game folder> --yes
```

Exit codes: `0` done, `1` failed, `2` usage, `3` unsupported build, `4` game running. Setup installs copy the launcher
package to `%LOCALAPPDATA%\OpenStrand\app\`. Release version comes from `VERSION` in `launcher/Makefile`
(set by `tools/release.sh`).

## Steam launch, launcher ticket and data layout

- **Steam registration and build check:** **Settings** chooses the Steam library entry for app `1850570`, verifying
  Steam registration and the pinned `ds.exe` SHA-256 before writing
  `%LOCALAPPDATA%\OpenStrand\redirect-data\mod\mod.json` and asking Steam to start the app. Never alters Steam
  launch options or DRM checks. Refuses launch if any copy of `ds.exe` is already running.
- **Single-use launcher ticket (`launch_win.h`, `redirect/release_startup_win.h`):** because a running Steam client
  cannot reliably inherit environment variables, the launcher writes
  `%LOCALAPPDATA%\OpenStrand\launcher-session.ini` (valid 120 s, bound to the exact `ds.exe` path). `avrt.dll`
  consumes and deletes it before installing hooks ([proxy.md](proxy.md#player-proxy-startup-avrtdll)).
- **Data folder and backup confinement:** co-op data lives in `%LOCALAPPDATA%\OpenStrand\` (`redirect-data\`,
  `backups\`, `collections\`, `logs\`, `world\`, `launcher.ini`, `player.key`, `recents.tsv`). **Back up** copies only
  `redirect-data\{local,roaming,documents,savedgames,profile}` to `backups\` while the game and lobby are closed,
  rejecting symbolic links, Windows reparse points and hard-linked save files. Game and data paths may hold any Unicode
  name: the ticket and the environment carry them as UTF-8, `launcher.ini` is written and read as UTF-8, and the group or
  shared-world server is started in `world\` and given `world.json` by name ([proxy.md](proxy.md#unicode-folders)).
- **Protocol handler and join page:** `openstrand.exe --register-protocol` writes `HKCU` only, quoting the
  launcher path and URI separately. Web invites point to
  `https://openstrand-mod.github.io/openstrand/join/#DS-...` (pasting the URL or code into the launcher works
  offline). The page's source is `docs/join/index.html`; GitHub Pages publishes a copy from the `gh-pages` branch,
  so a change to the page is copied there by hand and pushes to `main` never rebuild the site.

## Test saves pack format and CLI

`launcher/testsaves.h` / `testsaves.cpp` reads an extracted `test-saves\` directory beside the launcher (containing
`test-saves.json`), or else the newest `openstrand-test-saves-*.zip` beside it, without extracting.

- **Schema 1 (`test-saves.json`):**
  `{"schema":1,"version":"...","sets":[{"id","title","description","episode","play_time","source","files":[{"path","sha256","size"}]}]}`
  with one folder per set; the first file of a set is written last so **Continue** loads it. Pack creation is documented
  in [release.md](release.md#test-saves-pack).
- **Whole-pack refusal rules:** refused before modifying anything if the schema mismatches, any file fails size or
  SHA-256 verification, an unlisted file exists in the pack, a listed path does not match lowercase
  `<set id>/<autosaveN|manualsaveN|quicksaveN>/checkpoint.dat`, any file fails checkpoint parsing, or any zip entry is
  compressed (entries must be stored uncompressed). Refuses linked save folders and active game/lobby sessions; backs
  up prior co-op saves to `backups\before-test-save-<time>`; re-signs checkpoints for the active Steam account; leaves
  ordinary Steam saves untouched and keeps the co-op profile/settings.
- **Damaged checkpoints:** until 2026-11-24 the re-sign (`saves.cpp` and `tools/make_test_saves.py`) encrypted a
  block's last `n % 8` bytes with the first half of the key, which is wrong after an odd number of 8-byte words. A
  checkpoint re-signed to an id of another length kept up to 7 wrong bytes at its end, and the game refuses it ("Save
  data is corrupted, and cannot be loaded."). The 0.1.0-alpha.1 pack shipped 36 of the 63 `complete-100` checkpoints
  damaged that way. `testsaves_repairs.inc` (made by `tools/pack_repairs.py` from the released pack and the same
  sources rebuilt) lists each one: the SHA-256 of the damaged and the rebuilt file (both signed for the placeholder
  account) and the XOR of the bytes that differ. The launcher re-signs a checkpoint for the placeholder account and
  changes it only when its SHA-256 is a listed damaged one and the repaired file, re-signed the same way, has the
  listed rebuilt SHA-256. A whole file, or any file not in the list, is never changed. Where:
  - At each start, while no `ds.exe` runs: every checkpoint folder of every co-op account (linked files and folders
    skipped). Each damaged file is first copied to `backups\before-save-repair-<time>\<account>\<folder>\`, then
    replaced (temporary file and rename); the diagnostic log gets one `save repair:` line per file and the player one
    message.
  - When a set is used: a listed checkpoint from an older pack is installed repaired.
- **Headless CLI:**

```powershell
.\openstrand.exe --list-test-saves            # "id<TAB>title" per set
.\openstrand.exe --use-test-save ID           # install without UI or prompt
.\openstrand.exe --test-saves-pack PATH ...   # use a pack zip or folder elsewhere
```

Exit codes: `0` done, `1` failed (unknown ID, no Steam account, unwritable save folder), `3` pack missing or damaged,
`4` game running.

## Playthroughs

Status: In development. `launcher/playthroughs.h` and `playthroughs.cpp` hold the portable, game-free core; the Play page and
the Playthroughs window use it ([below](#playthroughs-on-the-play-page)). Each story a player plays has its own set of save folders. One playthrough is active: its checkpoint
folders are the ones the game sees under `redirect-data`. The others are stored beside it.

### Layout on disk

```text
<data>\redirect-data\local\...\DeathStrandingDC\<account>\<checkpoint folder>   the active playthrough
<data>\playthroughs\index.json                    the list, the active id (format 1)
<data>\playthroughs\journal.json                  present only while a change is under way
<data>\playthroughs\<id>\saves\<account>\...      a stored playthrough
<data>\playthroughs\<id>\history\<time>\          replaced sets: entry.json and <account>\<checkpoint folder>
<data>\playthroughs\<id>\staging\                 a new save before it moves into place
<data>\playthroughs\trash\<id>-<time>\            a deleted playthrough
<data>\playthroughs\kept\                         originals left after a copy replaced a locked move
```

- Ids are `p-` and 12 lowercase hex digits, made by the launcher, never from a name. Names are display text only.
- Only checkpoint folders (`autosaveN`, `manualsaveN`, `quicksaveN`) of numeric account folders move. Profiles, other
  files and other accounts' folders stay where they are.
- `index.json` keeps fields it does not know. A file that is damaged, names an unsafe id, or has a newer `format`
  than this version leaves everything in place: `Store::error()` is set and every change is refused. A missing index
  next to playthrough folders or a journal is refused the same way.
- First run: the saves that are there become "My co-op story". Nothing moves; only `index.json` is written.

### Journal and recovery

A change that moves folders (switch, take a host save, undo, delete) writes `journal.json` first: the list of
renames, the number done, the new active id and the index fields to set. After every rename the count is rewritten.
Starting the launcher (`Store::open`) finishes an interrupted journal, or undoes it when it cannot be finished, and
never deletes a save. A journal that is damaged, names a path outside `redirect-data` or `playthroughs`, or is found
while the game runs leaves everything as it is and refuses changes.

- A rename is never done over an existing path. When a folder cannot be renamed (a scanner holds a file), it is copied
  beside its target, compared byte for byte, renamed into place, and the original moves to `kept\`.
- A failed change rolls back every rename it did. When even that fails, changes stay refused until the next start.
- Linked folders are refused: a link (junction, symbolic link) or a hard-linked checkpoint file anywhere from the data
  folder down to a save set stops the change.
- The game running refuses a switch, a take into the active playthrough and an undo of it.

### Playthroughs on the Play page

Status: In development. `launcher/playflow.h` and `playflow.cpp` (portable; `playflow_test.cpp`, `make -C launcher
playflow-test`, 10 `PLAYFLOW_*` and `STORYCLIENT_INTERVAL` mutants) hold the rules; `main.cpp` carries them out.

- **Opening.** `Store::open()` runs right after the data folder is known, before any save is read or changed: it
  finishes or rolls back a change that a crash of the launcher interrupted (see above). The game never starts while
  `Store::error()` is set, the store is not loaded, or a switch failed (`startBlocker`); every start path (solo, host,
  join, a lobby start, the headless group options) checks it. Saves changed outside the store (a test save, a copy of
  the Steam saves, the host's save in the legacy lobby) and the end of a game call `refresh(active)`; the launcher
  watches `ds.exe` every two seconds.
- **Host a game.** `launcher.ini` keys `legacy_lobby` (`0` group server, `1` the legacy two-player lobby) and
  `host_story` (`own` or `shared`). The group server is the default for everyone: only `legacy_lobby=1` (chosen with the
  legacy radio on Play or the check box in Settings) gives the lobby. The earlier check box key `group` is not read,
  because every earlier launcher wrote `group=0`. A launcher.ini that has `group=0` and no `legacy_lobby` gets one quiet
  line on Play once (`hostNotice`); the settings are written at once, which puts `legacy_lobby` in and ends it.
  `--group-host` forces the group server.
- **Joining.** After the server's rules screen (`agreeToServer`), `joinStory` reads the policy's `story_save` and
  `story_start` (`rulesOf`). With `story_save` off nothing is looked at and the active playthrough carries on. Otherwise
  `storysave::describe` reads the host's save, and `planJoin` combines the rule with the player's own choice (the
  playthrough's `start`; `story_start` other than `players` is the host's rule and wins, `effectiveStart`) through
  `playthroughs::decide`. The server's playthrough is found by `Kind::Shared` and the server's own id (`Policy::server`,
  letters and digits, 4 to 32) and made on the first take. It is named after the server's own name (`Policy::name`,
  cleaned: control characters, markup and more than 40 bytes out) and carries the short id only when that is empty or
  already used; the name is display only and the folder id stays the random one.
  - **A server's id is whatever it says.** The playthrough keeps a hash of the invite's group key (`group_hash` in its
    `extra`, `groupHash`). When a server names a playthrough the player has but the hash differs, `findShared` reports a
    mismatch and `askSpoof` asks (default **Start a new one**; Esc does not start the game); `enactJoin` refuses to use
    or take into the old one until the player has answered. A new invite from the same host gets its own playthrough.
    A playthrough with no hash kept (made before) takes the hash of the invite it is joined with.
  - `Mine`: nothing is taken. The server's playthrough becomes active when it has been taken into before; with `start`
    `mine` or without an offer the active playthrough carries on.
  - `Take`: `enactJoin` downloads the save first (`downloadStory`: a progress window with the percent and **Cancel**;
    the part received is kept in `playthroughs\host-save-<hash>.part` and resumed), then makes and activates the
    playthrough and calls `takeHostSave`. A failed or cancelled download changes nothing; a failed switch is put back.
  - `Ask` and `Warn`: a window shows both saves (title, place, play time, date) with **Use my own save**, **Use the
    host's save** and **Cancel**. Cancel and every failure leave the game not started.
- **Sharing.** With **Shared story** the host's launcher runs `publishRound` on a worker thread: policy, `describe`, the
  `storysave::Publisher` (two looks that agree; at most once in two minutes while the game runs; at once after it
  exits) and `put` with the owner key. Every two seconds until the first result (three minutes at most), every 15 s
  while the game runs, then up to eight tries after the exit. The result is one line on **Play**: uploaded, the server
  already has it, no save yet, the rule `story_save` is off (checked again every minute), or failed (retried after two
  minutes, quietly). No dialog is ever shown.
- **Window.** **Change...** opens the Playthroughs popup (`playthroughsView`): list, details, **Use this playthrough**,
  **New playthrough**, **Rename**, **Remove (to the trash)**, **Undo last host save**, the history count and the start
  choice of a shared playthrough. Every control has a tooltip from `options_text`. It reads the store's state on opening and
  once a second, and again before every action: a running game, `Store::error()` or a changed `index.json` shows why
  and turns the buttons off, and the action does nothing.
- **Preview.** A test copy (`--dev-direct`) takes `--ui-preview` `host-shared`, `host-own`, `host-legacy`, `settings`,
  `playthroughs`, `playthroughs-shared`, `ask`, `warn` and `blocked`.
- Not covered by tests: the windows (checked by pictures only), a real second Steam account, a real network.

### Taking the host's save

`takeHostSave` makes the host's checkpoint the only save of that account in the playthrough, re-signed for the
account. The replaced checkpoint folders go to `history\<time>\`; the new file is written to `staging\` first.
The same file taken again, and not played on since, changes nothing. `undo` puts back the set the last take replaced
and keeps the set it replaces in history.

### Limits

- History keeps 10 entries per playthrough. Pruning removes only an entry that was a copy of a host save nobody
  played on (its checksum is the one stored when it was taken); a player's own set is never pruned.
- Host saves over 16 MB, profiles and files that are not checkpoints are refused.
- "Further ahead" is the play time at the end of the save title (`H:MM:SS`); a save without it cannot be compared and
  the player is asked.
- Not covered by tests: real Windows file locks and real Steam accounts. The tests use a file system that fails at every
  operation and a refused rename.

## Game-free tests and mutants

What each suite checks, and every mutant with what it breaks: [Launcher
suites](../contributing/testing.md#launcher-launcher).

```sh
make -C launcher test   # all portable, socket, fuzz and mutant suites
make all                # mod, both proxies, launcher and Windows fixtures
```

- **Unit, fuzz and socket suites:** `core_test.cpp` (config round trip, group/strand/keys/notice-token/owner/test-mode/
  quick-chat/colour/new-group-features checks against `mod::parseConfig`), `install_test.cpp`, `saves_test.cpp`
  (`saves_vectors.h`), `testsaves_test.cpp` + `test_testsaves.py`, `playthroughs_test.cpp` (`make -C launcher playthroughs-test`, 30 `PT_*` mutants), `playflow_test.cpp` (`make -C launcher playflow-test`: host settings and migration, the join plans against the real store, the words, sharing and the download's cancel against the server's own code; 15 mutants), `challenges_test.cpp` (3 mutants), `invite-test`
  (20,000 fuzz rounds), `discover-test` (10,000 fuzz rounds), `test_group.py` (real `openstrand-server` + `coop-swarm` with
  `identity=none`), `test_identity.py` (real `openstrand-server` with `identity=keys`), `test_owner.py`,
  `test_collections.py` (mutant `LAUNCHER_COLLECTION_UNCHECKED`), `voice-test` (see [voice.md](voice.md)).
- **Mutants (`test_mutants.py` and suite targets):** config role, lobby secret, backup links, running-game guard,
  output links, missing-config exit, ticket target/expiry/network, nested release/lab save roots, invite CRC/prefix,
  discovery nonce/game/subnet broadcast; `TESTSAVES_*` (7 mutants); `GROUP_*` (`PEER`, `PEERS`, `NO_RELAY`, `KEY`,
  `ID`, `ROUTE`, `INVITE_KIND`, `SAME_PC`, `POLICY`, `TICKET`, `RELAY_TOKEN`, `NOTICE_TOKEN`, `BUILD_RECEIVED`,
  `BUILD_SETTING`, `OFFER_STRAND`, `TEST_OWN`, `QUICK_CHAT_ALWAYS`, `NO_QUICK_CHAT`, `FEATURES_ALWAYS`, and 8
  `GROUP_NO_*` per-key mutants); `DIAG_GROUP_KEY`, `DIAG_TICKET`, `DIAG_NOTICE_TOKEN`; `STRAND_*` (12 mutants
  including `STRAND_VOICE`, `STRAND_TEST_MODE`, `STRAND_SIGN`, `STRAND_NO_PASSES`, `STRAND_NOTICE_FATAL`); `KEYS_KEEP`;
  `OWNER_*` (7 mutants). Every mutant must hit an assertion in the unchanged oracle.
- **Native Windows game-free fixtures (no game started):**

```powershell
.\launcher\build\net-fixture.exe
.\launcher\build\discover-win-test.exe
python .\redirect\test_passthrough_windows.py --work-dir "<disposable fixture folder>" --fixture .\redirect\build\proxy_fixture.exe --proxy .\redirect\build\avrt.dll --mutant .\redirect\build\mutant-missing-config-closes.dll
```

  `net-fixture.exe` tests two loopback launchers (wrong-secret refusal, `DSS1` save handoff, Ready/Start, matching
  configs, group route TCP probe); `discover-win-test.exe` tests Windows adapter/socket discovery;
  `test_passthrough_windows.py` tests `avrt.dll` pass-through vs `mutant-missing-config-closes.dll` (exit 125).

## Live check procedure

No build or test target starts the game. Use disposable copies with isolated environments, enforced networking, fresh
probes and before/after real-save hashes.

One-copy check against the stand-in partner:

```powershell
.\mod\build\coop-partner.exe --slot 1 --peer-slot 0 --role client --session 123 --follow
.\launcher\build\openstrand.exe --dev-direct --game-dir "<test copy>" --data-dir "<instance>" --port 49000 --dev-start --dev-peer 127.0.0.1 --dev-session 123
```

- `--dev-direct` is the only path that calls `CreateProcess` directly (still hashes `ds.exe`, requires matching mod,
  forces `COOP_NETWORK_POLICY=enforce`, sets peer allowlist/role/ports/session, performs no Steam emulation). `--data-dir` and `--dev-start` imply `--dev-direct`.
- Additional flags: `--dev-client` (client role), `--dev-take-save FILE` (installs `FILE` as a lobby save transfer),
  `--prepare-only` (writes/validates config and exits without starting the game).
- **Expected signals:** proxy `READY` and `MOD_STARTED`, then mod `POSE available` after continuing a save, and
  `handshake:true` / `connected:true`. Cold game load takes ~60 s; allow 90 s for presence. No test command files are
  armed automatically; see [testing.md](../contributing/testing.md#live-test-commands-per-process-stamp-guarded) for
  stamp-guarded commands.
- **Failure criteria:** error dialog, exit `125` on lab path, missing `READY`/`MOD_STARTED`, unavailable pose after
  loading, refused handshake, config mismatch, or any change to real save hashes.
- Verify two-copy lobby flows with two `--dev-direct` launchers, and verify the player Steam launch path separately
  after `test_passthrough_windows.py` passes.

## Remaining standard work

Group play sits outside the two-player lobby flow of `STANDARD.md` (no lobby, roster, ready state or discovery row).
Router port mapping for a group server host is described in [features/port-mapping.md](features/port-mapping.md).
Not yet implemented in the launcher: Steam friend/lobby SDK integration, automated firewall
rule creation, controller and Steam Deck navigation, save metadata/slot management, recent-host
rename/pin/forget, automatic lobby return after game exit, in-game discovery replies (the lobby port is released before
the mod binds it, so hosts are discoverable in the pre-game lobby only), and NAT traversal (internet play uses LAN,
VPN or a rented server; hostnames resolve via Windows IPv4 DNS).
