#pragma once
// Test-only helpers shared by the sealed transport's C++ oracles: the synthetic keys and states the tests build, and
// the one construction of a paired `SealedBroadcast` peer (core/sealed_broadcast.h) that both the in-memory oracle
// (sealed_test.cpp) and the real loopback UDP fixture (sealed_socket_test.cpp) drive. It is not compiled into the
// server and chooses no policy: every credential, clock, random source and send hook still comes from the test.
#include "../core/sealed_broadcast.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <utility>

namespace sealedtest {
using Key = ds::keyschedule::Key;
constexpr size_t KeySize = ds::keyschedule::KeySize;

// A deterministic 32-byte key from a test seed (the transport tests pin it; the socket fixture seeds it per run).
inline Key keyFrom(uint8_t seed) {
    Key k{};
    for (size_t i = 0; i < k.size(); ++i) k[i] = uint8_t(seed * 37 + i * 13 + 1);
    return k;
}

// The xorshift stream the sealed oracles inject as their "randomness" and use for synthetic credentials.
inline void fillRandom(uint64_t& state, uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        p[i] = uint8_t(state >> 32);
    }
}

inline Key randomKey(uint64_t& state) {
    Key k{};
    fillRandom(state, k.data(), k.size());
    return k;
}

// A porter at a place (the core's State axes: x, up, y, metres), as the broadcast tests publish it.
inline ds::State standing(std::array<double, 3> at) {
    ds::State s;
    s.position = at;
    s.action = 3;
    return s;
}

// The wire identity the sealed and the legacy clients in a fixture share, so the relay puts them near each other.
inline ds::broadcast::BuildId buildFrom(uint8_t seed) {
    ds::broadcast::BuildId b{};
    for (size_t i = 0; i < b.size(); ++i) b[i] = uint8_t(seed + i * 7 + 1);
    return b;
}

// What one paired peer needs beyond its injected hooks and send hook. Defaults match the in-memory oracle; tests may
// override any field (the socket fixture uses the ephemeral server key and its own loopback address).
struct PairedConfig {
    uint64_t playerId = 0;
    std::string nickname;
    ds::sealed_client::Address peer{};
    uint32_t gameBuild = 13300582;
    std::array<uint8_t, 16> modBuild{};
    uint16_t protoLow = 1, protoHigh = 1;
    ds::handshake::Role role = ds::handshake::Role::Mod;
    uint32_t retryMs = 1000;
    uint32_t maxInitRetries = 4;
    uint32_t pendingTimeoutMs = 0;   // 0: retryMs * 5
    uint32_t sessionTimeoutMs = 10000;
    uint32_t helloMs = 500;
    uint32_t silentMs = 3000;
    uint32_t delayMs = 100;
    std::string innerToken;           // empty for a sealed peer: the NK handshake authenticates it
    ds::broadcast::BuildId build{};

    PairedConfig() {
        for (size_t i = 0; i < modBuild.size(); ++i) modBuild[i] = uint8_t(0x20 + i);
    }
};

inline ds::sealed_client::Config transportConfig(const PairedConfig& c) {
    ds::sealed_client::Config t;
    t.peer = c.peer;
    t.playerId = c.playerId;
    t.gameBuild = c.gameBuild;
    t.modBuild = c.modBuild;
    t.protoLow = c.protoLow;
    t.protoHigh = c.protoHigh;
    t.role = c.role;
    t.retryMs = c.retryMs;
    t.maxInitRetries = c.maxInitRetries;
    t.pendingTimeoutMs = c.pendingTimeoutMs ? c.pendingTimeoutMs : c.retryMs * 5;
    t.sessionTimeoutMs = c.sessionTimeoutMs;
    return t;
}

inline ds::broadcast::ClientConfig broadcastConfig(const PairedConfig& c) {
    ds::broadcast::ClientConfig b;
    b.id = c.playerId;
    b.token = c.innerToken;
    b.nickname = c.nickname;
    b.game = c.gameBuild;
    b.build = c.build;
    b.helloMs = c.helloMs;
    b.silentMs = c.silentMs;
    b.delayMs = c.delayMs;
    return b;
}

// One opt-in SealedBroadcast peer over the test's injected hooks and transport. The caller owns it.
inline std::unique_ptr<ds::sealed_client::SealedBroadcast> makePeer(PairedConfig c, ds::sealed_client::Hooks hooks,
                                                                    ds::sealed_client::Client::Send send) {
    auto broadcast = broadcastConfig(c);
    return std::make_unique<ds::sealed_client::SealedBroadcast>(transportConfig(c), std::move(hooks), std::move(send),
                                                               std::move(broadcast));
}
}  // namespace sealedtest
