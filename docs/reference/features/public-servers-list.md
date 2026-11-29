# Public servers list

How the launcher's **Public servers** list reads a server directory, pings each server and joins one. Engineering
reference. Paths are relative to the repository root. The player's view:
[Joining a public server](../../players/launcher.md#joining-a-public-server). Status:
[STATUS.md](../../../STATUS.md#public-servers-list).

- [What the launcher does](#what-the-launcher-does)
- [Setting](#setting)
- [Validating the list](#validating-the-list)
- [Ping](#ping)
- [Joining](#joining)
- [Quick join](#quick-join)
- [What is sent](#what-is-sent)
- [Code and tests](#code-and-tests)

## What the launcher does

**Play** has a fourth choice, **Public servers**. With a directory address set, choosing it (and **Refresh**) runs one
background job:

1. `GET ADDRESS/v1/servers` on the directory ([list format](../server-directory.md#launcher-list-format)).
2. The list is validated; invalid, expired and repeated rows are dropped.
3. The launcher pings the first 64 servers, 8 at a time, and sorts them nearest first. Servers that did not answer
   come last.
4. The list box shows name, region, players and capacity, preset, version and ping. **Join selected server** is enabled
   for a server that answered and is not full.
5. The **Region** drop-down offers the regions the list names (every valid row, not only the 64 pinged), once each, by
   name. It starts on the player's last choice when still listed, else on the region of the nearest server that answered.
   **Join the best server in this region** is the [quick join](#quick-join).

The list is read only on request: when the choice is first made with an address set, and on **Refresh**. Nothing is
cached or refreshed in the background, so players and ping are as of that read. The directory's counts
are host reported.

## Setting

| Key | Default | Meaning |
|---|---|---|
| `directory` | empty | `http://` or `https://`, a host name or numeric IPv4 address, an optional port and path, and nothing else (no user name, query or fragment). Written when **Refresh** accepts the address typed on the Play page. |

No address is built in. With none set, the page says to enter one and **Refresh** does nothing else. A directory
operator publishes the address to give players; use HTTPS ([hosting guide](../../hosting/server-directory.md)).

The request has no redirects, cookies or credentials, accepts at most 1 MiB, and requires status `200`. A refusal, a
timeout or an unreadable answer shows one sentence on the page and an empty list.

## Validating the list

The directory is untrusted: any host reported field can be hostile. `parseList` (`launcher/publiclist.cpp`) accepts:

- the answer: a JSON object with `format` 1, an integer `time` and a `servers` array of at most 1024 rows
  (the directory's own cap). Additional fields are ignored. Anything else fails the whole list.
- a row: the 12 fields of a heartbeat with the directory's limits (`server_id` 16 hex digits; `name` 1 to 64, `region`
  1 to 32, `version` 1 to 64 bytes of UTF-8 without control characters; `address` a public numeric IPv4 address; ports 1
  to 65535; `prefix` empty or at most 64 letters, digits, `-` and `_`; `preset` `friends`, `solo` or `public`;
  `capacity` 1 to 4096; `players` 0 to `capacity`), plus `owner_key` (64 hex digits) and integer `last_seen` and
  `expires_at`. A repeated key makes the row invalid. A row that fails is dropped, never corrected.
- a live row: `expires_at` after the list's `time`.
- a unique row: a later row with an earlier row's `server_id`, or address, port and prefix, is dropped.

`publiclist_test` checks the row rules against the directory's own `directory::listing` on a corpus of field values.
Loopback, private, shared, documentation, multicast and reserved addresses are refused, so a directory cannot make the
launcher send requests to the player's own PC or network.

## Ping

For each server the launcher asks `GET /PREFIX/coop/policy` at the listed address and HTTP port, over plain HTTP,
with 2 s per step, 4 s for the whole exchange and 64 KiB at most. The server is reached when the answer is a valid
rules document whose `server` equals the listed `server_id`; an address that answers as another server is not that
listing. The ping is the time to the answer, 1 ms at least and 9999 ms at most.

The rules request is the cheapest request every server offers; the relay's UDP port is not probed. The ping does not
test the relay or whether the server accepts this player.

Order: reached servers by ping, then by name and id; servers without an answer last, by name and id.

## Joining

**Join selected server** builds the join session from the player's own session and one server:

| Set from the listing | From the player, unchanged |
|---|---|
| address, HTTP port, relay port, prefix, and a session number made from the first 8 digits of `server_id` | name, colour, local port, player number, every setting and choice, keys |

The session uses the group-join path of an invite ([launcher.md](../launcher.md#group-play-on-an-openstrand-server)):
the server's rules and the player's two choices are shown before the game starts, the network policy lists the server's
address only, and a server with player keys gives the launcher a ticket and relay token. The relay key is the prefix
unless a token replaces it (the server's default; a prefix longer than 32 characters or empty needs player keys).
`online_server` has no empty path part for a server without a prefix.

Nothing from the listing reaches any other setting. A server that did not answer, or is full, is not joined; a listing
that fails the address and port checks again at join time is not joined.

## Quick join

**Join the best server in this region** asks the directory which server of the chosen region a new player should join
([placement](../server-directory.md#placement), [several servers per region](region-scaling.md)) and joins it. It is
one background job, like **Refresh**, and runs after a list has been read (the regions come from it):

1. `GET ADDRESS/v1/place?region=REGION&version=VERSION`, with the region percent-encoded and `VERSION` this launcher's own
   release (`COOP_VERSION`, the release tag: servers advertise the release they run, so only servers of exactly this
   release are placed). No preset is asked for: the page lists every preset, as the list does. The directory sees this
   PC's address, as with any request.
2. The answer is untrusted exactly as the list is (`parsePlace`, at most 16 KiB). It must be a JSON object with `format`
   1, an integer `time`, the `region` that was asked for, and `server`: `null` (nothing has a free place: one sentence
   says so) or a row that passes every row rule of the list, is live at `time`, and names the region and the version
   asked for. A server of another region or version, an expired or invalid row, or a private or loopback address is
   refused; nothing is repaired.
3. The one server is pinged like a listed one (`GET /PREFIX/coop/policy`, same limits) and must answer with its own
   `server_id`. A server that did not answer, or is full, is refused with the same sentences as in the list.
4. `join` builds the session exactly as for a row: the address, ports and prefix of the listing and nothing else. The
   server's rules and the player's two choices are shown before the game starts, as for any group server.

The directory's pick is a recommendation: it does not decide what the launcher accepts. A refusal leaves the page as it
was, with a sentence; choosing a server from the list still works. The directory keeps a returning peer on the server it
placed for 120 s, so asking again soon gives the same server.

## What is sent

| To | What |
|---|---|
| The directory | One `GET /v1/servers`. No identity, key or name. A quick join: one `GET /v1/place` with the region and this launcher's release. |
| Each listed server | One `GET /PREFIX/coop/policy`, unsigned. The server sees this PC's address. A quick join pings only the placed server. |

The launcher sends nothing when no address is set. Pinging contacts every listed server, so the list's addresses are
public by construction: private ones are never pinged.

## Code and tests

| File | Holds |
|---|---|
| `launcher/publiclist.h`, `launcher/publiclist.cpp` | Portable core: address setting, list parsing and validation, ping, order, join session. Mutants `MUTANT_PUBLIST_*`. |
| `launcher/publiclist_win.h` | WinHTTP GET and the parallel pings. Not run by an automated test. |
| `launcher/main.cpp` | The Play page controls, the background jobs (list, quick join) and the region drop-down. |
| `launcher/core.cpp`, `launcher/core.h` | `Session::listed`: the listed ports and prefix used by `worldPort`, `relayPort`, `worldPrefix`. |
| `launcher/strand.cpp` | `transport` with a total deadline and an answer limit, for a server that is not trusted. |

```sh
make -C launcher publiclist-test          # both parts below
make -C launcher publiclist-unit-test     # game-free test and 28 mutants
make -C launcher publiclist-socket-test   # real openstrand-directory and openstrand-server
```

The unit test covers the address setting, the list rules (against the directory's check), the fetch with a stand-in
network, the ping and order, the join session and its config, and two hostile servers (one that drips its answer and
one that sends far too much), and the quick join: the request URL, the regions and their default, every refusal of the
placement answer, and the whole sequence against stand-ins. The socket test starts a directory and a server that
publishes to it, reads the list through the core's fetch, pings the server, builds the join and reads the server's rules
at the address the game would use; then it starts two more servers (two in one region, one in another) and checks
that the quick join in each region joins the server the directory places (the lowest server ID of two equally empty
ones; the rules read at the joined address name that server), and that a version nobody runs or a region nobody listed
places nothing; finally it stops the placed server and checks that its stale listing is not offered, neither in the
list nor by a quick join the directory still places on it.
