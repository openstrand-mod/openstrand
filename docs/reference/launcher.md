# Launcher

The implementation, protocols, generated configurations, CLI flags and test suites for the Windows launcher
(`launcher/`, built as `openstrand.exe`). For contributors and developers. For player instructions, see
[docs/players/launcher.md](../players/launcher.md), [docs/players/test-saves.md](../players/test-saves.md) and
[docs/players/voice.md](../players/voice.md). For proximity voice internals, see [voice.md](voice.md). For verification
records, see [docs/verification/launcher-proxy.md](../verification/launcher-proxy.md#launcher).

- [Overview and standard alignment](#overview-and-standard-alignment)
- [Generated config and solo play](#generated-config-and-solo-play)
- [Group play on an OpenStrand server](#group-play-on-an-openstrand-server)
- [Challenges tab](#challenges-tab)
- [Jobs tab](#jobs-tab)
- [Diagnostics and session logs](#diagnostics-and-session-logs)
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

- **A1:** tabs **Play**, **Saves**, **Challenges** (the one game-specific tab), **Jobs**, **Settings**, **Group settings**, **About** (shown as **Play**, **Saves**, **Settings** and **More**).
- **A2 / A3:** **Host**, **Join**, **Public servers** and **Solo** with one primary action.
- **B1/B2:** CRC-checked group invites. The standard's lobby, discovery, readiness and start handshake are not used.
- **E1, F1, G3:** settings saved on change, isolated co-op saves and backups, per-user protocol URI registration.

The UI uses standard Win32 controls with keyboard focus and resizes to 1280x720. **Enter** confirms the focused
action, **Esc** returns to **Play** and **F1** opens the guide **Playing with friends, step by step** (`launcher/firstguide.h`).

## Generated config and solo play

The two-player lobby was retired on 2026-12-07. There is no lobby, no LAN or Tailscale discovery, no `DS-` invite and
no save transfer. Group play on an OpenStrand server is the way to play with others; a pasted old `DS-` invite, a bare
address or empty text gives "paste a group invite (DSG-)".

- **Player name:** 1–32 bytes of [player text](formats.md#player-text) without `"` and `\` (`mod/config.cpp` takes no escapes).
- **Play solo (`launcher/core.cpp` `config`):** writes a `mod.json` with `slot` (`0`), `nickname`, `provider: "game"`,
  `session` (the session number), `required: true`, `logging: true`, `game_thread`, `puppet_probe`, `help_page` and
  `discovery_sha256` (the pinned executable's SHA-256). With a chosen challenge: `route`. It writes no `peer`, `server`
  or `online_server`, and the proxy's `COOP_NETWORK_PEERS` is `127.0.0.1`.
- **Never written:** the retired keys listed under [Retired keys](configuration.md#retired-keys) (accepted and ignored by
  the mod). The launcher has no test mode setting (removed 2026-12-04): an old `test_mode` line in `launcher.ini` is ignored.
- **Old `launcher.ini` keys:** the keys of the lobby (`lan`, `tailscale`, `privacy`, `world`) are ignored and left in the
  file. `legacy_lobby=1` lands on group **Host a game**.

## Group play on an OpenStrand server

In group play there is no lobby. One player hosts `openstrand-server.exe` (or players join a rented Linux
server) and every game connects to that server alone.

### Hosting and joining flow

- **Host:** **Play** → **Host a game** (a group server; **More to play**, `host_world`, turns the server's rule `open_play` on, and off again only if this launcher turned it on; `host_story` is `own` or `shared`; `shared` in a launcher that was never started, `own` when a used launcher has no value) and **Settings** → **Rules of a new group world** (`group_policy`:
  `friends`, `solo` or `public`; see [server-rules.md](../hosting/server-rules.md)).
  1. Generates `group_secret` once (random nonzero 32-bit integer in `launcher.ini`; delete the line to rotate).
  2. Starts `openstrand-server.exe` before writing `mod.json`: `--port P --bind 0.0.0.0 --prefix wKEY --data world\world.json
     --idle-exit 21600 --policy RULES --relay-port P --relay-key wKEY --owner HOSTKEY [--host-account ACCOUNT]`, where
     `ACCOUNT` is the account the host's game signs in as on a server without player keys (its Steam id, or `pN` for an
     Epic copy; left out when the launcher cannot tell it) and `P` is the host port + 100
     (`49100` by default; TCP and UDP). `--policy` sets rules for a new world only; existing worlds retain their saved
     policy (the owner changes it with `openstrand-server policy` while the server is stopped). An already-running server stays
     running and the duplicate start exits. The server exits after 6 hours idle. Windows Firewall must allow
     `openstrand-server.exe` on `P` TCP and UDP (the launcher does not check or modify server firewall rules).
  3. On a keyed server (`identity=keys`), waits up to 10 s for the server to answer and requests a sign-in ticket and
     relay token before writing `mod.json`. With shared story, sends the host's newest save to the server before the
     game starts, so that a player joining for the first time takes it. It also tells the server whether the host plays the shared
     story or each player their own (`shared_story`, below the owner operations in the server API), so that a first-time joiner
     can join the group's playthrough when the host has no save there yet (a New Game together: the joiner's new shared playthrough
     starts empty, the host's first save is the same story, and the joiner continues their own save afterwards). With "Each our own
     story", or a start rule of "my own always", the joiner keeps their own story.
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

- **`DSG-` invite:** uses the CRC-checked Crockford base32 v1 payload of the kit, encoding `group_secret`, server port
  `P` (`1024`–`65535`; an older launcher accepts only `49100`–`49114`) and LAN/Tailscale routes. Older launchers without `DSG` support treat it as a hostname and fail
  without joining. Whoever has the invite can join: it is the only secret, and it travels unencrypted.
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
| `free_build`, `powers`, `test_mode` | Per the server's rules (`test_mode` never from the launcher's own settings) |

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
  reads the player's `offer_old` choice with the same token every 5 s and uploads the structures in their save one at a
  time, only while that choice is yes. Older servers without this endpoint give no token: these keys are omitted and
  the game still launches.
- **`build_received`:** on by default, per player. Off writes `"build_received": false` and omits `build_social`.
- **Hand-over and the former umbrella (`group_features.cpp`):** `new_group_features` was dissolved on 2026-12-04. `group_handover` and `handover_key` (`72`, or the key chosen in Group settings that the mod accepts) are written in every group session with a notice token and other players drawn; the case ledger's give runs in that path. `group_load` is on by default. `group_materials` and `group_signs` are on by default; `group_signals`, `group_shout`, `group_rescue` and `lost_cargo_notices` are off by default and have a box each under **New — please test** on Group settings. The mod refuses shouts without signals, so a shout box alone writes nothing. A `new_group_features=1` in an older `launcher.ini` is read once (those four boxes start ticked unless their own key is there) and never written again. **H** is both the hand-over key and the carry key: with `group_carry` and `group_handover` on and the same key, the mod gives each press to carrying while a carry goes on or a player near is down or caught, and to the hand-over otherwise. Shared lockers need no mod key.
- **`share_story_cases`:** always on in group play (owner, 2026-12-04): the launcher has no switch for it, ignores the key in an older `launcher.ini` and writes `"share_story_cases":true` with the server's notice token. A hand-written `mod.json` can still set it to `false`.
- **`quick_chat`:** `quick_chat=1` in `launcher.ini` (off by default), set by **Group settings** → **Quick chat wheel**. Written
  beside `chat`, so only with a notice token; never in a solo config.
- **`test_mode`:** in group play, written as `"test_mode":{}` solely from the server policy (`strand::usePolicy`). The launcher has no checkbox (removed 2026-12-04) and writes it for no solo game.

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
all** / **Remove all** with `stay` vs `go` explanation and non-ban notice, **Ban, or lift it**), **Reports** (`owner/reports`; **Ban**, **Hide this job** (`job-remove`), **Dealt
with**; empty with a note on a server from before v0.7.0), **Waiting / held** queue (**Accept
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
  them only if its server is already running. `--group-host --prepare-only --dev-host-server` starts the group's server
  as for a game (a test then starts the games itself) and, with shared story, sends the host's save to it first. A
  headless `--group-join` makes the same story join as the window's (the host's save into a new shared playthrough the
  first time, then the player's own) before it writes `mod.json`. `--group-undo` first takes back the last save that
  another player's save replaced, as **Undo last host save** does. `--group-catch-up yes|no` answers the question whether
  to go on from the group's story save; a headless start without it stays on its own save. `--group-away yes|no` answers the
  question whether to play on alone when the group's server does not answer; without it such a start fails as before.

### Group play limits

- Draws at most 15 nearby other players per game; server holds at most 1,024 players (`world/README.md`).
- Launcher does not show a live group roster, has no Leave button (close the game), does not check the host's firewall
  for `openstrand-server.exe`, does not auto-refresh **Server owner**, and kicks a player (without a ban) only via the server API or SSH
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
and digest. It copies paste strings and sends like/unlike requests. The paste field also takes a [job link](formats.md#a-link-to-a-job), which opens **Play online** with that job. Queuing checks the job's modes and the server's
`job_actions`, `job_saves`, `job_fallback` and `hostile` rules. `job_board=off` hides results and ranks; the list
remains available.

`launcher.ini` stores `queued_job`, `queued_job_server`, `queued_job_mode` and, for a hostile race, `queued_job_damage`: the
server's `hostile_damage` at the moment the player queued it (the mode's name in the tab says it, and the tab shows the server's
own words for the rule). At launch `jobs::configKeys` checks the server identity and current rules again, then writes the job
and mode to the mod config. A queued hostile job sets `hostile` and `hostile_damage` for that launch; a launch where the
server's level is no longer the queued one refuses and asks the player to queue it again. Playing a queued job requests a run-only token unless publishing is separately
enabled; it does not enable Strandbox publishing.

`jobs::launched` clears the queue only after a successful group launch. Failed and solo launches keep
it. The mod loads `job` once at startup; loading it does not start a run. Live evidence:
[Launcher verification](../verification/launcher-proxy.md#jobs-tab).

## Challenges tab

`challenges.h` / `challenges.cpp` (paired with `mod/route.cpp`) implements the **Challenges** tab
([route-challenges.md](features/route-challenges.md)): manages locally recorded routes (**K** in game) and rule edits
(corridor width, start/finish zones, grace, time limit in minutes, minimum cases, no vehicles), **Copy string**, **Run
it next game**, **Publish on the group server**, `DSR1-` paste inspection, the last-used group server's challenge list
and best times, and submission of finished runs. Selected challenges persist as `challenge=` in `launcher.ini` and write
`route` into every generated `mod.json`.

## Diagnostics and session logs

- **Diagnostics zip (`--diagnostics-zip` / About → Send diagnostics):** runs embedded Windows PowerShell exporter
  (`dist/diag.ps1`, `dist/diag-rules.json`; see [installer.md](installer.md#diagnostics-exporter)) hidden, collecting
  both log layouts (capped at 60 MiB of input by default), masked settings, text report,
  hardware/OS/WER/Defender/overlay info, network checks, hashed mod-file listing and `manifest.json` onto the Desktop;
  when that takes no file, into Downloads, then `diagnostics` in the co-op data folder. A failure shows the exporter's
  own step and reason and names the text report to send instead. The launcher's session log records the result, the
  time taken, the folders that refused the zip and whether the launcher ran as administrator.
  Nothing is uploaded. Developers inspect zips with [`tools/diag_report.py`](release.md#diagnostics-reader).
  The zip includes the game's own crash report, `error.txt` beside `ds.exe`, masked like the logs.
- **Crash notice:** after the game exited, the **Play** page shows a notice with **Send diagnostics** (the same export
  as above) and **Dismiss**. It appears when the launcher starts, when **Play** is shown and when the game starts or
  ends, once for each crash. A crash is the newest non-empty record of the game or the proxy that is not a test file
  and is not older than 7 days: a `.crash` marker or `.dmp` named `<time>_game_p<pid>` or `<time>_proxy_p<pid>` in
  `%LOCALAPPDATA%\OpenStrand\logs\`, a `crash-*.dmp` in `redirect-data\`, or `error.txt` beside `ds.exe`. The launcher's
  and the server's own crashes do not count. **Send diagnostics** (once the zip is saved) and **Dismiss** store the
  crash's file time as `crash_seen_ms` in `launcher.ini`; only a newer crash shows the notice again. No notice shows
  while the game runs. The rules are in `crashcard.h` / `crashcard.cpp` (portable); `main.cpp` draws the notice.
- **What became of pressing Play** (`startwatch.h`). The launcher used to say that Steam had been asked and then nothing more, whatever happened. It now looks every two seconds for the game's process and for a log of the mod
  that is no older than the start, and says when something is wrong: the store has not started the game after 50 s (it updates, or waits for an answer); the game did not start in four minutes; it started more than two
  minutes later, when the start is no longer good and it runs as the ordinary game; it has run for 45 s without OpenStrand in it. A game that cannot reach its server is told by the game itself ([link-state.txt](features/link-stats.md#the-link-state-file-and-the-checklist)). Each change is a line
  `start: ...` in the launcher's log.
- **Text diagnostics (`--diagnostics`, headless):** writes `diagnostics-<time>.txt` (capped at 256 KiB) in the co-op
  data folder with launcher version, game folder/build status, installed files, mod config, data folder listing, and
  tails of recent mod/proxy/crash logs. Redacts session codes, invites, group keys (in invites, URLs and `relay_key`),
  sign-in tickets and `strand_token`; truncates non-loopback IPv4 addresses to two octets; replaces the Windows user
  name with `<user>`. Reads nothing outside the co-op data folder (never a save).
- **Session logs:** UTF-8 chained logs in `%LOCALAPPDATA%\OpenStrand\logs\` alongside game, proxy and Windows
  server logs ([common/README.md](../../common/README.md)). `[launcher] max_log_mb` in `launcher.ini` accepts `5`–`2000`
  (default `200`). Unhandled exceptions write a `.crash` marker and minidump.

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
  `redirect-data\{local,roaming,documents,savedgames,profile}` to `backups\` while the game is closed,
  rejecting symbolic links, Windows reparse points and hard-linked save files. The copy goes to `backups\<time>.partial`,
  gets the marker `openstrand-backup.json` (product, name, sequence number, time) and is renamed to `backups\<time>`
  (`launcher/backups.h`). The newest 5 marked backups stay, ordered by the marker's sequence number (one more than the
  highest in the folder), never by the clock; an unfinished `.partial` of an earlier run goes. No other folder is
  removed: not one without the marker, a link, or a file; the folders that hold saves moved aside are never touched. Game and data paths
  may hold any Unicode name: the ticket and the environment carry them as UTF-8, `launcher.ini` is written and read as UTF-8, and the group
  server is started in `world\` and given `world.json` by name ([proxy.md](proxy.md#unicode-folders)).
- **Protocol handler and join page:** `openstrand.exe --register-protocol` writes `HKCU` only, quoting the
  launcher path and URI separately. Web invites point to
  `https://openstrand-mod.github.io/openstrand/join/#DSG-...` (pasting the URL or code into the launcher works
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
  compressed (entries must be stored uncompressed). Refuses linked save folders and an active game; backs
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

### The save for Play online

`launcher/onlinesave.h` and `onlinesave.cpp` (portable; `make -C launcher onlinesave-test`, 6 `ONLINESAVE_*` mutants). `launcher.ini` keys `online_save` (`ready` or
`own`; empty until the first start: `own` for whoever has a co-op story, else `ready`) and `play_as` (`matches`, `deliver`, `people`, `build`; the game's `play_as`).

- **Ready-made.** One checkpoint, the asset `TheFile` of the release it names ([release.md](release.md#the-save-for-play-online)), taken only when its size and SHA-256 are the ones in the
  source. A copy beside the launcher or in `<data>\online-save` is used first. `make` installs it with `takeHostSave` into a playthrough with the field `online_ready`.
- **Borrowed.** `borrow` notes the playthrough that was active (`online_before`). `giveBack` makes that one active again when the game ends, when the launcher opens, and before
  any other start. A ready-made playthrough the player chose himself under **Change...** is not borrowed and stays.
- **On the server.** The start says no to the older strand (`offer_old`), since what stands in that save is nobody's there, and sends no host save's id (`joiner_generation`).

### Playthroughs on the Play page

Status: In development. `launcher/playflow.h` and `playflow.cpp` (portable; `playflow_test.cpp`, `make -C launcher
playflow-test`, 10 `PLAYFLOW_*` and `STORYCLIENT_INTERVAL` mutants) hold the rules; `main.cpp` carries them out.

- **Opening.** `Store::open()` runs right after the data folder is known, before any save is read or changed: it
  finishes or rolls back a change that a crash of the launcher interrupted (see above). The game never starts while
  `Store::error()` is set, the store is not loaded, or a switch failed (`startBlocker`); every start path (solo, host,
  join, the headless group options) checks it. Saves changed outside the store (a test save, or a copy of
  the Steam saves) and the end of a game call `refresh(active)`; the launcher
  watches `ds.exe` every two seconds.
- **Host a game.** `launcher.ini` key `host_story` (`own` or `shared`). Host a game always runs a group server. The
  earlier check box key `group` is not read, and the key `legacy_lobby` of the retired lobby is ignored (`legacy_lobby=1`
  lands on group Host). `--group-host` forces the group server.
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
- **Preview.** A test copy (`--dev-direct`) takes `--ui-preview` `host-shared`, `host-own`, `settings`,
  `playthroughs`, `playthroughs-shared`, `ask`, `warn`, `catch-up`, `catch-up-moved`, `away` and `blocked`. `--ui-preview crash` shows the crash notice on Play.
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
  (`saves_vectors.h`), `testsaves_test.cpp` + `test_testsaves.py`, `playthroughs_test.cpp` (`make -C launcher playthroughs-test`, 31 `PT_*` mutants), `playflow_test.cpp` (`make -C launcher playflow-test`: host settings and migration, the join plans against the real store, the words, sharing and the download's cancel against the server's own code; 15 mutants), `settings_test.cpp` (`make -C launcher settings-test`: the launcher.ini save (including `crash_seen_ms`), the diagnostics header and exporter command, the swallowed-failure log line; 7 mutants), `crashcard_test.cpp` (`make -C launcher crashcard-test`: which files are evidence of a game crash, the newest one, once per crash, the local time in the sentence, and the folder scan; 9 `CRASHCARD_*` mutants), `challenges_test.cpp` (3 mutants), `invite-test`
  (20,000 fuzz rounds), `test_group.py` (real `openstrand-server` + `coop-swarm` with
  `identity=none`), `test_identity.py` (real `openstrand-server` with `identity=keys`), `test_owner.py`,
  `test_collections.py` (mutant `LAUNCHER_COLLECTION_UNCHECKED`), `voice-test` (see [voice.md](voice.md)).
- **Mutants (`test_mutants.py` and suite targets):** config role, backup links, running-game guard,
  output links, missing-config exit, ticket target/expiry/network, nested release/lab save roots, invite CRC/prefix;
  `TESTSAVES_*` (7 mutants); `GROUP_*` (`PEER`, `PEERS`, `NO_RELAY`, `KEY`,
  `ID`, `ROUTE`, `INVITE_KIND`, `SAME_PC`, `POLICY`, `TICKET`, `RELAY_TOKEN`, `NOTICE_TOKEN`, `BUILD_RECEIVED`,
  `BUILD_SETTING`, `OFFER_STRAND`, `TEST_OWN`, `QUICK_CHAT_ALWAYS`, `NO_QUICK_CHAT`, `FEATURES_ALWAYS`, and 8
  `GROUP_NO_*` per-key mutants); `DIAG_GROUP_KEY`, `DIAG_TICKET`, `DIAG_NOTICE_TOKEN`; `STRAND_*` (12 mutants
  including `STRAND_VOICE`, `STRAND_TEST_MODE`, `STRAND_SIGN`, `STRAND_NO_PASSES`, `STRAND_NOTICE_FATAL`); `KEYS_KEEP`;
  `OWNER_*` (7 mutants). Every mutant must hit an assertion in the unchanged oracle.
- **Native Windows game-free fixtures (no game started):**

```powershell
.\launcher\build\net-fixture.exe
python .\redirect\test_passthrough_windows.py --work-dir "<disposable fixture folder>" --fixture .\redirect\build\proxy_fixture.exe --proxy .\redirect\build\avrt.dll --mutant .\redirect\build\mutant-missing-config-closes.dll
```

  `net-fixture.exe` tests the group route TCP probe on loopback;
  `test_passthrough_windows.py` tests `avrt.dll` pass-through vs `mutant-missing-config-closes.dll` (exit 125).

## Live check procedure

No build or test target starts the game. Use disposable copies with isolated environments, enforced networking, fresh
probes and before/after real-save hashes.

One-copy check (solo; `--dev-start` without a group flag starts solo):

```powershell
.\launcher\build\openstrand.exe --dev-direct --game-dir "<test copy>" --data-dir "<instance>" --port 49000 --dev-start --dev-session 123
```

- `--dev-direct` is the only path that calls `CreateProcess` directly (still hashes `ds.exe`, requires matching mod,
  forces `COOP_NETWORK_POLICY=enforce`, sets the peer allowlist (`127.0.0.1`) and session, performs no Steam emulation). `--data-dir` and `--dev-start` imply `--dev-direct`.
- Additional flag: `--prepare-only` (writes/validates config and exits without starting the game).
- **Expected signals:** proxy `READY` and `MOD_STARTED`, then mod `POSE available` after continuing a save, and
  `handshake:true` / `connected:true`. Cold game load takes ~60 s; allow 90 s for presence. No test command files are
  armed automatically; see [testing.md](../contributing/testing.md#live-test-commands-per-process-stamp-guarded) for
  stamp-guarded commands.
- **Failure criteria:** error dialog, exit `125` on lab path, missing `READY`/`MOD_STARTED`, unavailable pose after
  loading, refused handshake, config mismatch, or any change to real save hashes.
- Verify group flows with `--dev-direct` launchers against a real `openstrand-server`, and verify the player Steam launch path separately
  after `test_passthrough_windows.py` passes.

## Remaining standard work

Group play sits outside the lobby flow of `STANDARD.md` (no lobby, roster, ready state or discovery row; the
two-player lobby was retired on 2026-12-07).
Router port mapping for a group server host is described in [features/port-mapping.md](features/port-mapping.md).
Not yet implemented in the launcher: Steam friend SDK integration, automated firewall
rule creation, controller and Steam Deck navigation, save metadata/slot management, recent-host
rename/pin/forget, and NAT traversal (internet play uses LAN,
VPN or a rented server; hostnames resolve via Windows IPv4 DNS).
