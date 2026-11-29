# Server directory API

The HTTP protocol of `openstrand-directory`, for directory contributors and launcher implementers.
The [hosting guide](../hosting/server-directory.md) describes deployment and opt-in registration.

## Routes

| Method and path | Result | Authentication |
|---|---|---|
| `GET /v1/info` | Format, instance identifier, clock and heartbeat intervals | Public |
| `GET /v1/servers` | Fresh verified listings, format 1 | Public |
| `GET /v1/place?region=REGION` | The server a new player should join in a region | Public |
| `POST /v1/heartbeat` | Probe the server and insert or refresh its listing | Signed owner key |
| `GET /`, `/app.js`, `/style.css` | Static site, when `--site` is set | Public |

Other paths and methods return `404`. Replies have `Cache-Control: no-store`. There are no redirects or cookies.
The API accepts HTTP/1.1 with `Content-Length`, at most 8 KiB headers and 4096 B heartbeat bodies. Duplicate headers,
transfer encoding and pipelining are refused. Connections close after one request. Transport has a 3 s deadline.

## Signed heartbeats

Fetch `/v1/info` before each heartbeat. Example shape (values below are placeholders):

```json
{"format":1,"instance":"0123456789abcdef0123456789abcdef","time":1795900000,"heartbeat_seconds":60,"expiry_seconds":180}
```

