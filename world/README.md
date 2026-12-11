# `world/`: OpenStrand server (`openstrand-server`)

The OpenStrand server (`openstrand-server`): one program running both the HTTP strand
server and the UDP relay so a group shares one world without contacting the publisher's online service. For
contributors and server hosts.

## Build and test

```sh
make -C world test                  # all unit tests, socket tests, dashboard JS check and mutants
make -C world all                   # Windows executable (build/openstrand-server.exe)
make -C world linux                 # static x86_64 Linux executable (build/openstrand-server-linux)
make -C world swarm-test            # 30-player in-process group-feature stress test
make -C world directory-test        # directory protocol protections and mutants, no sockets
make -C world directory-socket-test # directory registration, placement and region group with real servers, no game
make -C world region-link-test      # presence links added while running (a region's servers), with mutants through test_mutants.py
make -C world wtest-sealed-test        # the version 4 adapter over the dispatcher and relay, no socket
make -C world wtest-sealed-socket-test # two sealed peers and a legacy listener over real loopback UDP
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
| [Server directory hosting](../docs/hosting/server-directory.md) | Server hosts | Opt-in signed registration and the separate directory service |
| [Testing](../docs/contributing/testing.md#server-world) | Contributors | What each game-free suite of the server checks, and its mutants |
| [Server verification](../docs/verification/server.md) | Contributors | Live checks, test suites, mutant lists, benchmarks and open verification items |

## Where sections moved

Source comments cite section titles of this file's earlier version. Each former section and where it is now:

| Former section | Now in |
|---|---|
| <a id="run"></a>Run | [group-server.md](../docs/hosting/group-server.md#running-openstrand-server-directly) |
| <a id="what-it-speaks"></a>What it speaks | [server-api.md](../docs/reference/server-api.md#game-gateway-http-api) |
| <a id="limits-per-address"></a>Limits per address | [rented-server.md](../docs/hosting/rented-server.md#limits-per-address) |
| <a id="an-objects-own-id"></a>An object's own id | [server-api.md](../docs/reference/server-api.md#an-objects-own-id) |
| <a id="roads-paved-together"></a>Roads paved together | [server-api.md](../docs/reference/server-api.md#roads-paved-together) |
| <a id="lost-cargo"></a>Lost cargo | [server-api.md](../docs/reference/server-api.md#lost-cargo) |
| <a id="wasted-cargo"></a>Wasted cargo | [server-api.md](../docs/reference/server-api.md#wasted-cargo) |
| <a id="footpaths-walked-together"></a>Footpaths walked together | [server-api.md](../docs/reference/server-api.md#footpaths-walked-together) |
| <a id="the-relay---relay-port"></a>The relay (`--relay-port`) | [server-api.md](../docs/reference/server-api.md#relay-udp-protocol) |
| <a id="broadcast-mode---broadcast-"></a>Broadcast mode (`--broadcast-*`) | [server-api.md](../docs/reference/server-api.md#broadcast-mode) |
| <a id="how-many-players-one-player-sees"></a>How many players one player sees | [server-api.md](../docs/reference/server-api.md#near-cap-selection-and-viewer-choice) |
| <a id="the-fight-channel---fight-visitors"></a>The fight channel (`--fight-visitors`) | [server-api.md](../docs/reference/server-api.md#fight-channel) |
| <a id="bug-marks-f2"></a>Bug marks (F2) | [server-api.md](../docs/reference/server-api.md#bug-marks) |
| <a id="pings-and-likes"></a>Pings and likes | [server-api.md](../docs/reference/server-api.md#signals-pings-likes-quick-chat-rescue-carry-scans-races-struggle-assist) |
| <a id="mules-in-the-same-place"></a>MULEs in the same place | [server-api.md](../docs/reference/server-api.md#mule-steering) |
| <a id="enemy-animation-act"></a>Enemy animation (ACT) | [server-api.md](../docs/reference/server-api.md#enemy-animation-act), [wire-protocol.md](../docs/reference/wire-protocol.md#enemy-animation-act) |
| <a id="a-swarm-of-stand-in-players-coop-swarm"></a>A swarm of stand-in players (`coop-swarm`) | [server.md](../docs/verification/server.md#stand-in-swarm-tool-coop-swarm) |
| <a id="linked-servers"></a>Linked servers | [openstrand-link.md](../docs/hosting/openstrand-link.md) |
| <a id="what-travels-and-the-filters"></a>What travels, and the filters | [openstrand-link.md](../docs/hosting/openstrand-link.md#what-travels-and-filter-syntax) |
| <a id="where-an-object-is-from"></a>Where an object is from | [server-api.md](../docs/reference/server-api.md#object-origin-id-remapping-and-builder-names) |
| <a id="builder-names"></a>Builder names | [openstrand-link.md](../docs/hosting/openstrand-link.md#builder-names-across-linked-servers) |
| <a id="through-a-file"></a>Through a file | [openstrand-link.md](../docs/hosting/openstrand-link.md#sharing-through-a-file) |
| <a id="a-live-link"></a>A live link | [openstrand-link.md](../docs/hosting/openstrand-link.md#live-links-for-structures) |
| <a id="no-loops"></a>No loops | [openstrand-link.md](../docs/hosting/openstrand-link.md#loop-prevention) |
| <a id="what-is-not-protected"></a>What is not protected | [openstrand-link.md](../docs/hosting/openstrand-link.md#security-and-limits) |
| <a id="presence-across-linked-servers---link-presence"></a>Presence across linked servers (`--link-presence`) | [openstrand-link.md](../docs/hosting/openstrand-link.md#presence-across-linked-servers) |
| <a id="world-events-across-a-link---link-events-export---link-events-import"></a>World events across a link (`--link-events-export`, `--link-events-import`) | [openstrand-link.md](../docs/hosting/openstrand-link.md#world-events-across-linked-servers) |
| <a id="pings-and-likes-across-a-link---link-signals"></a>Pings and likes across a link (`--link-signals`) | [openstrand-link.md](../docs/hosting/openstrand-link.md#pings-likes-and-fights-across-linked-servers) |
| <a id="not-done-linked-servers"></a>Not done (linked servers) | [openstrand-link.md](../docs/hosting/openstrand-link.md#security-and-limits) |
| <a id="server-policy"></a>Server policy | [server-rules.md](../docs/hosting/server-rules.md) |
| <a id="presets-and-settings"></a>Presets and settings | [server-rules.md](../docs/hosting/server-rules.md#presets-and-settings) |
| <a id="the-players-choices"></a>The players' choices | [server-rules.md](../docs/hosting/server-rules.md#player-choices) |
| <a id="review"></a>Review | [server-rules.md](../docs/hosting/server-rules.md#reviewing-uploads) |
| <a id="withdrawal"></a>Withdrawal | [server-rules.md](../docs/hosting/server-rules.md#withdrawal-and-remnants) |
| <a id="the-owner-removes-a-players-objects"></a>The owner removes a player's objects | [server-rules.md](../docs/hosting/server-rules.md#removing-a-players-objects) |
| <a id="players-on-the-map"></a>Players on the map | [server-api.md](../docs/reference/server-api.md#chat-map-pins-travel-board-colours-and-statistics) |
| <a id="map-markers-shared"></a>Map markers shared | [server-api.md](../docs/reference/server-api.md#chat-map-pins-travel-board-colours-and-statistics) |
| <a id="a-world-that-is-the-servers"></a>A world that is the server's | [server-api.md](../docs/reference/server-api.md#object-curation-and-server-world-tagging) |
| <a id="what-others-build-at-once"></a>What others build, at once | [server-api.md](../docs/reference/server-api.md#notice-token-and-mod-endpoints) |
| <a id="signs-at-once"></a>Signs, at once | [server-api.md](../docs/reference/server-api.md#notice-token-and-mod-endpoints) |
| <a id="what-happens-to-the-worlds-enemies"></a>What happens to the world's enemies | [server-api.md](../docs/reference/server-api.md#world-events) |
| <a id="cargo-set-down-for-the-others"></a>Cargo set down for the others | [server-api.md](../docs/reference/server-api.md#cargo-vehicles-hand-overs-and-deliveries) |
| <a id="vehicles-left-for-the-others"></a>Vehicles left for the others | [server-api.md](../docs/reference/server-api.md#cargo-vehicles-hand-overs-and-deliveries) |
| <a id="orders-taken-together"></a>Orders taken together | [server-api.md](../docs/reference/server-api.md#world-events) |
| <a id="cargo-handed-over"></a>Cargo handed over | [server-api.md](../docs/reference/server-api.md#cargo-vehicles-hand-overs-and-deliveries) |
| <a id="shared-lockers"></a>Shared lockers | [server-api.md](../docs/reference/server-api.md#shared-lockers) |
| <a id="materials-and-repairs-on-shared-structures"></a>Materials and repairs on shared structures | [server-api.md](../docs/reference/server-api.md#world-events) |
| <a id="deliveries-made-together"></a>Deliveries made together | [server-api.md](../docs/reference/server-api.md#cargo-vehicles-hand-overs-and-deliveries) |
| <a id="timefall-wear-kept-in-step"></a>Timefall wear kept in step | [server-api.md](../docs/reference/server-api.md#world-events) |
| <a id="order-timers-kept-in-step"></a>Order timers kept in step | [server-api.md](../docs/reference/server-api.md#world-events) |
| <a id="story-cutscene-plans-and-steps"></a>Story cutscene plans and mission steps | [server-api.md](../docs/reference/server-api.md#world-events) |
| <a id="text-chat"></a>Text chat | [server-api.md](../docs/reference/server-api.md#chat-map-pins-travel-board-colours-and-statistics) |
| <a id="the-launchers-api"></a>The launcher's API | [server-api.md](../docs/reference/server-api.md#launcher-api) |
| <a id="what-the-game-is-told"></a>What the game is told | [server-api.md](../docs/reference/server-api.md#notice-token-and-mod-endpoints) |
| <a id="not-built-server-policy"></a>Not built (server policy) | [server-rules.md](../docs/hosting/server-rules.md#limits-and-gaps) |
| <a id="route-challenges-coopchallenge"></a>Route challenges (`/coop/challenge*`) | [route-challenges.md](../docs/reference/features/route-challenges.md#server-api) |
| <a id="collections"></a>Collections | [collections.md](../docs/reference/features/collections.md) |
| <a id="identity"></a>Identity | [server-api.md](../docs/reference/server-api.md#identity-keys-and-request-signing) |
| <a id="kick-and-ban"></a>Kick and ban | [server-rules.md](../docs/hosting/server-rules.md#kick-and-ban) |
| <a id="administration-over-ssh"></a>Administration over SSH | [rented-server.md](../docs/hosting/rented-server.md#owner-calls-without-the-scripts) |
| <a id="which-objects-a-game-is-handed"></a>Which objects a game is handed | [server-rules.md](../docs/hosting/server-rules.md#which-objects-a-game-receives) |
| <a id="strand-contracts"></a>Strand contracts | [server-api.md](../docs/reference/server-api.md#strand-contracts) |
| <a id="zipline-networks-across-players"></a>Zipline networks across players | [server-api.md](../docs/reference/server-api.md#world-events) |
| <a id="many-players-at-once-make-swarm-test"></a>Many players at once (`make swarm-test`) | [testing.md](../docs/contributing/testing.md#server-world) |
| <a id="tests"></a>Tests | [testing.md](../docs/contributing/testing.md#server-world) |
| <a id="not-done"></a>Not done | [server.md](../docs/verification/server.md#open-checks-and-unknowns) |
| <a id="session-diagnostics"></a>Session diagnostics | [administration.md](../docs/hosting/administration.md#logs-and-session-diagnostics) |
| <a id="player-statistics"></a>Player statistics | [administration.md](../docs/hosting/administration.md#player-statistics) |
| <a id="rankings"></a>Rankings | [administration.md](../docs/hosting/administration.md#rankings) |
| <a id="live-web-dashboard"></a>Live web dashboard | [administration.md](../docs/hosting/administration.md#live-web-dashboard) |
| <a id="proximity-voice-chat"></a>Proximity voice chat | [server-api.md](../docs/reference/server-api.md#proximity-voice-chat) |
| <a id="travel-to-another-player"></a>Travel to another player | [server-api.md](../docs/reference/server-api.md#chat-map-pins-travel-board-colours-and-statistics) |
| <a id="voidout-crater-events"></a>Voidout crater events | [server-api.md](../docs/reference/server-api.md#world-events) |
| <a id="delivery-board"></a>Delivery board | [server-api.md](../docs/reference/server-api.md#chat-map-pins-travel-board-colours-and-statistics) |
| <a id="player-colours-i5-game-free-foundation"></a>Player colours | [server-api.md](../docs/reference/server-api.md#chat-map-pins-travel-board-colours-and-statistics) |
| <a id="fights-across-a-direct-link---link-fights"></a>Fights across a direct link (`--link-fights`) | [server-api.md](../docs/reference/server-api.md#link-fights-and-hand-off---link-fights) |
| <a id="bt-struggle-assistance-signals"></a>BT struggle assistance signals | [server-api.md](../docs/reference/server-api.md#signals-pings-likes-quick-chat-rescue-carry-scans-races-struggle-assist) |
| <a id="jobs-coopjob"></a>Jobs (`/coop/job*`) | [server-api.md](../docs/reference/server-api.md#jobs-coopjob); policy in [server-rules.md](../docs/hosting/server-rules.md#presets-and-settings); design in [jobs.md](../docs/reference/features/jobs.md) |
