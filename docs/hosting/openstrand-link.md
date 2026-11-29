# OpenStrand link (linking servers)

How to link two or more OpenStrand servers (`openstrand-server`) so they exchange built structures, live player presence,
world events, pings and likes, and visitor fights. For server hosts.

Exact HTTP endpoints, UDP envelope v3 formats and protocol invariants are in
[Server API and relay reference](../reference/server-api.md#openstrand-link-protocol).

- [Overview](#overview)
- [What travels and filter syntax](#what-travels-and-filter-syntax)
- [Builder names across linked servers](#builder-names-across-linked-servers)
- [Sharing through a file](#sharing-through-a-file)
- [Live links for structures](#live-links-for-structures)
- [Presence across linked servers](#presence-across-linked-servers)
- [World events across linked servers](#world-events-across-linked-servers)
- [Region group](#region-group)
- [Pings, likes and fights across linked servers](#pings-likes-and-fights-across-linked-servers)
- [Loop prevention](#loop-prevention)
- [Security and limits](#security-and-limits)

## Overview

An OpenStrand link connects two servers with a shared key. Linking is off by default and configured per server and per
direction. Five capabilities are controlled independently on each link:

1. **Structures** (`--link-export`, `--link-import`, or offline `export`/`import` files).
2. **Live player presence** (`--link-presence yes`).
3. **World events** (`--link-events-export`, `--link-events-import`).
4. **Pings and likes** (`--link-signals yes`, requires `--link-presence yes`).
5. **Visitor fights** (`--link-fights yes`, requires `--link-presence yes`).

Up to 16 links may be configured on one server.

## What travels and filter syntax

Structure links carry shared built objects (every kind uploaded by the game, identified by its one-letter type `t`)
along with the builder's player ID and display name, area (`q`), update timestamp, like count and home server name.
Remnants travel with their original builder's name.

**Never exported across links:** player accounts, sessions, keys, like history (who liked what), objects that are kept,
held or waiting, auto-paver materials, lost cargo, wasted cargo, shared lockers, footpaths, strand contracts, rankings,
player statistics, delivery board rows, player colours, text chat, bug marks, Odradek scans, proximity voice and
fast-travel requests.

A structure filter is `all`, `none`, or semicolon-separated terms. Any omitted term places no restriction.

| Term | Matches |
|---|---|
| `types=l,rope,e` | Kinds, by letter or name (below). |
| `owners=Ann,zygo_...` | Builders by display name or player ID (use the player ID if a name contains `,` or `;`). |
| `areas=226,227` | Objects in the listed game area numbers (`q`). |
| `max-age=30d` | Objects updated within this age (`s`, `m`, `h`, `d`); see below. |
| `likes=no` | Strip origin like counts on import/export (default `yes`). |
| `imported=yes` | Include objects that are themselves imports from a third server (default `no`). |

- **Kind names:** `post` (`p`), `charger` (`c`), `safehouse` (`s`), `watchtower` (`w`), `bridge` (`b`), `shelter`
  (`n`), `rope` (`r`), `ladder` (`l`), `bike` (`v`), `cairn` (`e`), `road` (`o`), `mushroom` (`x`), `chiralbridge`
  (`g`), `jumpstand` (`j`), `sign` (`t`), `zipline` (`z`), `catapult` (`a`).
- **`max-age`:** measured by the taking server's clock against the origin server's timestamp.

Imported objects are read-only on the taking server (`updateObject` and `deleteObject` return `403`, even for the same
account) and change only when re-imported from their source. Likes given on the taking server add to the origin count
locally and do not flow back.

## Builder names across linked servers

Local builders appear by name alone. Builders of imported objects appear as **`Name · Home`**, using the origin
server's display name (even if the object arrived via a third server). `Home` is chosen in this order:

1. The origin server's own display name (`--name`), carried in the object's `home` field.
2. Otherwise, the local link name (`--link NAME`).
3. Otherwise, the first eight characters of the origin server's `server_id`.

The full label fits at most 24 characters and 32 bytes of UTF-8: `Home` is truncated to 12 characters first, then the
builder's name is truncated on whole UTF-8 character boundaries while keeping `Home` intact. Set a server's name with
`--name TEXT` at startup or `openstrand-server policy --data world.json --name TEXT` while stopped.

## Sharing through a file

Run offline file commands only while no server has `world.json` open (a running server rewrites `world.json` on every
change):

```sh
openstrand-server export  --data world.json --out objects.json [--filter FILTER]
openstrand-server import  --data world.json --in objects.json [--filter FILTER] [--prune]
openstrand-server origins --data world.json
openstrand-server forget  --data world.json --server ID
```

- `export`: writes shared local objects passing `--filter` (default `all`; add `imported=yes` to include imports).
- `import`: validates the entire file first (rejecting malformed objects, objects over 64 KiB, duplicates, more than
  20000 objects from one server, or this server's own export), then adds or updates objects passing `--filter`. Re-running
  the same import changes nothing. `--prune` removes previously imported objects from that server that are no longer
  present or no longer pass the filter.
- `origins`: prints this server's `server_id` and the count and home name of objects held from each origin server.
- `forget`: removes all objects originating from or received via `--server ID`.

## Live links for structures

```sh
openstrand-server --port 8089 ... --link NAME --link-key KEY [--link-url http://ADDRESS:PORT[/PREFIX]]
           [--link-export FILTER] [--link-import FILTER] [--link-every SECONDS]
```

`--link NAME` begins one peer definition; every `--link-*` flag after it applies to that link:

- `--link-key KEY`: required; 8–64 letters, digits, `-` or `_`. Must match on both servers and be unique per link.
- `--link-export FILTER`: what the peer may pull from this server (default `none`).
- `--link-import FILTER`: what this server pulls from the peer (default `none`; requires `--link-url`).
- `--link-url URL`: peer HTTP base URL including its `--prefix` if set; numeric IPv4 address only.
- `--link-every SECONDS`: poll interval (default `5`).

Structure transfer is pull-only: the server with `--link-url` and `--link-import` periodically calls `POST /link/pull`
on the peer, replaces its imported set from that peer atomically, and prunes objects that disappeared or left either
filter. A server that only exports needs no `--link-url`.

Example linking two servers on a LAN or VPN:

```sh
openstrand-server --port 8089 --bind 10.0.0.2 --data north.json --prefix NORTHSECRET \
    --link south --link-key one-key-for-this-pair --link-url http://10.0.0.3:8089/SOUTHSECRET \
    --link-export "types=ladder,rope,bridge;max-age=30d" --link-import all

openstrand-server --port 8089 --bind 10.0.0.3 --data south.json --prefix SOUTHSECRET \
    --link north --link-key one-key-for-this-pair --link-url http://10.0.0.2:8089/NORTHSECRET \
    --link-export "owners=Bea" --link-import "areas=226,227"
```

South players see North ladders, ropes and bridges updated within 30 days in areas 226 and 227; North players see
everything Bea built in South.

## Presence across linked servers

Two linked servers that both run the UDP relay can show each other's broadcast-mode players (body, animation, gear,
carried cargo and `Name · linkname`). Both servers must enable `--link-presence yes` with the same `--link-key`.

```sh
openstrand-server --port 8089 --relay-port 8090 ...
           --link NAME --link-key KEY --link-presence yes
           [--link-relay ADDRESS:PORT] [--link-presence-budget BYTES] [--link-presence-players N]
```

| Option | Default | Effect |
|---|---|---|
| `--link-presence yes\|no` | `no` | Exchange broadcast-mode players over UDP on the relay port. |
| `--link-relay ADDRESS:PORT` | none | Peer relay's numeric IPv4 address and UDP port; see below. |
| `--link-presence-budget BYTES` | `250000` | Bytes per second sent to this peer (2000–100000000; 1 s burst). |
| `--link-presence-players N` | `64` | Maximum players sent to and accepted from this peer (1–1024). |

- **`--link-presence`:** needs `--relay-port` here and `--link-presence yes` on the peer's link to this server, with
  the same key. Independent of the structure filters.
- **`--link-relay`:** only one side needs it. The other side learns the address from the first `HELLO` that carries
  the link's tag, so that side may be behind NAT. With it, nothing from another address is taken.
- **`--link-presence-budget`:** the nearest players keep their rate.

Example (only North needs South's relay address):

```sh
openstrand-server ... --relay-port 8090 --link south --link-key one-key-for-this-pair --link-presence yes --link-relay 10.0.0.3:8090
openstrand-server ... --relay-port 8090 --link north --link-key one-key-for-this-pair --link-presence yes
```

Linked players count toward each local player's `near_cap` and respect `show_others` and friends lists. Players are
shown one hop only (a chain A–B–C does not connect A and C; link every pair that should see each other).

## Region group

Servers of one region that the host runs or agrees on can link their presence without configuring each pair.
It is off by default and needs [directory registration](server-directory.md#publishing-an-openstrand-server)
and a relay:

```sh
openstrand-server ... --relay-port 8090 --directory-url ... --directory-region Oceania \
    --region-group LONG-SHARED-SECRET [--region-links N] [--region-every SECONDS]
```

| Option | Default | Effect |
|---|---|---|
| `--region-group SECRET` | off | 8 to 64 letters, digits, `-` or `_`. Publishes a tag of the secret in the listing and links to every listed server with the same region and tag. |
| `--region-links N` | `8` | At most this many region links; with the `--link` links at most 16. |
| `--region-every SECONDS` | `30` | How often the server reads the directory's list (1 to 3600). |

Each server reads `GET /v1/servers`, and for each other server of its region with its tag adds a presence link to
that server's advertised address and relay port. Both sides do this, so both start sending HELLO. The link key of a
pair is derived from the secret and the two server IDs ([derivation](../reference/server-directory.md#region-groups)),
so each pair has its own key and a listed stranger cannot compute it. A link is named after the other server's
name (letters and digits, at most 12), else the start of its server ID; players show as `Name · Home` as on any link.

The links are presence only: with default budget and players (250000 bytes a second, 64 players), and no pings,
likes, fights, structures or events. Use `--link` for those. Players one server shows are never forwarded to a third,
so every pair of the region is linked directly. A region group of N servers makes N-1 links on each. Links are
never removed while the server runs: a server that leaves loses its players after 3 s of silence and its link stays
idle, and one that returns at another address takes its old link over. A restart drops all of them.

The secret is not sent to the directory and the tag does not reveal it, but listed servers see each other's
addresses. Sharing the secret with someone gives them presence links with your servers. Presence is unencrypted;
see [Security and limits](#security-and-limits).

## World events across linked servers

World events (`.../coop/events`) can also cross a link so nearby groups share downed MULEs, alarmed camps, gazers,
rain, boss replays, structure levels and orders taken together:

```sh
openstrand-server ... --link NAME --link-key KEY [--link-url http://ADDRESS:PORT[/PREFIX]]
           [--link-events-export KINDS] [--link-events-import KINDS]
```

`KINDS` is `all`, `none` (default for both), or a comma-separated list of unique kinds: `mule`, `camp`, `gazer`, `rain`,
`replay`, `bosslife`, `level`, `order`, `unit`. Invalid values prevent startup. `--link-events-import` requires
`--link-url`.

Each server enforces its own policy rules (`enemies` for enemy kinds, `cargo` for orders and units) on both export and
import, and never re-exports events received from another link. Structure `level` events cross only for structures
passed by both servers' structure filters.

## Pings, likes and fights across linked servers

- **Pings and likes (`--link-signals yes`, default `no`):** requires `--link-presence yes` and must be enabled on both
  servers. Passes pings (within 300 m) and targeted likes (within 50 m) between directly linked servers; bug marks and
  Odradek scans never cross a link.
- **Visitor fights (`--link-fights yes`, default `no`):** requires `--link-presence yes` and must be enabled on both
  servers. Independent of structure/event filters and `--link-signals`. Mods still opt in via `host_fights`,
  `join_fights` and optionally `fight_handoff`. The original owner's relay coordinates membership and optional hand-off;
  fights are never forwarded around a triangle of servers.

```sh
openstrand-server ... --relay-port 8090 --link other --link-key KEY --link-presence yes --link-signals yes --link-fights yes
```

## Loop prevention

- A server never imports an object that originated on itself, regardless of route.
- A server never exports an object back to its origin server or to the peer it received it from.
- Transitive structure sharing requires `imported=yes` on both the giving server's export filter and the taking server's
  import filter. Identical objects arriving via two routes deduplicate by `(origin server, origin id)`.
- Presence, world events, signals and fights are strictly one-hop and never re-exported.

## Security and limits

- **Unencrypted transport.** HTTP structure/event pulls send `Authorization: Link KEY` and payloads in clear HTTP, and
  UDP presence sends player positions and names in clear UDP (authenticated with a 64-bit SipHash-2-4 tag that stops
  forging and replay, not eavesdropping). A presence-only link never sends the key on the wire; adding HTTP pulls
  exposes the key on the path. Run links over loopback, a LAN or a VPN.
- **Trust model.** A linked server is trusted to report its own objects, events and players within caps. It cannot
  modify local objects or local player state.
- **Account correlation.** Player IDs travel with exported structures; under `identity=none` (`/k/NAME`), two players
  sharing the same `/k/NAME` on linked servers are treated as the same builder and do not see each other's builds.
  A player ID is a plain hash of the account key, so someone who has an ID can test guesses of the Steam ID behind
  it. Whoever has the link key can read everything the export filter passes.
- **NAT and pull limits.** Structure and event sync are pull-only, so a server behind NAT can import but not serve
  pulls unless reachable. Both servers behind NAT cannot link presence. Presence and links are IPv4-only.
- **Filter limits.** There are no exclusion terms, no coordinate filters inside an area and no per-builder import caps.
- **Disk cost.** `world.json` is rewritten whole after every change; holding tens of thousands of imported objects
  writes megabytes per change.
- **Other limits.** Pairs-mode players are not sent across presence links. World events arrive at `--link-every`
  polling latency. A presence session's 32-bit sequence number does not wrap (~50 days at 1000 datagrams/s).
