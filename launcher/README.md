# launcher: Windows launcher (`openstrand.exe`)

Native Win32/C++17 launcher for OpenStrand: Play, Saves, Challenges, Jobs, Settings and About tabs, group server hosting and
joining, player keys, Server owner controls, test saves, proximity voice chat, diagnostics export and Setup install
logic. For contributors.

## Build and test

```sh
make -C launcher all
make -C launcher test
make -C launcher voice-test
make -C launcher challenges-test
make -C launcher jobboard-test
make -C launcher update-test
make -C launcher publiclist-test
make -C launcher padnav-test
```

## Updates

`update.h` and `update.cpp` hold the update check: version precedence, the release list, the choice, the daily limit,
the checksum file and the download over a `Fetch` function. `update_win.h` supplies the WinHTTP `Fetch` and the
background thread; `main.cpp` binds them to the **About** controls. `update-test` runs without a network and kills 18
mutants. See [Automatic updates](../docs/reference/features/auto-updates.md).

## Public servers list

`publiclist.h` and `publiclist.cpp` hold the portable core: the directory address setting, the list and its validation
(the directory's own limits), the ping, the order and the join session. `publiclist_win.h` supplies the WinHTTP request
and the parallel pings; `main.cpp` binds them to the **Public servers** choice on **Play**. `Session::listed` carries a
listed server's ports and prefix through `worldPort`, `relayPort` and `worldPrefix`. `publiclist-test` runs without a
network, checks the row rules against `directory/protocol.cpp` and kills 18 mutants; `publiclist-socket-test` runs a
real directory and server. See [Public servers list](../docs/reference/features/public-servers-list.md).

## Controller navigation

`padnav.h` and `padnav.cpp` hold the portable core: the pad mapping and repeat timing, the page order, the focus
movement over control rectangles, what each button does in each scene and the on-screen keyboard. `padnav_win.h`
(XInput loaded by name, control queries, the focus frame) and the `pad*` functions in `main.cpp` are the thin Windows
glue, compiled with the launcher and not run by any automated test. `padnav-test` runs without a window and kills 17
mutants. See [Controller navigation](../docs/reference/features/launcher-controller.md).

## Jobs tab

`jobs.h` and `jobs.cpp` hold the server calls, shared `mod/jobs.*` DSJ1 validation, policy gates and next-launch queue.
`main.cpp` binds them to the Jobs controls. The server supplies rule summaries and accepts idempotent like/unlike
requests. Browsing does not request publishing permission; a queued job requests a run-only token unless publishing
is separately enabled. The launcher reuses the running game's token when browsing a server without player keys.

The queue is kept in `launcher.ini`, tied to the server id, and checked against freshly read rules before launch.
The existing mod config `jobs` (off by default), `job` and `job_mode` load the selected paste string once at startup.
A successful group launch clears the launcher queue; a failed launch keeps it. Solo and two-player launches leave it
queued. Queuing loads a job; it does not start a run. See [Jobs](../docs/players/jobs.md#launcher-jobs-tab).

`jobboard-test` covers the core, real server sockets and one mutant for each new protection. Live acceptance must
show tab navigation, clipboard import/copy, sorting and filtering, persistent likes and unlike after refresh, hidden
forbidden modes with a reason, and one queued job loaded on the next group launch but absent from the following one.

## Documentation

- **Players:** [Using the launcher](../docs/players/launcher.md), [Co-op saves and test saves](../docs/players/test-saves.md),
  [Proximity voice chat](../docs/players/voice.md).
- **Engineering reference:** [Launcher reference](../docs/reference/launcher.md),
  [Proximity voice chat reference](../docs/reference/voice.md),
  [Shared diagnostics](../common/README.md).
- **Verification:** [Core, launcher, voice and proxy verification](../docs/verification/launcher-proxy.md#launcher).

## Where sections moved

Source comments cite section titles of this file's earlier version:

| Former section | Now in |
|---|---|
| <a id="play"></a>Play | [launcher.md](../docs/reference/launcher.md#two-player-lobby-discovery-and-generated-config) |
| <a id="shared-world"></a>Shared world | [launcher.md](../docs/reference/launcher.md#shared-world-two-player-lobby) |
| <a id="a-group-on-one-server"></a>A group on one server | [launcher.md](../docs/reference/launcher.md#group-play-on-an-openstrand-server) |
| <a id="player-keys"></a>Player keys | [launcher.md](../docs/reference/launcher.md#group-invite-dsg--player-id-and-player-keys) |
| <a id="server-owner"></a>Server owner | [launcher.md](../docs/reference/launcher.md#server-owner-window-and-headless-cli-ownerh-ownercpp) |
| <a id="your-colour"></a>Your colour | [launcher.md](../docs/reference/launcher.md#choices-my-strand-who-i-see-collections-and-your-colour) |
| <a id="challenges"></a>Challenges | [launcher.md](../docs/reference/launcher.md#challenges-tab) |
| <a id="diagnostics-for-a-bug-report"></a>Diagnostics for a bug report | [launcher.md](../docs/reference/launcher.md#diagnostics-session-logs-and-firewall-check) |
| <a id="session-diagnostics"></a>Session diagnostics | [launcher.md](../docs/reference/launcher.md#diagnostics-session-logs-and-firewall-check) |
| <a id="setup"></a>Setup | [launcher.md](../docs/reference/launcher.md#setup-integration) |
| <a id="steam-and-data"></a>Steam and data | [launcher.md](../docs/reference/launcher.md#steam-launch-launcher-ticket-and-data-layout) |
| <a id="test-saves"></a>Test saves | [launcher.md](../docs/reference/launcher.md#test-saves-pack-format-and-cli) |
| <a id="game-free-checks"></a>Game-free checks | [testing.md](../docs/contributing/testing.md#launcher-launcher) |
| <a id="live-check-operator-only"></a>LIVE CHECK | [launcher.md](../docs/reference/launcher.md#live-check-procedure) |
| <a id="first-live-run-of-the-steam-path-2026-11-17"></a>First live run of the Steam path | [launcher-proxy.md](../docs/verification/launcher-proxy.md#first-live-run-of-the-steam-player-path) |
| <a id="remaining-standard-work"></a>Remaining standard work | [launcher.md](../docs/reference/launcher.md#remaining-standard-work) |
| <a id="proximity-voice-chat-group-play-opt-in"></a>Proximity voice chat | [voice.md](../docs/reference/voice.md) |
