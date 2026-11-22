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
