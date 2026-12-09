# Link statistics and connection help

What the game says about its link to a group server, in the log and to the player. The rules are pure code in
`core/netstats.h` (tested without a game by `make -C core netstats-test`); the mod only feeds them counters and the clock.

Idea from Stranded Together (its `net_stats_rules.hpp`: rates, a stats line, plain reject text, "connecting too long");
written again here for the relay's own traffic.

## The `NET stats` line

Every 10 s (the `RELAY` status interval) the mod log gets one line after the `RELAY` status line:

    NET stats 10s: online, near 1, rtt 12 ms, clock offset -6 ms; sent 0.4 KB/s (presence 0.4, mules 0.0, enemies 0.0),
    received 0.3 KB/s (presence 0.3, mules 0.0, enemies 0.0); refused 0.0/s, unreadable 0.0/s

- Rates are bytes per second over the window between two lines (1 KB = 1024 bytes, one decimal, cut).
- Three kinds of traffic: presence (everything that is not one of the others), mules (STEER and STEERED), enemies (ACT and ACTED).
- `refused` is entries the player's side refused (order, time, motion, teleport rate); `unreadable` is datagrams or entries that did not decode.
- A counter that goes down (a new session) reads as 0 for that window, never as a huge number.

## Refusals in words

When the server refuses a player the log says why and the player gets a notice once per refusal:

| Server | Words |
|---|---|
| full | The server is full: it has no room for another player. Try again later, or ask the host to raise the limit. |
| player number in use | Another game is already signed in to this server as you. Close the other game, or wait a minute, then start again. |
| other build | The server wants a different version of OpenStrand than yours. Update to the version the host runs. |

## The link-state file and the checklist

While a relay address is set the game writes `link-state.txt` in its mod folder (`redirect-data\mod\`) every status interval and
whenever the state changes: `state` (`connecting`, `online`, `refused`), `seconds` in that state, `updated` (unix seconds) and
`reason`. The launcher reads it every 3 s while the game runs and ignores one older than 40 s, so a game that ended or hung shows nothing.

- `refused`: the Play page's status shows the refusal in words (above).
- `connecting` for 60 s or more: the Play page shows a numbered checklist (a fresh invite, the host's server and firewall, port forwarding or a VPN, your own firewall, Play solo to separate the server from the game).

Nothing here sends anything anywhere: it is the game's own log and a file beside it.

## Tests

`core/tests/netstats.cpp` with six mutants (`NETSTATS_REST`, `NETSTATS_WRAP`, `NETSTATS_STALE`, `NETSTATS_REFUSAL`, `NETSTATS_PARSE`, `NETSTATS_SLOW`).
