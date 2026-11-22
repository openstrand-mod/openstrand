# redirect: player and lab loader proxies

Loader proxy DLLs for OpenStrand: the player proxy (`avrt.dll`, installs without replacing any game file) and the lab
proxy (`d3dcompiler_47.dll`, for disposable test copies only). Provides save redirection, module allowlist, network
policy enforcement, graphics settings isolation, message-thread observation, crash/hang recording, scripted input and
player diagnostics. For contributors.

## Build and test

```sh
make -C redirect all test
make -C redirect build/avrt.dll
```

## Documentation

The full proxy reference has moved to [docs/reference/proxy.md](../docs/reference/proxy.md). Live evidence and incident
history are in [docs/verification/launcher-proxy.md](../docs/verification/launcher-proxy.md#proxy-and-isolation).

| Former section | New location |
|---|---|
| Release startup (`avrt.dll`) | [Player proxy startup (`avrt.dll`)](../docs/reference/proxy.md#player-proxy-startup-avrtdll) |
| Configuration (environment) | [Environment configuration](../docs/reference/proxy.md#environment-configuration) |
| The `avrt.dll` build | [Why `avrt.dll` and how exports forward](../docs/reference/proxy.md#why-avrtdll-and-how-exports-forward) |
| Message-thread observer | [Message-thread observer and game-thread dispatch](../docs/reference/proxy.md#message-thread-observer-and-game-thread-dispatch) |
| Crash and hang recorder | [Crash and hang recorder](../docs/reference/proxy.md#crash-and-hang-recorder) |
| Virtual gamepad / Scripted keyboard and mouse | [Virtual gamepad and scripted keyboard and mouse](../docs/reference/proxy.md#virtual-gamepad-and-scripted-keyboard-and-mouse) |
| Player diagnostics | [Player diagnostics and logs](../docs/reference/proxy.md#player-diagnostics-and-logs), [common/README.md](../common/README.md) |
| Known gaps | [Known gaps](../docs/reference/proxy.md#known-gaps) |
| Live evidence (Steam build 13300582) | [Proxy and isolation verification](../docs/verification/launcher-proxy.md#proxy-and-isolation) |