Send a heartbeat every 60 s, using the existing server owner's Ed25519 key file made by
`openstrand-server keygen`. Never send the private seed. The directory accepts the same four `X-Coop-*` headers
and [request signing format](server-api.md#identity-keys-and-request-signing) as `openstrand-server call`.
Sign method `POST`, target `/v1/heartbeat`, server string `openstrand-directory-v1:INSTANCE`, the local Unix time,
a fresh random nonce and the SHA-512 of the exact body bytes. Use a synchronized clock; the window is 300 s.
The instance is random on each directory startup, preventing replay after restart or at another directory.

Heartbeat body, format 1:

```json
{
  "format": 1,
  "server_id": "0123456789abcdef",
  "name": "Example server",
  "address": "203.0.113.10",
  "port": 49100,
  "relay_port": 49100,
  "prefix": "public-group",
  "region": "Oceania",
  "preset": "public",
  "version": "v0.2.1",
  "players": 3,
  "capacity": 16
}
```

The example address is reserved for documentation; actual registration needs a public numeric IPv4 address.
It must equal the TCP connection's source address. `X-Forwarded-For` is ignored. DNS names, IPv6, private,
shared, reserved and multicast addresses are refused. `--allow-loopback` additionally permits `127.0.0.0/8`
for local development; it never permits private-network callbacks.

All 12 fields are required, with no duplicates or unknown fields. One optional thirteenth field, `group`,
is the tag of a [region group](#region-groups), 16 hex digits. `server_id` is 16 hex digits from `world.json`.
`name`, `region` and `version` are nonempty UTF-8 strings of at most 64, 32 and 64 bytes, without control characters.
`preset` is `friends`, `solo` or `public`. Both ports are integers from 1 to 65535. `prefix` is empty or at most
64 ASCII letters, digits, hyphens or underscores. `capacity` is 1 to 4096; `players` is 0 to capacity.
Counts measure currently connected relay players, including players not in the same area.

Successful registration returns `200` with `{"format":1,"expires_at":UNIX_SECONDS}`. Errors:

| Status | Meaning |
|---|---|
| `400` | Malformed or invalid metadata |
| `401` | Missing, invalid, expired or replayed signature |
| `403` | Source address mismatch, or another key currently holds that server ID |
| `409` | An older probe completed after a newer accepted heartbeat |
| `413` | Body too large |
| `429` | Probe rate or bounded registration state exhausted |
| `502` | Advertised server failed its signed answer check |

The shared checker retains nonces for the whole clock window, up to 1024 per key and 65536 total. Its capacity
failure also returns `401`. Failed probes consume their nonce. Retry with a new nonce after the next interval.
Probes are limited to one per `(owner_key, server_id)` per 15 s, including failures. At most 1024 servers and
4096 recent probe identities are retained. A failed heartbeat never refreshes a listing's lease. An entry expires
at exactly 180 s since the last successful heartbeat. List reads and heartbeats remove expired entries; they are
never returned afterwards.

## Answer check

For every otherwise valid heartbeat, the directory connects to its advertised address and HTTP port:

```text
GET /PREFIX/coop/directory?challenge=NONCE&digest=DIGEST
```

Omit `/PREFIX` when empty. `NONCE` is a new 16-byte random challenge in 32 hex digits. `DIGEST` is the SHA-512
of the exact heartbeat body in 128 hex digits. The server responds only if the digest matches its latest
published heartbeat and the path matches that heartbeat's prefix. Response body: exactly 128 hex digits,
the owner's Ed25519 signature of these bytes, without a final newline:

```text
openstrand-directory-answer-v1
NONCE
DIGEST
```

The directory requires HTTP `200` and verifies this signature with the heartbeat's public key. A reachable
unrelated web server, copied response, different key or changed heartbeat fails. It does not test UDP or game
compatibility. Answer checks and outgoing heartbeats do not keep a server's `--idle-exit` timer alive.

## Placement

`GET /v1/place?region=REGION[&preset=PRESET][&version=VERSION]` returns the server a new player should join.
The query accepts only these three parameters, each once, percent-encoded (`%20`) and valid as in a heartbeat
(`region` 1 to 32 bytes, `preset` `friends`, `solo` or `public`, `version` 1 to 64 bytes). Anything else is `400`.
A launcher passes its own release as `version`: only servers with exactly that version string run a compatible
build.

```json
{"format":1,"time":1795900000,"region":"Oceania","server":{"format":1,"server_id":"0123456789abcdef","...":"a listing row"}}
```

`server` is a row of the [list format](#launcher-list-format), or `null` when no listed server of the region (with the
preset and version) has a free place. The answer comes from the same fresh listings as `GET /v1/servers`, so a server
that stopped heartbeating is never placed. Rules:

- **Least full.** The server with the lowest `taken / capacity` wins, where `taken` is the heartbeat's `players` plus
  the places this directory gave out since that heartbeat (`players` counts connected players, so it lags by up to
  60 s). A heartbeat resets the places given out. Servers with `taken >= capacity` are left out. The count is
  advisory: the server enforces its own capacity.
- **Stable tie-break.** Equal fill goes to the lowest `server_id`.
- **Hysteresis.** The server last chosen for the same question (region, preset, version) stays chosen until
  another one is 10 percentage points less full, or the chosen one is full or gone. New players then go to one
  server in turn instead of alternating.
- **Same peer, same server.** A peer (source address) asking the same question again within 120 s is given the
  same server and no second place, while that server still has room. At most 4096 peers are remembered.

The route reads and reserves only; it needs no signature. The answer is a recommendation, not a promise: the
launcher still reads `/coop/policy` at the server and pings it before joining.

## Region groups

Servers of one region that share a secret form presence links through the directory. A server started with
`--region-group SECRET` publishes `group`, the first 16 digits of the lowercase hex
SHA-512 of `"openstrand-region-group-v1\ntag\n" + SECRET`, in its listing. Another server in the same `region` with the
same tag is a group peer. The tag cannot be reversed to the secret, but it is public: use a long random secret.

Both servers derive the link key of a pair as the first 48 digits of the lowercase hex SHA-512 of
`"openstrand-region-group-v1\nkey\n" + H + "\n" + LOW + "\n" + HIGH`, where `H` is the lowercase hex SHA-512 of the
secret and `LOW` and `HIGH` are the two server IDs in byte order. It needs the secret, so a listed stranger cannot compute it. The directory does not
check the group: it only carries the tag. See the [server's region group](../hosting/openstrand-link.md#region-group).

## Launcher list format

`GET /v1/servers` returns:

```json
{
  "format": 1,
  "time": 1795900000,
  "servers": [
    {
      "format": 1,
      "server_id": "0123456789abcdef",
      "name": "Example server",
      "address": "203.0.113.10",
      "port": 49100,
      "relay_port": 49100,
      "prefix": "public-group",
      "region": "Oceania",
      "preset": "public",
      "version": "v0.2.1",
      "players": 3,
      "capacity": 16,
      "group": "0123456789abcdef",
      "owner_key": "0000000000000000000000000000000000000000000000000000000000000000",
      "last_seen": 1795899970,
      "expires_at": 1795900150
    }
  ]
}
```

`group` is present only for servers in a region group. An empty directory returns `servers: []`. Times are integer Unix seconds on the directory's clock.
Rows sort by server ID. Treat `(owner_key, server_id)` as identity; an expired server ID can be registered by
another key. Heartbeat metadata is host reported; verification proves control and a recent HTTP answer.

The launcher client ([Public servers list](features/public-servers-list.md)) requires `format == 1`, ignores additional
response fields, bounds the response size and row count, and keeps no cached rows (a read is on request).
A client that caches rows discards them once `expires_at <= time + elapsed_monotonic_seconds`. Render all
strings as text. Construct the HTTP base `http://ADDRESS:PORT[/PREFIX]` and UDP endpoint `ADDRESS:RELAY_PORT`.
Read `/coop/policy` at that base and perform the launcher's own ping before offering a join. The directory's
probe does not promise present reachability, a compatible build, membership or a safe server. This list
does not grant the owner key's authority to a player.

Use HTTPS for public list reads via a host-controlled reverse proxy. No directory URL is built into the launcher.
