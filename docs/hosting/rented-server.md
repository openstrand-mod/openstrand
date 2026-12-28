# Hosting on a rented Linux server

How to deploy, configure and administer an OpenStrand server (`openstrand-server`) on a rented Linux VPS, and what data
travels over the network. For server hosts. Server rules: [server-rules.md](server-rules.md); every flag of
`openstrand-server`: [Hosting a group server](group-server.md#running-openstrand-server-directly); the server's calls:
[server-api.md](../reference/server-api.md).

- [Requirements](#requirements)
- [First deployment](#first-deployment)
- [What install.sh configures](#what-installsh-configures)
- [Server rules](#server-rules)
- [Running openstrand-server by hand](#running-openstrand-server-by-hand)
- [Limits per address](#limits-per-address)
- [Administration](#administration)
- [Safety review](#safety-review)
- [Checks](#checks)

## Requirements

- **Server:** Debian 12 or Ubuntu 22.04/24.04 on x86_64, at least 1 GB RAM, a public IPv4 address, and SSH key access
  for `root` or a user with `sudo`.
- **Control machine:** Linux or WSL with `g++` and the static C library (`libc6-dev` on Debian/Ubuntu), `make`, `ssh`,
  `scp`, and `python3` (for checks).

## First deployment

```sh
deploy/vps/deploy.sh root@203.0.113.7
```

Replace `203.0.113.7` with your server's IPv4 address. A host alias from `~/.ssh/config` also works; pass
`--ip ADDRESS` when the alias does not resolve to the public IPv4 address.

`deploy.sh`:

1. Builds a static Linux x86_64 `openstrand-server` (`make -C world linux`, output `world/build/openstrand-server-linux`, no
   runtime shared-library dependencies) and the invite helper (`build/vps-invite`).
2. Copies `openstrand-server`, `install.sh` and `openstrand-admin.sh` into a temporary directory on the server.
3. Runs `install.sh` as root, then removes the temporary directory.
4. Prints the **group invite** (`DSG-...`) containing the server's address, port 49100 and group key.

Send the group invite to players privately: anyone with it can join. Re-running `deploy.sh` updates the server binary
while preserving the world file, group key and owner key.

Options passed through to `install.sh`: `--port 1024..65535`, `--name TEXT` (world display name, up to 12 letters,
default `Alpha`), `--ssh-port N`, `--fail2ban yes`, `--open yes` (a server for everyone: no invite needed, every player finds its jobs in the game,
may publish, bosses in jobs, shoves in hostile matches and shots in [shoot-outs](../players/strandbox.md#shoot-outs) for whoever chose one; kept until `--open no`).

## What install.sh configures

`install.sh` is idempotent: re-running it preserves existing keys and state.

| Component | Configuration |
|---|---|
| System user | `openstrand` (`useradd --system`), no shell, no home directory. |
| Binaries | `/opt/openstrand-server/openstrand-server` (`root`, `0755`) and `/opt/openstrand-server/openstrand-admin` (`root` only), replaced atomically. |
| Data directory | `/var/lib/openstrand-server/` (`0700`, owned by `openstrand`), holding `world.json`; the only writable path for the service. |
| Owner key | `/etc/openstrand-server/owner.key` (`root` only, `0600`); see below. |
| Config file | `/etc/openstrand-server/openstrand-server.conf` (`root` and service); see below. |
| systemd unit | Hardened; see below. `install.sh --print-unit` prints it. |
| Firewall (`ufw`) | Incoming denied except SSH and the server's port, TCP and UDP; see below. |
| OS updates | `unattended-upgrades` enabled with no automatic reboot. |
| Logs (`journald`) | Capped at 200 MB, kept 14 days; they hold player IP addresses ([Safety review](#safety-review)). |
| `fail2ban` | With `--fail2ban yes`: monitors `sshd`, bans for 1 hour after 5 failures. |

- **Owner key:** generated once on the server by `openstrand-server keygen` and never copied off it.
- **Config file:** port, random group key (`1..4294967295`, generated once), display name, owner public key. Every
  value is validated before it reaches the command line.
- **systemd unit:** `Restart=always`, `NoNewPrivileges`, `ProtectSystem=strict`, `ProtectHome`, `PrivateTmp`,
  `PrivateDevices`, `ReadWritePaths=/var/lib/openstrand-server`, no capabilities, IPv4 and Unix sockets only,
  `@system-service` syscalls, `MemoryDenyWriteExecute`, `MemoryMax=512M`, `TasksMax=256`, `LimitNOFILE=1024`.
- **Firewall:** SSH is allowed on the port `sshd` listens on, before the firewall is turned on.
- **A server installed under the earlier name** (`coop-world`, before 2026-11-28): `install.sh` stops and disables the
  `coop-world` unit, moves `/var/lib/coop-world` to `/var/lib/openstrand-server` and `/etc/coop-world` (with
  `coop-world.conf` renamed `openstrand-server.conf`) to `/etc/openstrand-server`, removes the old unit, binary folder,
  journald and fail2ban files and the `coopworld` user. The world, the group's key, the owner's key and therefore the
  invite stay the same. When both an old and a new folder exist it stops before changing anything.

The systemd unit starts `openstrand-server` with:

```sh
openstrand-server --port 49100 --bind 0.0.0.0 --data /var/lib/openstrand-server/world.json --prefix wKEY --relay-port 49100 --relay-key wKEY \
           --policy public --policy-set identity=keys --owner OWNERKEY --name Alpha \
           --max-connections 64 --ip-connections 8 --ip-rate 20 --ip-burst 200 --ip-strikes 30 --ip-block 900 --idle-seconds 10
```

## Server rules

The unit enforces the **Public** preset with **identity keys** (`--policy public --policy-set identity=keys`) at every
start so `identity` cannot be switched off remotely. Under identity keys:

- No player can sign in, build, withdraw or send `HELLO` on the relay under another player's identity; sign-in by path
  name or Steam ticket is refused, and the group key alone is not accepted by the relay.
- The server neither stores nor returns Steam IDs (each player is identified by their launcher's `player.key`).
- Kick and ban operate on a player's key.

The Public preset shares only members' builds after owner review, caps each player at 200 objects, keeps withdrawn
builds as remnants, supports up to 65536 accounts and 1024 concurrent players, and shows each player at most 16 nearby
players. To share builds from everyone without review:

```sh
deploy/vps/admin.sh root@203.0.113.7 policy-set build=everyone accept_offers=auto
```

Any port `1024..65535` works (TCP and UDP on the same number). The `DSG-` group invite carries it. A launcher from an earlier
release joins only `49100..49114`.

## Running openstrand-server by hand

Without the scripts, build the binary with `make -C world linux` and copy `world/build/openstrand-server-linux` to the
server. Whenever `openstrand-server` listens on a public address:

- Set `--prefix` and `--relay-key` to a strong group secret.
- Use `--policy public` and pass `--policy-set identity=keys` at every start, so players authenticate with Ed25519
  player keys instead of unverified Steam tickets or URL names.
- Generate the owner key on the server (`openstrand-server keygen`) and pass its public half to `--owner`.
- Use the same port for TCP and UDP (`1024..65535`; older launchers join only `49100..49114`) if players join with a `DSG-...` group invite.

## Limits per address

A server listening beyond loopback can be reached by anyone who finds its port. The `--prefix` secret keeps strangers
out of the world, not off the TCP port (`world/limits.h`). These flags bound the work per IPv4 address:

```sh
openstrand-server --port 49100 --bind 0.0.0.0 ...
           [--max-connections 32] [--ip-connections 8] [--ip-rate 20] [--ip-burst 200]
           [--ip-strikes 30] [--ip-block 900] [--request-seconds 30] [--idle-seconds 60]
           [--limit-loopback | --no-ip-limits]
```

| Option | Default | Effect |
|---|---|---|
| `--max-connections N` | `32` | Concurrent TCP connections across all addresses; when all are taken, the one idle longest is closed for a new one. |
| `--ip-connections N` | `8` | Concurrent TCP connections per address; more close unanswered (`0`: no cap). |
| `--ip-rate N`, `--ip-burst N` | `20`, `200` | Requests per second per address, and burst; see below. |
| `--ip-strikes N`, `--ip-block S` | `30`, `900` | `404` answers in a minute that block the address for `S` s. |
| `--request-seconds N` | `30` | Seconds from the first byte to a complete request, on any connection. |
| `--idle-seconds N` | `60` | Seconds a kept-alive connection may wait for its next request (1 to 3600). |
| `--limit-loopback` | off | Apply the limits to `127.0.0.0/8` too. |
| `--no-ip-limits` | off | Turn the address connection/rate/unknown-path gate off; account policy limits stay on. |

- **`--ip-rate`:** a request over the rate is answered `429` and its connection closed; `--ip-rate 0` sets no cap.
- **`--ip-strikes`:** `0` never blocks.
- **Framing:** a request head with a header line without a colon, a header name given twice, a `Transfer-Encoding`, or a
  `Content-Length` that is not 1 to 9 digits closes the connection unanswered.

A blocked address's connections close unanswered; the block is logged once. Loopback (`127.0.0.0/8`) is exempt by
default, so local games, the launcher and `openstrand-server call` over SSH are never limited. The address table holds at
most 4096 IPv4 addresses: idle entries are evicted when space is needed, blocked entries never early; when all 4096
are active, new addresses are turned away. The UDP relay port has no per-address rate limit: it drops any datagram
without a valid key or relay token. HELLOs from addresses that are not players yet are checked against the tokens at most
8 at once and 4 a second per address, and 400 at once and 200 a second in all; more are dropped unanswered. Loopback
(127.x, which cannot arrive from the network) is not bounded, so copies and stand-ins on the server's own PC all get in.

The saved [policy settings](server-rules.md#presets-and-settings) also limit each player account to 20 HTTP
requests/s (burst 200), across all addresses, and each address to 10 new accounts per 86400 s window.
Use `--policy-set player_rate=N`, `player_burst=N`, `new_accounts=N` and `account_window=N` to change them.
Returning players can still sign in after the creation cap is reached. Excess requests receive `429`.
Loopback is exempt unless `--limit-loopback` is set. `--no-ip-limits` leaves these account limits active;
`player_rate=0` and `new_accounts=0` disable them separately. Counters reset on restart.

| Protection | Purpose |
|---|---|
| `--ip-connections` | Stops one address from taking all `--max-connections` slots. |
| `429` and close over `--ip-rate` | Drops floods before the request body is read. |
| Idle eviction | Connections that sent nothing cannot keep players out: the one idle longest gives its place. |
| `404` strike block | Stops guessing the `--prefix` (1 in 2^32 for launcher invites) from one address. |
| `--request-seconds` deadline | Cuts off slow-drip senders that hold connections open. |
| Bounded table, sticky blocks | Keeps memory bounded; eviction cannot clear an active block. |

The systemd unit written by `install.sh` raises `--max-connections` to 64 and lowers `--idle-seconds` to 10 (the mod's and launcher's own requests end their connection after the answer; only a kept-alive connection, such as the game's, waits less, and it opens a new one for its next request; not measured in a live group); it keeps the other defaults. The per-address cap is checked before the cap in all, so one address over its share never sends another address's idle connection away.

## Administration

`deploy/vps/admin.sh HOST COMMAND` runs `openstrand-admin` as root over SSH. Owner actions are signed calls to the server on
loopback (`openstrand-server call` using `/etc/openstrand-server/owner.key`), so nothing extra listens on the network and the owner
key never leaves the server. The launcher's **Server owner** window only manages a server running on the same PC.

| Command | Action |
|---|---|
| `status` | Service state, firewall status, player count. |
| `logs [N]`, `follow` | Show the last `N` log lines (default 200) or stream live logs. |
| `restart` | Restart `openstrand-server`; players' games reconnect and their passes are kept. |
| `invite [--ip A.B.C.D]` | Print the current `DSG-...` group invite. |
| `rotate-key [--ip A.B.C.D]` | New group key and its invite; see below. |
| `players` | List every player: id (`zygo_...`), short key, counts, member flag, ban flag. |
| `kick ID` | End the player's session and passes; see below. |
| `ban ID`, `unban ID` | Kick and keep the player out; see below. Stored in `world.json`. |
| `reports`, `done REPORT` | What players reported (F11, then **Del**): about whom or which job, how many say so, and the last chat lines of a player whose words were reported. `done` takes one off the list; after 90 days they go by themselves. |
| `hide-job JOB` | Take a job off this server's list for good; a new version of it does not bring it back. |
| `remove ID` | Delete everything the player built on this server (not a ban). |
| `member ID yes\|no` | Public-preset membership. |
| `review`, `accept OBJECT`, `reject OBJECT`, `accept-player ID` | Build review. |
| `policy`, `policy-set KEY=VALUE...` | Show or change server rules (`identity` cannot be changed). |
| `block-ip A.B.C.D`, `unblock-ip A.B.C.D` | Firewall block for one IPv4 address, all TCP and UDP ports. |
| `backup FILE` | Copy `world.json` to `FILE` on the local machine; see below. |

- **`rotate-key`:** the old invite stops working at once. Players keep their keys, builds and choices; everyone needs
  the new invite.
- **`kick`:** ends the player's game session, sign-in ticket, relay token and notice token at once; they are off the
  relay at the next tick. They can come back by starting again from their launcher.
- **`ban`:** a kick, and while it holds no sign-in, no ticket, no relay token and no launcher call but reading the
  rules (`403`).
- **`backup`:** the file holds the players' keys and passes: keep it private.

Bans follow the player's key. If a banned player generates a new key while still holding the invite, run `rotate-key`
and distribute the new invite only to allowed players.

### Owner calls without the scripts

`openstrand-admin` is built on `openstrand-server`'s own key and call subcommands, which work on any server host:

```sh
openstrand-server keygen --out owner.key
openstrand-server pubkey --key owner.key
openstrand-server call --key owner.key --port 8089 [--prefix SECRET] GET|POST CALL [BODY]
```

- `keygen` creates an Ed25519 key pair, writes the 64-hex-digit secret half to `--out` with mode `0600` (it refuses
  to overwrite an existing file) and prints the public half for `--owner`.
- `pubkey` prints the public half of an existing key file.
- `call` connects to `127.0.0.1` only. It fetches `/coop/policy` for the server's id and clock, signs `CALL` (for
  example `owner/players`, `owner/ban`, `owner/policy`, `dashboard-token` or `ticket`) and prints the response body.
  Exit code `0` for HTTP 200, `3` for any other answer.

## Safety review

This section states what data travels across the network and who can observe it when players are strangers to each
other, as read from `world/`, `core/relay.h` and `launcher/core.cpp`.

### Player data visibility

| Data | Other players | Server owner | Network path observer |
|---|---|---|---|
| Nickname | Nearby players | Yes, and in logs | Yes (plain UDP) |
| Builder name on structures | All players | Yes | Yes |
| Player id and relay id | Yes | Yes | Yes |
| Public key | Yes | Yes | Yes |
| Position, area, animation, gear, carried cargo | Nearby players (up to 16 shown each) | Yes, in memory | Yes |
| Structures, likes | All players (Public: after review) | Yes, in `world.json` | Yes |
| IP address | Never | Yes, kept 14 days | Yes |
| Steam id | Never under identity keys | Received, not stored | Yes |
| Windows username, real name, email, location | Never | Never | Never |

- **Nickname:** chosen in the launcher's Settings, 1–32 characters, default `Porter`; shown over the body and in the
  relay roster.
- **Builder name:** the name the game sends at sign-in; it sends an empty one (observed), so `Porter`.
- **Player id** (`zygo_...`) and **relay id:** both derived from the key; they travel with structures and in relay
  datagrams.
- **Public key** (`ed25519-...`): the game's `lookup` answer carries it with the player's structures; friends exchange
  its short form by hand.
- **IP address:** the relay passes on the server's own record of the sender (its id), and its datagrams have no
  address field; invites carry only the server's address. The server sees addresses on connections and logs each
  relay join.
- **Steam id:** nothing is stored or answered by Steam id (`reverseLookup` of Steam IDs finds no player). Since
  v0.8.1 the players' games send none here either: the proxy takes the Steam session ticket out of the sign-in and blanks the
  Steam ids in friend lookups (`redirect/steam_private.h`). From v0.12.0 the game does not ask Steam for a ticket at all when it plays on a group's server
  (`mod/online.h`, `ownTicket`). A server without player keys still gets the player's Steam id, which is
  his account there, and those of his Steam friends.
- **Windows username, real name, email, location:** never sent by the mod or the launcher.

### Relayed, never direct

In group play (**Join group** with a `DSG-` invite), the launcher sets the
proxy's network policy (`networkPeers`, `enforce`) to the server's address alone. The game cannot open a connection to
another player even if instructed to do so. Nearby players exchange presence only through the relay, which stamps every
datagram with the server's sender record.

Each player's PC talks to the server only. It does not see the other players' IP addresses; the host, who runs the
server, sees every player's address (see [Testing OpenStrand](../players/testers.md)).

### What a stranger can and cannot do

Without the group invite, an external host can reach only the server port:

- Every HTTP path outside the `w<key>` prefix returns `404`; 30 `404` responses in 1 minute block the address for 15
  minutes. Guessing one of 4294967295 keys from a single address takes years; distributed guessing is mitigated with
  `rotate-key`.
- Relay UDP datagrams without a valid relay token receive no response.

With the group invite, a holder:

- **Can** join under a key of their own (up to 65536 accounts), pick any nickname, approach and be seen by other
  players, build (shared after owner review on Public), and like structures.
- **Cannot** impersonate another player, read another player's IP address, reach players who are not nearby, send chat
  while `chat=off` (default on Public; when `chat=on`, all players see messages and the server logs them), or stay
  connected after their key is banned.

The server owner (anyone with SSH access) can see every player's IP address and nickname in the server logs.

### Limits on the rented server

In addition to server-wide limits (65536 accounts, 1024 concurrent relay players, 4000 objects per player, 4 MiB per
HTTP request, relay rate limits), the VPS configuration enforces:

- 8 concurrent connections per IPv4 address, 64 total connections;
- 20 HTTP requests per second per address (burst 200);
- 20 HTTP requests per second per player account across addresses (burst 200);
- 10 new accounts per address per 86400 s window;
- 30 s deadline for a request to arrive (prevents slow-drip connection holding);
- 15-minute block after 30 `404` responses in 1 minute.

Loopback (`127.0.0.1`) is exempt so `openstrand-admin` calls are never blocked.

### Unfixed gaps

- **No TLS or relay encryption.** HTTP and UDP relay traffic travel in cleartext. An observer on the network path can
  read nicknames, positions, chat, keys and tokens, and can reuse an OpenStrand sign-in ticket, session or relay token while it
  remains valid. The game's Steam session ticket is not sent (v0.8.1). Current mitigations: all traffic is
  relayed (no peer IP exposure), identity keys limit tokens to one player for a short lifetime, and Steam IDs are
  neither stored nor served. Wrapping the game's plain HTTP traffic requires TLS support in the mod or proxy
  ([Roadmap](../ROADMAP.md#before-a-public-release)).
- **Account exhaustion.** Each new public key consumes one of the 65536 account slots when first registered;
  `remove` and `ban` do not free slots. The per-address creation cap slows this down; distributed addresses and
  server restarts can still exhaust the slots. Ban abusive keys, run `rotate-key`, and share the new invite only
  with trusted players.
- **Unfiltered nicknames.** Nicknames are free text; remove offensive ones by banning the key.
- **Distributed floods.** One account shares a rate bucket across addresses. Many accounts from many addresses
  remain bounded by the address limits, creation caps and server-wide caps.
- **Unauthenticated UDP parsing.** Every unauthenticated UDP datagram still incurs a parse before being dropped; there
  is no per-address UDP rate limit.
- **14-day server logs.** `journald` retains player IP addresses and nicknames for 14 days.
- **Never run keyless.** On a Friends or Solo server (`identity=none`), accounts are keyed by Steam ID and `lookup`
  returns it in `boundAccount` (`world/world.cpp`), exposing Steam IDs to other players' games. Under `identity=keys`,
  `boundAccount` carries the launcher's public key instead. The systemd unit enforces `identity=keys` on every start
  and `openstrand-admin policy-set` refuses to change it.

## Checks

```sh
make -C deploy/vps check
```

Builds static Linux `openstrand-server`, `coop-swarm` and `build/vps-invite`, syntax-checks the four shell scripts (running
`shellcheck` when installed), and executes `deploy/vps/test_vps.py`: starts the Linux `openstrand-server` on loopback with the
exact command line written by `install.sh` (only bind address, port and data path substituted) and exercises launcher,
game and owner admin flows. Underlying rate-limit and kick/ban protections are tested with mutants in
`make -C world test`.

Deployment and verification records are in [Verification: tools and
releases](../verification/tools.md#rented-linux-server).
