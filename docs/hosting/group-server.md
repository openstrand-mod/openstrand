# Hosting a group server

How to run an OpenStrand server (`coop-world`, to be renamed `openstrand-server`) from the launcher or directly on a
local machine, LAN or VPN. For server hosts.

OpenStrand targets DEATH STRANDING DIRECTOR'S CUT on PC and is not affiliated with its developer or publisher. This
repository contains no game files.

- [How the server works](#how-the-server-works)
- [Hosting from the launcher](#hosting-from-the-launcher)
- [Running `coop-world` directly](#running-coop-world-directly)
- [Relay options](#relay-options)
- [Connecting games by hand](#connecting-games-by-hand)
- [Related documents](#related-documents)

## How the server works

One `coop-world` process runs two parts on the same network interface:

- **Strand server (HTTP, TCP):** replaces the publisher's online service for structures, signs, likes, roads, shared
  lockers, lost and wasted cargo, footpaths, strand contracts, rankings, collections, route challenges and mod sync
  calls.
- **Relay (UDP):** carries real-time presence, animations, gear, cargo visuals, pings, likes, bug marks, visitor
  fights, MULE steering and optional proximity voice chat between players who are near each other.

The server never contacts the publisher's online service and holds none of its keys. Modded games keep the proxy's
network policy on `enforce`, so they connect only to loopback and listed server or partner addresses.

Server traffic (HTTP and UDP) is not encrypted. Run a server on loopback, a LAN, a VPN or a trusted network. For a
publicly reachable Linux server, see [Hosting on a rented Linux server](rented-server.md).

## Hosting from the launcher

The launcher (`deathstranding-coop.exe`) starts and stops `coop-world.exe` for you:

- **Group play (any number of players).** In **Settings**, turn on **Group server**. In **Play**, choose
  **Host a game**, then **Start group server and play**. The launcher starts `coop-world.exe` with the strand server
  and relay on one port (`49100 + slot`, TCP and UDP), `--bind 0.0.0.0`, one shared key for both `--prefix` and
  `--relay-key`, and `--idle-exit` set to six hours. Send the printed group invite (`DSG-...`) to players who join.
- **Two-player lobby with shared world (legacy).** Turn on **Shared world** in **Settings** to start `coop-world.exe`
  for a two-player lobby session.

Windows Firewall must allow `coop-world.exe` to receive incoming connections on the server's port for both TCP and UDP.
The launcher keeps the world file (`world.json`) in `world\` inside `%LOCALAPPDATA%\DeathStrandingCoop\`.

## Running `coop-world` directly

```sh
coop-world --port 8089 [--bind 127.0.0.1] [--data world.json] [--prefix SECRET]
           [--log events.log] [--trace calls.log] [--idle-exit SECONDS]
           [--owner KEY] [--name TEXT] [--max-log-mb 200]
           [--policy friends|solo|public] [--policy-set KEY=VALUE]...
           [--max-connections 32] [--ip-connections 8] [--ip-rate 20] [--ip-burst 200]
           [--ip-strikes 30] [--ip-block 900] [--request-seconds 30]
           [--limit-loopback | --no-ip-limits]
```

| Option | Default | Effect |
|---|---|---|
| `--port N` | required | TCP port for the HTTP strand server and API. |
| `--bind ADDRESS` | `127.0.0.1` | IPv4 address to listen on. Set to the address other PCs reach, or `0.0.0.0`. |
| `--data FILE` | none | Path to the world file (`world.json`), written atomically (temp file and rename) after every change. Without it, nothing persists across restarts. |
| `--prefix SECRET` | none | Secret first URL path segment. Requests without it receive 404 and change nothing. Always set one when binding beyond loopback: the server does not verify Steam tickets, so the prefix gates access. |
| `--idle-exit SECONDS` | off | Exit after this many seconds with no game, dashboard or relay activity. Linked-server pulls do not reset the timer. |
| `--log FILE` | none | Write event and relay lines to `FILE`. |
| `--trace FILE` | none | Write every HTTP call and body for debugging. Bodies can contain Steam friend IDs; keep this file private. Sign-in tickets (`/t/`), Steam tickets, ticket/token responses and header tokens are never written. |
| `--owner KEY` | none | Owner's Ed25519 public key (64 hex digits). Saved with the world; starting with another key replaces it. Signed calls from this key administer the running server. |
| `--name TEXT` | none | Display name shown on linked servers (`Name · Home`): 1–12 characters, at most 16 bytes UTF-8, no control characters or leading/trailing spaces. Saved with the world; set on a stopped world with `coop-world policy --data world.json --name TEXT`. |
| `--max-log-mb N` | `200` | Startup pruning budget for session logs (5–2000 MB). |
| `--test-fast-timers` | off | Test-only mode that shrinks polling hints, cooldowns, heartbeats and link intervals. Refused in `COOP_RELEASE` builds ([fast timers](../reference/fast-timers.md)). |

Per-address limits (`--max-connections`, `--ip-*`, `--request-seconds`) are documented in
[Hosting on a rented Linux server](rented-server.md#limits-per-address). Policy flags (`--policy`, `--policy-set`) are
documented in [Server rules and policy](server-rules.md).

## Relay options

The UDP relay is off unless `--relay-port` is given. It binds to the same `--bind` address as HTTP and may share the
same port number. Beyond loopback, the server refuses to start a relay without `--relay-key` or `--prefix`.

```sh
coop-world --port 8089 --relay-port 8090 [--relay-key TEXT]
           [--relay-enter 150] [--relay-leave 200] [--relay-timeout 10]
           [--relay-players 1024] [--relay-rate 200]
           [--broadcast-full 30] [--broadcast-interval 200] [--broadcast-animation 50]
           [--broadcast-budget 1200] [--broadcast-flush 25] [--broadcast-rate 100]
           [--broadcast-build GAME:HEX] [--broadcast-near N] [--broadcast-near-margin 10]
           [--fight-visitors 9]
```

| Option | Default | Effect |
|---|---|---|
| `--relay-port N` | off | UDP port for the relay (IPv4 only). |
| `--relay-key TEXT` | `--prefix` | Group secret (at most 32 letters, digits, `-`, `_`). Under `identity=keys`, players send a per-player relay token in this field instead of the group key. |
| `--relay-enter M` / `--relay-leave M` | `150` / `200` | Straight-line metres in the same area to become near and to stop being near. |
| `--relay-timeout S` | `10` | Seconds without a `HELLO` before a player times out. |
| `--relay-players N` | `1024` | Maximum concurrent players on the relay (up to 1024). |
| `--relay-rate N` | `200` | Maximum datagrams per second per nearby peer in pairs mode (1 s burst). |
| `--broadcast-full M` | `30` | Distance (0–65535 m) within which every broadcast update is forwarded. |
| `--broadcast-interval MS` | `200` | Minimum interval (0–5000 ms) between forwarded updates beyond `--broadcast-full`. Teleports always forward; `0` forwards every update. |
| `--broadcast-animation M` | `50` | Distance (0–65535 m) within which animation samples are forwarded. |
| `--broadcast-budget B` | `1200` | Maximum bytes per packed `FRAME` (256–1200). |
| `--broadcast-flush MS` | `25` | Maximum wait (0–200 ms) to pack updates into one `FRAME`. |
| `--broadcast-rate N` | `100` | Maximum datagrams per second from a broadcast player (10–100000; 1 s burst). |
| `--broadcast-build GAME:HEX` | none | Pin decimal game build and 32-hex-digit mod wire identity. Other builds are refused (`REFUSED` reason 3). |
| `--broadcast-near N` | policy `near_cap` | Cap (0–1024) on nearby players shown to each broadcast player (`0` = no cap). Overrides policy `near_cap`. |
| `--broadcast-near-margin M` | `10` | Hysteresis in metres (0–1000) before a closer unseen player replaces a shown one. |
| `--fight-visitors N` | `9` | Maximum visitors per shared catcher or boss fight (0–32; `0` disables fights). |

Exact wire envelopes and server invariants are in [Server API and relay reference](../reference/server-api.md#relay-udp-protocol).

## Connecting games by hand

For manual `mod.json` setups (without the launcher), omit `peer`, set `server`, `relay`, `relay_key`, `player_id`,
`others` and `online_server`, and list the server's numeric IPv4 address in the proxy's `COOP_NETWORK_PEERS`.

`online_server` takes one of three URL shapes depending on identity mode:

```text
http://127.0.0.1:8089/SECRET/auth/ds             one Steam account per player (identity=none)
http://127.0.0.1:8089/SECRET/k/NAME/auth/ds      explicit account name (two copies, one Steam account; identity=none)
http://127.0.0.1:8089/SECRET/t/TICKET/auth/ds    launcher sign-in ticket (required under identity=keys)
```

## Related documents

- [Hosting on a rented Linux server](rented-server.md)
- [Server rules and policy](server-rules.md)
- [OpenStrand link (linking servers)](openstrand-link.md)
- [Server administration and dashboard](administration.md)
- [Server API and relay reference](../reference/server-api.md)
