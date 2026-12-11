# core: wire codec and relay envelopes

Game-free C++17 networking library for OpenStrand: the protocol 1 wire types and codec (`core.h`, `core.cpp`,
`build_id.h`: packet encode and decode, sanitising, the frame sampler, the optional animation, enemy and environment
payloads), relay envelope version 1 (`relay.h`), broadcast envelope version 2 (`broadcast.h`, `broadcast_client.*`),
the sealed envelope's framing and replay window (`seal.h`), the NK handshake's X25519/transcript key schedule
(`keyschedule.h`), its fixed P1/P2 plaintexts with authenticated INIT/REPLY seal/open (`handshake.h`), the
authenticated DATA datagram with its per-direction session and replay integration (`session.h`), the socket-free
server dispatcher that owns the INIT/REPLY/DATA lifecycle with an injected clock, random source and credential
validator (`dispatch.h`), and the socket-free client counterpart (`sealed_client.h`) with its opt-in broadcast adapter
(`sealed_broadcast.h`), version 4 of the transport-security design on the `design/st-transport` branch (framing, key
schedule, handshake/DATA AEAD and the offline server/client lifecycles only: no trust model, policy defaults, socket,
roaming or rekeying yet).
The retired two-player direct link (the `Core` class, with its handshake, ping and partner session) is gone; group
play carries these packets through the relay and broadcast envelopes. For contributors.

## Build and test

```sh
make -C core test mingw
make -C core seal-test             # the sealed envelope's framing and replay window on its own
make -C core keyschedule-test      # the NK handshake's X25519/transcript key schedule on its own
make -C core handshake-test        # the handshake P1/P2 plaintexts and authenticated INIT/REPLY seal/open
make -C core session-test          # the authenticated DATA datagram and its session replay window
make -C core dispatch-test         # the socket-free server INIT/REPLY/DATA lifecycle and its injected hooks
make -C core sealed-client-test    # the socket-free client INIT/REPLY/REFUSE/DATA lifecycle and its injected hooks
ASAN_OPTIONS=detect_leaks=0 make -C core sanitize
python3 core/build_id.py --write   # only after reviewing a change to core.h or core.cpp
```

## Documentation

The full wire specification has moved to [docs/reference/wire-protocol.md](../docs/reference/wire-protocol.md).
Verification measurements and historical notes are in
[docs/verification/launcher-proxy.md](../docs/verification/launcher-proxy.md#core-wire-protocol).

| Former section | New location |
|---|---|
| Wire format | [Protocol 1 wire format](../docs/reference/wire-protocol.md#protocol-1-wire-format) |
| Pairing, clocks, transport and lifecycle / Times out of order | [Pairing, clocks, transport and lifecycle](../docs/reference/wire-protocol.md#pairing-clocks-transport-and-lifecycle) |
| Frame sampling and safety boundary | [Frame sampling and safety boundary](../docs/reference/wire-protocol.md#frame-sampling-and-safety-boundary) |
| Cargo events | [Cargo events](../docs/reference/wire-protocol.md#cargo-events) |
| Story-progress handshake extension | [Story-progress handshake extension](../docs/reference/wire-protocol.md#story-progress-handshake-extension) |
| Optional environment samples | [Optional environment samples](../docs/reference/wire-protocol.md#optional-environment-samples) |
| Optional animation samples | [Optional animation samples](../docs/reference/wire-protocol.md#optional-animation-samples) |
| Optional enemy poses | [Optional enemy poses](../docs/reference/wire-protocol.md#optional-enemy-poses) |
| Several peers | [Several peers](../docs/reference/wire-protocol.md#several-peers) |
| Relay envelope | [Relay envelope](../docs/reference/wire-protocol.md#relay-envelope) |
| Broadcast envelope | [Broadcast envelope](../docs/reference/wire-protocol.md#broadcast-envelope) |
| Fight channel / Fight ownership transfer | [Fight channel](../docs/reference/wire-protocol.md#fight-channel), [Fight ownership transfer](../docs/reference/wire-protocol.md#fight-ownership-transfer) |
| Bug marks | [Bug marks](../docs/reference/wire-protocol.md#bug-marks) |
| Pings and likes | [Pings and likes](../docs/reference/wire-protocol.md#pings-and-likes) |
| MULEs in the same place | [MULEs in the same place](../docs/reference/wire-protocol.md#mules-in-the-same-place) |
| Tests, mutants and next live steps; Tests | [Core suites](../docs/contributing/testing.md#core-core), [Tests, mutants and adapter requirements](../docs/reference/wire-protocol.md#tests-mutants-and-adapter-requirements) |
