# `world/`: OpenStrand server (`coop-world`)

The OpenStrand server (`coop-world`, to be renamed `openstrand-server`): one program running both the HTTP strand
server and the UDP relay so a group shares one world without contacting the publisher's online service. For
contributors and server hosts.

## Build and test

```sh
make -C world test                  # all unit tests, socket tests, dashboard JS check and mutants
make -C world all                   # Windows executable (build/coop-world.exe)
make -C world linux                 # static x86_64 Linux executable (build/coop-world-linux)
make -C world swarm-test            # 30-player in-process group-feature stress test
```

`mod/swarm.cpp` (`make -C mod build/coop-swarm`) runs stand-in players against a live relay; options and measurements
are in [Server verification](../docs/verification/server.md#stand-in-swarm-tool-coop-swarm).

## Documentation

| Document | Audience | Contents |
|---|---|---|
| [Hosting a group server](../docs/hosting/group-server.md) | Server hosts | Hosting from the launcher, CLI and relay flags, manual `mod.json` setup |
| [Hosting on a rented Linux server](../docs/hosting/rented-server.md) | Server hosts | Static Linux build, per-address limits, SSH administration (`keygen`, `pubkey`, `call`) |
| [Server rules and policy](../docs/hosting/server-rules.md) | Server hosts | Presets, all policy settings, player choices, review, withdrawal, player keys, kick/ban, curation |
| [OpenStrand link](../docs/hosting/openstrand-link.md) | Server hosts | Linking servers: filters, file export/import, live links, presence, events, signals, fights |
| [Server administration and dashboard](../docs/hosting/administration.md) | Server hosts | Owner actions, live web dashboard, player statistics, rankings, logs and crash dumps |
| [Server API and relay reference](../docs/reference/server-api.md) | Engineering reference | Complete HTTP gateway, `/coop/*` API, identity signing, UDP relay, link protocol, `world.json` format |
| [Server verification](../docs/verification/server.md) | Contributors | Live checks, test suites, mutant lists, benchmarks and open verification items |

## Where sections moved

Source comments and older documents cite section titles that previously lived in this file:

| Previous section | New location |
|---|---|
| Run | [Hosting a group server](../docs/hosting/group-server.md#running-coop-world-directly) |
| What it speaks, Limits per address, An object's own id | [Server API reference](../docs/reference/server-api.md#game-gateway-http-api), [Rented server](../docs/hosting/rented-server.md#limits-per-address) |
| Roads paved together, Lost cargo, Wasted cargo, Footpaths walked together, Shared lockers, Strand contracts, Zipline networks | [Server API reference](../docs/reference/server-api.md#game-gateway-http-api) |
| The relay, Broadcast mode, How many players one player sees, The fight channel, Bug marks, Pings and likes, MULEs in the same place, Proximity voice chat, BT struggle assistance signals | [Server API reference](../docs/reference/server-api.md#relay-udp-protocol) |
| A swarm of stand-in players, Many players at once, Tests, Not done | [Server verification](../docs/verification/server.md) |
| Linked servers, Builder names, Presence across linked servers, World events across a link, Pings and likes across a link, Fights across a direct link | [OpenStrand link](../docs/hosting/openstrand-link.md), [Server API reference](../docs/reference/server-api.md#openstrand-link-protocol) |
| Server policy, The players' choices, Review, Withdrawal, The owner removes a player's objects, Which objects a game is handed | [Server rules and policy](../docs/hosting/server-rules.md), [Server API reference](../docs/reference/server-api.md#object-curation-and-server-world-tagging) |
| Players on the map, Map markers shared, A world that is the server's, What others build at once, Signs at once, What happens to the world's enemies, Cargo set down, Vehicles left, Orders taken together, Cargo handed over, Materials and repairs, Deliveries made together, Timefall wear, Text chat, The launcher's API, What the game is told, Route challenges, Collections, Voidout crater events, Delivery board, Player colours | [Server API reference](../docs/reference/server-api.md#launcher-owner-and-mod-http-api) |
| Identity, Kick and ban, Administration over SSH | [Server rules and policy](../docs/hosting/server-rules.md#player-keys), [Rented server](../docs/hosting/rented-server.md#administration-over-ssh), [Server API reference](../docs/reference/server-api.md#identity-keys-and-request-signing) |
| Session diagnostics, Player statistics, Rankings, Live web dashboard | [Server administration](../docs/hosting/administration.md), [Server API reference](../docs/reference/server-api.md#launcher-owner-and-mod-http-api) |
| <a id="travel-to-another-player"></a>Travel to another player | [Server rules](../docs/hosting/server-rules.md#presets-and-settings), [Server API reference](../docs/reference/server-api.md#chat-map-pins-travel-board-colours-and-statistics) |
