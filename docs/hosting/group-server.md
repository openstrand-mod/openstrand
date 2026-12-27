# Hosting a group server

How to run an OpenStrand server (`openstrand-server`) from the launcher or directly on a
local machine, LAN or VPN. For server hosts.

OpenStrand targets DEATH STRANDING DIRECTOR'S CUT on PC and is not affiliated with its developer or publisher. This
repository contains no game files.

- [How the server works](#how-the-server-works)
- [Hosting from the launcher](#hosting-from-the-launcher)
- [Players outside your home network](#players-outside-your-home-network)
- [Shared story](#shared-story)
- [Running `openstrand-server` directly](#running-openstrand-server-directly)
- [Relay options](#relay-options)
- [Connecting games by hand](#connecting-games-by-hand)
- [Related documents](#related-documents)

## How the server works

One `openstrand-server` process runs two parts on the same network interface:

- **Strand server (HTTP, TCP):** replaces the publisher's online service for structures, signs, likes, roads, shared
  lockers, lost and wasted cargo, footpaths, strand contracts, rankings, collections, route challenges and mod sync
  calls.
- **Relay (UDP):** carries real-time presence, animations, gear, cargo visuals, pings, likes, bug marks, visitor
  fights, MULE steering and optional proximity voice chat between players who are near each other.

The server never contacts the publisher's online service and holds none of its keys. Modded games keep the proxy's
network policy on `enforce`, so they connect only to loopback and the listed server address.

Server traffic (HTTP and UDP) is not encrypted. Run a server on loopback, a LAN, a VPN or a trusted network. For a
publicly reachable Linux server, see [Hosting on a rented Linux server](rented-server.md).

## Hosting from the launcher

The launcher (`openstrand.exe`) starts and stops `openstrand-server.exe` for you:

- **Group play (any number of players).** In **Play**, choose
  **Host a game**, answer **Shared story** or **Each our own story**, then **Start the game** or **Start the shared story**. The launcher starts `openstrand-server.exe` with the strand server
  and relay on one port (the host port + 100, `49100` by default; TCP and UDP), `--bind 0.0.0.0`, one shared key for both `--prefix` and
  `--relay-key`, and `--idle-exit` set to six hours. Send the printed group invite (`DSG-...`) to players who join.

Windows Firewall must allow `openstrand-server.exe` to receive incoming connections on the server's port for both TCP and UDP.
The launcher keeps the world file (`world.json`) in `world\` inside `%LOCALAPPDATA%\OpenStrand\`.

### Players outside your home network

Step by step, for players: [Playing with friends who are not in your home](../players/friends-elsewhere.md).

Players on your LAN or Tailscale need nothing more, and neither do players with the Steam version when you host from the launcher with
**Friends can join through Steam** ticked. Players elsewhere on the internet otherwise need the server's port (TCP and
UDP, the same number) to reach this PC through your router. Two ways:

- **Automatic (UPnP, NAT-PMP, PCP).** In **Settings**, turn on **Open my router's port while hosting (UPnP, NAT-PMP)**
  (off by default; the same box is on **Host a game**). When you open **Host a game** or start the group server, the launcher asks your router to forward the server's port for one
  hour at a time, renews it while the launcher runs, and removes it when you close the launcher or clear the box. A
  mapping left by a crash is removed at the next start. The launcher then says which method worked and your internet
  address, and adds that address to the invite as its last route. It talks only to your router and asks no outside
  service for your address. It opens only the group server's port (`49100` by default).
- **By hand.** If the launcher says no router answered, or you prefer it, forward TCP and UDP port `49100` (the host port + 100; shown
  in the invite's port) to this PC in your router's settings, give this PC a fixed address in the router, and send the
  address your internet provider gives you (your router's status page shows it) along with the invite. Players paste both
  into **Join a friend**, with a space between them. Use Tailscale
  or [a rented server](rented-server.md) when neither works.

Automatic mapping does not work when the router has UPnP and NAT-PMP switched off, or when your internet address is
shared with other homes by your provider (the launcher says its address is not public). Closing the launcher removes the
mapping but leaves the server running until it has been idle for six hours. Details:
[port-mapping.md](../reference/features/port-mapping.md).

## Shared story

In development. In **Play**, **Host a game**, **Shared story** makes your server hold your newest co-op save so that players who
join start from it. **Each our own story** sends nothing.

What the launcher sends: your newest co-op save (one file of at most 16 MiB), to the server this PC runs, signed with your
owner key. It sends when the game starts, at most every two minutes while you play and after the game exits, and only when the
file has stopped changing and differs from what the server has. Nothing is sent when the rule `story_save` is off (it is on
in the **Friends** preset and off in **Solo archive** and **Public**); **Play** then says so once. Turn it on under **Server owner**, **Rules**.

What the server keeps: the newest save and the previous two, beside the world file, never read or parsed by the server
([Shared story checkpoint](server-rules.md#shared-story-checkpoint)). Any player of the group can download the newest one,
and the save names your Steam account id inside its encrypted block (a joining launcher replaces it for the player), so
share a save only with players you would show it to. The rule `story_start` says which save a joining player starts from:
`players` (each player's launcher chooses; the default of a launcher is your save the first time, then their own),
`host_first`, `host_always`, `mine` or `ask`. A joining player's own saves are not touched until the whole save has arrived
and passed its checks, and a save it replaces stays in their playthrough's history ([Starting from the host's
save](../players/launcher.md#starting-from-the-hosts-save)).

## Running `openstrand-server` directly

```sh
openstrand-server --port 8089 [--bind 127.0.0.1] [--data world.json] [--prefix SECRET]
           [--log events.log] [--trace calls.log] [--idle-exit SECONDS]
           [--owner KEY] [--host-account ACCOUNT] [--name TEXT] [--max-log-mb 200]
           [--policy friends|solo|public] [--policy-set KEY=VALUE]...
           [--max-connections 32] [--ip-connections 8] [--ip-rate 20] [--ip-burst 200]
           [--ip-strikes 30] [--ip-block 900] [--request-seconds 30] [--idle-seconds 60]
           [--limit-loopback | --no-ip-limits]
```

| Option | Default | Effect |
|---|---|---|
| `--port N` | required | TCP port for the HTTP strand server and API. |
| `--bind ADDRESS` | `127.0.0.1` | IPv4 address to listen on. Set to the address other PCs reach, or `0.0.0.0`. |
| `--data FILE` | none | The world file; without it nothing persists across restarts. |
| `--prefix SECRET` | none | Secret first URL path segment; see below. |
| `--idle-exit SECONDS` | off | Exit after this many seconds without activity; see below. |
| `--save-delay-ms MS` | `2000` | How long a change may wait before the world file is written (0–60000); `0` writes it before every reply. |
| `--log FILE` | none | Write event and relay lines to `FILE`. |
| `--trace FILE` | none | Write every HTTP call and body, for debugging; see below. |
| `--owner KEY` | none | Owner's Ed25519 public key (64 hex digits); see below. |
| `--host-account ACCOUNT` | none | The host's game on a server without player keys; see below. |
| `--name TEXT` | none | Display name shown on linked servers (`Name · Home`); see below. |
| `--default-name TEXT` | none | The name of a world that has none (the launcher gives its host's name); an invalid one is ignored. |
| `--max-log-mb N` | `200` | Startup pruning budget for session logs (5–2000 MB). |
| `--test-fast-timers` | off | Test only; refused in `COOP_RELEASE` builds; see below. |

- **`--data`:** the world file (`world.json`) is written in the background at most every `--save-delay-ms` while
  anything changed, and once more when the server stops (a stop signal such as systemd's, Ctrl+C, Windows shutting
  down or logging off, `--idle-exit`); a server killed outright loses at most the last `--save-delay-ms` of changes.
  Each write is atomic: to `world.json.tmp`, flushed to the disk, then renamed over the old file, which is never
  removed first. A failed write (a full disk) leaves the last
  good file, and a change made while the file is written is saved by the next write. A world file over 512 MB is not
  written (a start refuses one that large); from 384 MB on, the server takes no new structures.
- **`--prefix`:** requests without it receive 404 and change nothing. Always set one when binding beyond loopback:
  the server takes the Steam id a game names without proof (no Steam ticket is sent to it), so the prefix gates access.
- **`--idle-exit`:** games, dashboard requests and players on the relay count as activity. A linked server asking
  does not.
- **`--trace`:** bodies can contain Steam friend IDs; keep this file private. Sign-in tickets (`/t/`), Steam tickets,
  ticket and token responses and header tokens are never written.
- **`--owner`:** saved with the world; starting with another key replaces it. Signed calls from this key administer
  the running server.
- **`--host-account`:** on a server without player keys (`identity=none`, the Friends preset) games are known by the
  account they sign in with (a Steam id, or a name such as `p77`), not by the owner key. The game signed in as this
  account is the host's: it leads the title screen of a shared story group, its cutscenes and its story facts. It gives
  no owner rights (those stay with `--owner`), is not saved with the world, and is ignored under player keys, where the
  owner key's game is the host's. The launcher passes it for its own server; like every account on such a server,
  anyone who knows the address and the account can sign in as it.
- **`--name`:** 1–12 characters, at most 16 bytes of UTF-8, no control characters, no space at either end. Saved with
  the world; set it on a stopped world with `openstrand-server policy --data world.json --name TEXT`.
- **`--test-fast-timers`:** shrinks polling hints, rate windows, cooldowns, relay heartbeats and link intervals for
  automated smokes ([fast timers](../reference/fast-timers.md)).

Per-address limits (`--max-connections`, `--ip-*`, `--request-seconds`, `--idle-seconds`) are documented in
[Hosting on a rented Linux server](rented-server.md#limits-per-address). Policy flags (`--policy`, `--policy-set`) are
documented in [Server rules and policy](server-rules.md).

## Relay options

The UDP relay is off unless `--relay-port` is given. It binds to the same `--bind` address as HTTP and may share the
same port number. Beyond loopback, the server refuses to start a relay without `--relay-key` or `--prefix`.

```sh
openstrand-server --port 8089 --relay-port 8090 [--relay-key TEXT]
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
| `--relay-key TEXT` | `--prefix` | Group secret (at most 32 letters, digits, `-`, `_`); see below. |
| `--relay-enter M` / `--relay-leave M` | `150` / `200` | Straight-line metres in the same area to become near and to stop being near. |
| `--relay-timeout S` | `10` | Seconds without a `HELLO` before a player times out. |
| `--relay-players N` | `1024` | Maximum concurrent players on the relay (up to 1024). |
| `--relay-rate N` | `200` | Ignored (the pairs relay was removed in 0.3.5); `--broadcast-rate` is the rate. |
| `--broadcast-full M` | `30` | Distance (0–65535 m) within which every broadcast update is forwarded. |
| `--broadcast-interval MS` | `200` | Minimum interval (0–5000 ms) between updates beyond `--broadcast-full`. |
| `--broadcast-animation M` | `50` | Distance (0–65535 m) within which animation samples are forwarded. |
| `--broadcast-budget B` | `1200` | Maximum bytes per packed `FRAME` (256–1200). |
| `--broadcast-flush MS` | `25` | Maximum wait (0–200 ms) to pack updates into one `FRAME`. |
| `--broadcast-rate N` | `100` | Maximum datagrams per second from a broadcast player (10–100000; 1 s burst). |
| `--broadcast-build GAME:HEX` | none | Pin the game build and mod wire identity; see below. |
| `--broadcast-near N` | policy `near_cap` | Cap (0–1024) on nearby players shown to each player; `0` = no cap. |
| `--broadcast-near-margin M` | `10` | Metres (0–1000) a closer unseen player must gain to replace a shown one. |
| `--fight-visitors N` | `9` | Maximum visitors per shared catcher or boss fight (0–32; `0` disables fights). |

- **`--relay-key`:** under `identity=keys` the group key is not accepted; players send a per-player relay token in
  this field instead.
- **`--broadcast-interval`:** teleports are always forwarded; `0` forwards every update.
- **`--broadcast-build`:** the decimal game build and the 32 hex digits of the mod's wire identity. Broadcast players
  of another build are refused (`REFUSED` reason 3). Without it, players of different builds are only kept apart.
- **`--broadcast-near`:** overrides the policy's `near_cap`.

Exact wire envelopes and server invariants are in [Server API and relay reference](../reference/server-api.md#relay-udp-protocol).

## Connecting games by hand

For manual `mod.json` setups (without the launcher), set `server`, `relay`, `relay_key`, `player_id`,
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
- [The world that is ready](ready-world.md): quests, events and a hub from the start
- [OpenStrand link (linking servers)](openstrand-link.md)
- [Server administration and dashboard](administration.md)
- [Server API and relay reference](../reference/server-api.md)
