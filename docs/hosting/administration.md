# Server administration and dashboard

How to administer a running or stopped OpenStrand server (`openstrand-server`), use the live web dashboard, configure player
statistics and rankings, and manage logs and crash dumps. For server hosts.

- [Running vs stopped administration](#running-vs-stopped-administration)
- [Owner actions](#owner-actions)
- [Live web dashboard](#live-web-dashboard)
- [Player statistics](#player-statistics)
- [Rankings](#rankings)
- [Logs and session diagnostics](#logs-and-session-diagnostics)

## Running vs stopped administration

Choose the method that matches how the server runs:

| Situation | Method |
|---|---|
| Running on the host PC via the launcher | Launcher **Server owner** window |
| Running on a remote Linux server | `openstrand-server call` over SSH, or `deploy/vps/admin.sh` |
| Stopped server (local or remote) | `openstrand-server` commands on `world.json` |

- **Server owner window:** sends signed `/coop/owner/*` calls with the host's `player.key`.
- **`openstrand-server call`:** `openstrand-server call --key owner.key --port PORT [--prefix SECRET] GET|POST CALL [BODY]`, run on
  the server itself; it calls the server on 127.0.0.1 only.
- **Commands on a stopped world:** `policy`, `player-set`, `offer`, `review`, `withdraw`, `players`, `remove-player`,
  `export`, `import`, `origins`, `forget`.

Never run offline CLI commands on `world.json` while an `openstrand-server` process has the file open: the running server
rewrites `world.json` after every change and will overwrite offline edits.

## Owner actions

With `--owner KEY` set (saved in `world.json`; replaced if started with a different `--owner`), the owner key can run
these actions on a running server under every policy:

- List players and build counts (`GET .../coop/owner/players`) and view or process the review queue
  (`GET`/`POST .../coop/owner/review`).
- Grant or revoke `member` status (`POST .../coop/owner/member`).
- Change the preset or individual policy settings live (`POST .../coop/owner/policy`).
- Kick or ban/unban a player (`POST .../coop/owner/kick`, `POST .../coop/owner/ban`).
- Read what players reported and close it (`GET`/`POST .../coop/owner/reports`), and take a job off the list for good (`POST .../coop/job-remove`).
- Remove all objects and data of a player (`POST .../coop/owner/remove-player`).
- Mint a browser token for the live web dashboard (`POST .../coop/dashboard-token`) or read dashboard JSON directly
  (`GET .../coop/dashboard`).

See [Server rules and policy](server-rules.md) for what each action does and
[Server API and relay reference](../reference/server-api.md#owner-api) for request and response schemas.

## Live web dashboard

Open `http://HOST:PORT/PREFIX/dashboard` in a browser (omit `PREFIX/` when no `--prefix` is set). The server bundles
the HTML and JavaScript directly: it loads no CDN scripts, map tiles, game assets or third-party resources.

The dashboard shows the world read-only, except its job editor, which publishes jobs with the browser token under the `jobs` rule ([jobs.md](../reference/features/jobs.md#the-web-job-editor)). It polls every 3 s, backs off on errors, clears its display when access ends, and keeps the
token in browser memory only (**Disconnect** clears it).

### Access and tokens

Access is controlled by the policy setting `dashboard=owner|players|off` (default `owner` in all presets). Changes to
`dashboard` take effect on the next poll.

- **Owner browser token:** mint one with a signed call using the owner's secret key (never put a token in a URL; the
  public key alone is not a password):

```sh
openstrand-server call --key owner.key --port 8089 --prefix SECRET POST dashboard-token
```

  Paste the returned `token` into the page's password field and choose **Connect**. Scripts can also call
  `GET .../coop/dashboard` directly with a signed owner request.
- **Player access (`dashboard=players`):** registered players can mint a browser token with a signed
  `POST .../coop/dashboard-token` (`openstrand-server call --key player.key ...`), or read `GET .../coop/dashboard` with their
  game's notice token in `X-Coop-Token`. Under `identity=none`, anyone with the group prefix can request a notice token
  for any player; use `identity=keys` when individual access matters.

Browser tokens expire after 30 minutes unused or 15 minutes idle after first use. Minting a new browser token replaces
the player's previous browser token without affecting their game's notice token. Browser tokens are stored in memory
only (restarting the server requires minting a new one) and are revoked immediately on kick or ban.

### What the dashboard displays

- **Online players and map:** relay player names and fresh positions (at most 5 s old). Setting `map=off` hides
  positions from everyone, including the owner; a player's `show_others` and friend list filter which positions they
  see. Players without a reported position still appear in the online list.
- **Coordinate plot per area:** plots players as circles and structures as squares in metres (`X`/`Y` ground, `Z` up,
  no terrain artwork). Hover shows names and coordinates. Areas display as numeric IDs (mapping to named game regions
  is unknown).
- **Structures:** kind, builder display name, area, position, likes and last reported upgrade level (`unknown` if no
  `level` event has been reported). Owners see held and kept objects too; players see only structures eligible to be
  handed to them. Capped at 2000 structures with a truncation notice.
- **Recent events and chat:** up to 200 unexpired world events newest first (MULE downs, camps, gazers, rain, levels,
  orders, replays; filtered by `enemies` and `cargo`), plus up to 200 chat lines when `chat=on`.
- **Group story:** every shared story order with its destination, cases and holders, participants and readiness, the
  finish rule, open early-finish questions with their countdown and votes, and blockers; polled from
  `GET .../coop/story-state` with the same browser token.
- **Health:** TCP connection count and a relay snapshot published every 250 ms (online players, linked players,
  received datagrams, frames, frame bytes and rate drops).

### Security and privacy

- The unauthenticated page and script contain no world data.
- Responses include display fields only: no account keys, Steam IDs, IP addresses, raw uploads, sessions or tokens.
- Text is inserted as plain text (never HTML). Responses set no-cache, no-sniff, no-referrer, no-framing and a
  same-origin Content-Security-Policy, with no CORS headers.
- Dashboard requests pass through per-address connection/rate limits, count as activity for `--idle-exit`, and redact
  token responses from `--trace`. Because traffic is plain HTTP, use a trusted network, VPN or HTTPS reverse proxy.

## Player statistics

The server tracks 16 per-player counters and serves them on `GET .../coop/stats` (shown in the game's **P** server
page). Visibility is controlled by `stats`:

- `stats=everyone` (default in `friends`): returns top-five leaderboards per statistic plus the asking player's line
  and rank.
- `stats=own` (default in `solo` and `public`): returns empty leaderboards and rank `0`, revealing only the asking
  player's own totals.

Change with `openstrand-server policy --data world.json --set stats=own` or `POST .../coop/owner/policy`.

Tracked counters (`world/stats.h`): `orders_taken`, `deliveries`, `units_delivered`, `structures_built`, `level_1`,
`level_2`, `level_3`, `likes_given`, `likes_received`, `road_materials`, `cargo_set_down`, `cargo_taken`,
`mules_downed`, `walked_cm`, `driven_cm` and `played_ms`.

- Totals only grow (removing a structure does not decrement them) and saturate at 10^12. Imported structures and their
  origin likes do not count. Banned players are omitted from leaderboards.
- Travel (`walked_cm`, `driven_cm`) and `played_ms` are recorded from broadcast relay presence under `identity=keys`
  only, for steps within 5 s in the same area (excluding private rooms, teleports, foot/vehicle transitions and speeds
  above 15 m/s on foot or 100 m/s driving). Positions are never stored to disk.
- Stored in `world.json` per player; older world files start at zero. Not exported across linked servers.

## Rankings

The policy setting `rankings=on|off` controls whether the server hosts the game's Director's Cut leaderboards (ranking
orders, races and firing range).

**Off by default in every preset.** With `rankings=on`, a live run crashed the game's gateway JSON reader
(`ds.exe+0x19e6000`). Leave `rankings=off` for normal play and enable it only deliberately for testing
(`--policy-set rankings=on`).

When enabled, each `(mission, difficulty)` board keeps every non-banned player's highest score (earlier submission wins
ties), computes percentile rank (`dr`) and reward tier (`r`), and exposes named top-ten leaderboards on
`GET .../coop/rankings` (names visible only under `stats=everyone`). Removing a player deletes their ranking records.
Exact payloads and limits are in [Server API and relay reference](../reference/server-api.md#rankings).

## Logs and session diagnostics

- **Session logs:** written in UTF-8 to `%LOCALAPPDATA%\OpenStrand\logs\` on Windows, or
  `$XDG_STATE_HOME/OpenStrand/logs` (`~/.local/state/OpenStrand/logs` if unset) on Linux.
  `--max-log-mb N` sets the startup pruning budget (5–2000 MB, default `200`). See [common/README.md](../../common/README.md).
- **Event log (`--log FILE`):** writes server, chat and relay events. Text chat lines are written here so the owner can
  review what was said.
- **Bug marks:** pressing **F2** in a broadcast player's game logs one line to the session log, `--log` and console so
  reports from multiple players align on the mark number:

```text
bugmark 1048577 from 0000000000000001 (Ann) at 1794945178124
```

  Fields: mark number, sender's 16-hex-digit relay ID, display name from `HELLO`, and server UTC time in milliseconds.
- **Call trace (`--trace FILE`):** logs HTTP calls and bodies for debugging. Keep private (bodies can list Steam friend
  IDs). Sign-in tickets, Steam tickets, token responses and header tokens are redacted.
- **Crash dumps (Windows):** unhandled exceptions in `openstrand-server.exe` write a crash marker and a small minidump beside
  the session logs.
