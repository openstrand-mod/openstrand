# launcher: Windows launcher (`deathstranding-coop.exe`)

Native Win32/C++17 launcher for OpenStrand: Play, Saves, Challenges, Settings and About tabs, group server hosting and
joining, player keys, Server owner controls, test saves, proximity voice chat, diagnostics export and Setup install
logic. For contributors.

## Build and test

```sh
make -C launcher all
make -C launcher test
make -C launcher voice-test
make -C launcher challenges-test
```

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
