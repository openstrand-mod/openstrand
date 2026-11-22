# Hosting on a rented Linux server

How to run an OpenStrand server (`coop-world`) on a Linux machine reachable over the internet, apply per-address
limits, and administer it over SSH. For server hosts.

For the automated deployment scripts (`deploy.sh`, `install.sh`, `admin.sh`), systemd hardening unit, firewall setup
and safety review, see [deploy/vps/README.md](../../deploy/vps/README.md).

- [Building the static Linux binary](#building-the-static-linux-binary)
- [Recommended public server flags](#recommended-public-server-flags)
- [Limits per address](#limits-per-address)
- [Administration over SSH](#administration-over-ssh)
- [Security notes](#security-notes)

## Building the static Linux binary

Build a static x86_64 Linux executable from the repository root:

```sh
make -C world linux
```

This produces `world/build/coop-world-linux` with no runtime shared-library dependencies, suitable for Debian 12 and
Ubuntu 22.04 or 24.04.

## Recommended public server flags

Whenever `coop-world` listens on a public address:

- Set `--prefix` and `--relay-key` to a strong group secret.
- Use `--policy public` and pass `--policy-set identity=keys` at every start so players authenticate with Ed25519
  player keys instead of unverified Steam tickets or URL names.
- Generate the owner key on the server (`coop-world keygen`) and pass its public hex string to `--owner`.
- Use a port in `49100..49114` (same port for TCP and UDP) if players join via a `DSG-...` group invite.

All core and relay flags are listed in [Hosting a group server](group-server.md#running-coop-world-directly).

## Limits per address

A server listening beyond loopback can be reached by anyone who finds its port. The `--prefix` secret keeps strangers
out of the world, not off the TCP port (`world/limits.h`). These flags bound work per IPv4 address:

```sh
coop-world --port 49100 --bind 0.0.0.0 ...
           [--max-connections 32] [--ip-connections 8] [--ip-rate 20] [--ip-burst 200]
           [--ip-strikes 30] [--ip-block 900] [--request-seconds 30]
           [--limit-loopback | --no-ip-limits]
```

| Option | Default | Effect |
|---|---|---|
| `--max-connections N` | `32` | Total concurrent TCP connections across all addresses. |
| `--ip-connections N` | `8` | Concurrent TCP connections per IPv4 address; excess connections close unanswered (`0` = no cap). |
| `--ip-rate N`, `--ip-burst N` | `20`, `200` | Requests per second per address and burst tokens; excess requests receive `429` and close (`--ip-rate 0` = no cap). |
| `--ip-strikes N`, `--ip-block S` | `30`, `900` | Number of `404` answers within one minute that block the address for `S` seconds (connections close unanswered; logged once; `0` = never block). |
| `--request-seconds N` | `30` | Maximum seconds from first byte to complete request on any connection. |
| `--limit-loopback` | off | Apply per-address limits to `127.0.0.0/8` as well. |
| `--no-ip-limits` | off | Disable all per-address limits. |

Loopback (`127.0.0.0/8`) is exempt by default so local games, the launcher and SSH `coop-world call` commands are never
rate-limited.

The address table holds at most 4096 IPv4 addresses. Idle entries are evicted when space is needed; blocked entries are
never evicted early. When all 4096 entries are active, new addresses are turned away.

The UDP relay port has no per-address rate limit because it silently drops any datagram without a valid key or relay
token.

| Protection | Purpose |
|---|---|
| `--ip-connections` per address | Stops one address from consuming all `--max-connections` slots. |
| `429` and close over `--ip-rate` | Drops floods before parsing or handling the request. |
| `404` strike block | Prevents guessing the `--prefix` (1 in 2^32 for launcher invites) from one address. |
| `--request-seconds` deadline | Cuts off slow-drip senders so they cannot hold connections open. |
| Bounded table, sticky blocks | Keeps memory bounded without allowing eviction to clear an active block. |

## Administration over SSH

When the server owner does not run the launcher on the server host, manage the running server over SSH using
`coop-world`'s built-in key and call subcommands:

```sh
coop-world keygen --out owner.key
coop-world pubkey --key owner.key
coop-world call --key owner.key --port 8089 [--prefix SECRET] GET|POST CALL [BODY]
```

- `keygen` creates an Ed25519 key pair, writes the 64-hex-digit secret half to `--out` with mode `0600` (refusing to
  overwrite an existing file), and prints the public half for `--owner`.
- `pubkey` prints the public half of an existing key file.
- `call` connects to `127.0.0.1` only. It fetches `/coop/policy` to read the server ID and clock, signs `CALL` (for
  example `owner/players`, `owner/ban`, `owner/policy`, `dashboard-token` or `ticket`), and prints the response body.
  Exit code `0` for HTTP 200, `3` for any other response.

`deploy/vps/coop-admin.sh` wraps `coop-world call` with common administrative commands
([deploy/vps/README.md](../../deploy/vps/README.md#administration)).

## Security notes

- HTTP and UDP traffic travel in the clear. Anyone on the network path can read player names, positions, public keys,
  sign-in tickets, session tokens, relay tokens and the Steam session ticket sent during game sign-in.
- Under `identity=keys`, the server does not store or return Steam IDs, and sign-in tickets and relay tokens are
  short-lived and bound to one player key. Never run a public internet server with `identity=none`.
- Full data-exposure tables and known gaps are in [deploy/vps/README.md](../../deploy/vps/README.md#safety-review) and
  [Server rules and policy](server-rules.md#player-keys).
