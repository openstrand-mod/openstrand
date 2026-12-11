// The client side of the version 4 sealed transport, without a socket (sealed_client.h), tested against the real
// server dispatcher oracle (dispatch.h). Covers the Appendix A INIT, REPLY and first DATA datagrams byte for byte,
// bidirectional sealed DATA round trips, injected clock/random/keySource/validateP2/send/deliver hooks, bounded
// pending retries with fresh client indexes and ephemeral keys, pending timeout, REFUSE parsing and forged-REFUSE
// resistance, stale/wrong address and stale index refusal, replay and forged-counter lockout refusal, plaintext
// inbound refusal, never falling back to plaintext on outbound sendInner (not live, expired, closed, invalid inner,
// oversize, counter exhaustion), session silence/lifetime expiry, close(), and all 26 mutants.
#include "../dispatch.h"
#include "../sealed_client.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#define TEST_LABEL "sealed_client"
#include "../../common/test_support.h"

namespace sc = ds::sealed_client;
namespace dp = ds::dispatch;
namespace sl = ds::seal;
namespace ks = ds::keyschedule;
namespace hs = ds::handshake;
namespace ss = ds::session;
namespace bc = ds::broadcast;
using ks::Key;
using ks::KeySize;

// Client holds non-copyable secrets and innerSender() binds `this`; it must never be copied or moved.
static_assert(!std::is_copy_constructible_v<sc::Client> && !std::is_copy_assignable_v<sc::Client>,
              "sealed_client::Client must not be copied");
static_assert(!std::is_move_constructible_v<sc::Client> && !std::is_move_assignable_v<sc::Client>,
              "sealed_client::Client must not be moved");

static std::vector<uint8_t> unhex(const char* s) {
    auto nibble = [](char c) { return uint8_t(c <= '9' ? c - '0' : (c | 32) - 'a' + 10); };
    std::vector<uint8_t> out;
    for (size_t i = 0; s[i] && s[i + 1]; i += 2) out.push_back(uint8_t(nibble(s[i]) << 4 | nibble(s[i + 1])));
    return out;
}
static Key K(const char* hex) {
    const auto v = unhex(hex);
    REQUIRE(v.size() == KeySize);
    Key out{};
    std::memcpy(out.data(), v.data(), KeySize);
    return out;
}
static void append(std::vector<uint8_t>& out, const std::vector<uint8_t>& in) {
    out.insert(out.end(), in.begin(), in.end());
}
static void setLE(std::vector<uint8_t>& b, size_t at, uint64_t v, unsigned n) {
    for (unsigned i = 0; i < n; ++i) b[at + i] = uint8_t(v >> (8 * i));
}

// Appendix A values (matching core/tests/dispatch.cpp); RFC 7748 documentation keys used only in tests.
static const char* const ServerSecretHex = "77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a";
static const char* const ServerPublicHex = "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a";
static const char* const BobSecretHex = "5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb";
static const char* const BobPublicHex = "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f";
static const char* const ServerEphemeralHex = "a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4";
static const char* const ServerEphemeralPublicHex = "1c9fd88f45606d932a80c71824ae151d15d73e77de38e8e000852e614fae7019";
static const char* const InitHeaderHex = "4453523104000100443322110000000000000000";
static const char* const ReplyHeaderHex = "4453523104000200443322110000000000000000";
static const char* const C1Hex =
    "e74ec0171d0985a0c1f3750db49f1f8376c28f75ca0558252a331dfa438a001e3372ee29d3ce4e896bd31ff019420c92"
    "e9f3e3ba813bb45067a3ad98b7c3a4c0d03a538552ad2b2ad4e4d95c20f50a1dc3bc99a9d6d5b5dc667034e950474834b"
    "31763c78b5fdee047a2170394f35e9b8822ba793381610af79e374744d5326c339b12b1120e513ff0b911f623e7e32a";
static const char* const C2Hex = "4fc1aaa00bc158d12c7ead6b07e2ddd1d1ce767b49ca42577af96412c14c0bd4544f984b75f7cb8d";
static const char* const DataHex =
    "44535231040003008877665501000000000000009a4196901625de98ed2bb1b53b47bdd40644ad3a5c453206";
static constexpr uint32_t Ci = 0x11223344;
static constexpr uint32_t Si = 0x55667788;

static const Key ServerSecret = K(ServerSecretHex);
static const Key ServerPublic = K(ServerPublicHex);

static const sc::Address ServerAddr{0x7f000001u, 49100};
static const sc::Address StaleIpAddr{0x7f000002u, 49100};
static const sc::Address StalePortAddr{0x7f000001u, 49101};
static const dp::Address ClientAddr{0x0a000001u, 40000};

static std::vector<uint8_t> makeV2Inner(size_t size, uint8_t tagByte = 1) {
    REQUIRE(size >= 8);
    std::vector<uint8_t> b(size, 0);
    b[0] = 'D'; b[1] = 'S'; b[2] = 'R'; b[3] = '1';
    b[4] = uint8_t(bc::Version); b[5] = uint8_t(bc::Version >> 8);
    b[6] = tagByte;
    b[7] = 0;
    for (size_t i = 8; i < size; ++i) b[i] = uint8_t((i * 13 + tagByte) & 0xff);
    return b;
}

static std::array<uint8_t, 32> tokenOf(const char* text) {
    std::array<uint8_t, 32> out{};
    const size_t n = std::min(std::strlen(text), out.size());
    std::memcpy(out.data(), text, n);
    return out;
}

static std::vector<uint8_t> makeRefuseFrame(uint32_t index, sc::Refusal reason, bool withTime, uint64_t serverTime) {
    uint8_t body[12] = {};
    body[0] = uint8_t(reason);
    size_t bodySize = 4;
    if (withTime) {
        bodySize = 12;
        for (unsigned i = 0; i < 8; ++i) body[4 + i] = uint8_t(serverTime >> (8 * i));
    }
    return sl::encode({sl::Kind::Refuse, 0, index, 0}, body, bodySize, nullptr);
}

// Paired in-memory oracle: real ds::dispatch::Dispatcher on the server side + real ds::sealed_client::Client.
struct Harness {
    uint64_t clientNow = 1000000;
    uint64_t serverNow = 1000000;
    uint64_t clientRng = 0x123456789abcdef1ULL;
    uint64_t serverRng = 0x9e3779b97f4a7c15ULL;
    bool clientScripted = false;
    bool serverScripted = false;
    std::deque<std::vector<uint8_t>> clientRandomScript;
    std::deque<std::vector<uint8_t>> serverRandomScript;

    Key serverSecret = ServerSecret;
    Key serverPublic = ServerPublic;
    std::array<uint8_t, 32> clientToken = tokenOf("client-pass-0123456789");
    bool keySourceOk = true;
    unsigned keySourceCalls = 0;
    bool p2Accept = true;
    unsigned p2Calls = 0;
    hs::P2 lastP2{};
    bool serverAcceptToken = true;
    unsigned serverValidateCalls = 0;

    std::vector<std::pair<sc::Address, std::vector<uint8_t>>> clientOut;
    std::vector<std::pair<sc::Address, std::vector<uint8_t>>> clientIn;
    std::vector<std::pair<dp::Address, std::vector<uint8_t>>> serverOut;
    std::vector<std::pair<uint64_t, std::vector<uint8_t>>> serverIn;

    std::unique_ptr<dp::Dispatcher> server;
    std::unique_ptr<sc::Client> client;

    static void xorshiftFill(uint64_t& state, uint8_t* p, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            state ^= state << 13;
            state ^= state >> 7;
            state ^= state << 17;
            p[i] = uint8_t(state >> 32);
        }
    }

    dp::Config defaultServerConfig() const {
        dp::Config c;
        c.staticSecret = serverSecret;
        c.staticPublic = serverPublic;
        c.maxSessions = 16;
        c.maxReplayCache = 32;
        c.pendingMs = 5000;
        c.sessionTimeoutMs = 10000;
        c.replayCacheMs = 120000;
        c.clockWindowMs = 60000;
        c.lifetimeSeconds = 3600;
        c.features = 0;
        c.protocol = 1;
        return c;
    }

    sc::Config defaultClientConfig() const {
        sc::Config c;
        c.peer = ServerAddr;
        c.playerId = 0x1001;
        c.gameBuild = 13300582;
        for (size_t i = 0; i < c.modBuild.size(); ++i) c.modBuild[i] = uint8_t(0x10 + i);
        c.protoLow = 1;
        c.protoHigh = 1;
        c.role = hs::Role::Mod;
        c.retryMs = 1000;
        c.maxInitRetries = 3;
        c.pendingTimeoutMs = 6000;
        c.sessionTimeoutMs = 10000;
        c.requireBroadcastInner = true;
        return c;
    }

    void init(dp::Config scfg, sc::Config ccfg) {
        dp::Hooks sh{
            [this] { return serverNow; },
            [this](uint8_t* p, size_t n) {
                if (serverScripted) {
                    REQUIRE(!serverRandomScript.empty());
                    auto b = std::move(serverRandomScript.front());
                    serverRandomScript.pop_front();
                    REQUIRE(b.size() == n);
                    std::memcpy(p, b.data(), n);
                    return;
                }
                xorshiftFill(serverRng, p, n);
            },
            [this](uint64_t, const std::array<uint8_t, 32>&) {
                ++serverValidateCalls;
                return serverAcceptToken;
            }};
        server = std::make_unique<dp::Dispatcher>(
            std::move(scfg), std::move(sh),
            [this](const dp::Address& to, const uint8_t* d, size_t n) {
                serverOut.emplace_back(to, std::vector<uint8_t>(d, d + n));
            },
            [this](uint64_t player, const dp::Address&, const uint8_t* d, size_t n) {
                serverIn.emplace_back(player, std::vector<uint8_t>(d, d + n));
            });

        sc::Hooks ch{
            [this] { return clientNow; },
            [this](uint8_t* p, size_t n) {
                if (clientScripted) {
                    REQUIRE(!clientRandomScript.empty());
                    auto b = std::move(clientRandomScript.front());
                    clientRandomScript.pop_front();
                    REQUIRE(b.size() == n);
                    std::memcpy(p, b.data(), n);
                    return;
                }
                xorshiftFill(clientRng, p, n);
            },
            [this](sc::KeyMaterial& m) {
                ++keySourceCalls;
                if (!keySourceOk) return false;
                m.serverStaticPublic = serverPublic;
                m.token = clientToken;
                return true;
            },
            [this](const hs::P2& p2) {
                ++p2Calls;
                lastP2 = p2;
                return p2Accept;
            }};
        client = std::make_unique<sc::Client>(
            std::move(ccfg), std::move(ch),
            [this](const sc::Address& to, const uint8_t* d, size_t n) {
                clientOut.emplace_back(to, std::vector<uint8_t>(d, d + n));
            },
            [this](const sc::Address& from, const uint8_t* d, size_t n) {
                clientIn.emplace_back(from, std::vector<uint8_t>(d, d + n));
            });
    }

    void initDefault() { init(defaultServerConfig(), defaultClientConfig()); }

    // Pump all pending wire datagrams between client and server (both directions) until quiescent.
    void pump(size_t& cCursor, size_t& sCursor) {
        for (unsigned round = 0; round < 32; ++round) {
            bool moved = false;
            while (cCursor < clientOut.size()) {
                const auto& [to, bytes] = clientOut[cCursor++];
                CHECK(to == ServerAddr);
                server->receive(ClientAddr, bytes.data(), bytes.size());
                moved = true;
            }
            while (sCursor < serverOut.size()) {
                const auto& [to, bytes] = serverOut[sCursor++];
                CHECK(to == ClientAddr);
                client->receive(ServerAddr, bytes.data(), bytes.size());
                moved = true;
            }
            if (!moved) break;
        }
    }

    void connect(size_t& cCursor, size_t& sCursor) {
        REQUIRE(client->start());
        pump(cCursor, sCursor);
        REQUIRE(client->isLive());
        // First authenticated DATA promotes the server session from pending to live and binds source address.
        const auto first = makeV2Inner(16, 1);
        REQUIRE(client->sendInner(first.data(), first.size()));
        pump(cCursor, sCursor);
        REQUIRE(server->isLive(client->serverIndex()));
    }
};

// Appendix A: both client (sealed_client.h) and server (dispatch.h) reproduce INIT, REPLY and first DATA byte for byte.
static void appendixVectorRoundTrip() {
    Harness h;
    h.clientNow = 1795900000000ULL;
    h.serverNow = 1795900000123ULL;
    h.clientScripted = true;
    h.serverScripted = true;
    h.clientRandomScript.push_back(unhex("44332211"));          // client index Ci little endian
    h.clientRandomScript.push_back(unhex(BobSecretHex));        // client ephemeral secret e
    h.serverRandomScript.push_back(unhex("88776655"));          // server index Si little endian
    h.serverRandomScript.push_back(unhex(ServerEphemeralHex));  // server ephemeral secret f
    h.clientToken = tokenOf("kat-token-0123456789");

    sc::Config ccfg = h.defaultClientConfig();
    ccfg.playerId = 0x0123456789abULL;
    h.init(h.defaultServerConfig(), ccfg);

    REQUIRE(h.client->start());
    REQUIRE(h.clientOut.size() == 1);
    std::vector<uint8_t> expectedInit = unhex(InitHeaderHex);
    append(expectedInit, unhex(BobPublicHex));
    append(expectedInit, unhex(C1Hex));
    check_msg(h.clientOut[0].first == ServerAddr, "appendix INIT peer address");
    check_msg(h.clientOut[0].second == expectedInit, "appendix INIT bytes match design vector");
    check_msg(h.client->isPending() && h.client->pendingIndex() == Ci, "client pending with Ci");

    h.server->receive(ClientAddr, h.clientOut[0].second.data(), h.clientOut[0].second.size());
    REQUIRE(h.serverOut.size() == 1);
    std::vector<uint8_t> expectedReply = unhex(ReplyHeaderHex);
    append(expectedReply, unhex(ServerEphemeralPublicHex));
    append(expectedReply, unhex(C2Hex));
    check_msg(h.serverOut[0].second == expectedReply, "appendix REPLY bytes match design vector");

    h.client->receive(ServerAddr, h.serverOut[0].second.data(), h.serverOut[0].second.size());
    check_msg(h.client->isLive() && h.client->localIndex() == Ci && h.client->serverIndex() == Si,
              "client establishes live session with Ci/Si");
    check_msg(h.p2Calls == 1 && h.client->haveP2() && h.client->serverP2().serverIndex == Si &&
                  h.client->serverP2().serverTime == h.serverNow && h.client->serverP2().lifetime == 3600 &&
                  h.client->serverP2().protocol == 1,
              "P2 validator receives authenticated appendix P2");

    const std::vector<uint8_t> inner = unhex("4453523102000000");
    REQUIRE(h.client->sendInner(inner.data(), inner.size()));
    REQUIRE(h.clientOut.size() == 2);
    check_msg(h.clientOut[1].second == unhex(DataHex), "appendix first DATA bytes match design vector");

    h.server->receive(ClientAddr, h.clientOut[1].second.data(), h.clientOut[1].second.size());
    REQUIRE(h.serverIn.size() == 1);
    check_msg(h.serverIn[0].first == ccfg.playerId && h.serverIn[0].second == inner, "server delivers first DATA");

    // Bidirectional: server sends a sealed v2 payload back; client authenticates and delivers it.
    const auto back = makeV2Inner(32, 2);
    REQUIRE(h.server->sendData(ccfg.playerId, ClientAddr, back.data(), back.size()));
    REQUIRE(h.serverOut.size() == 2);
    h.client->receive(ServerAddr, h.serverOut[1].second.data(), h.serverOut[1].second.size());
    REQUIRE(h.clientIn.size() == 1);
    check_msg(h.clientIn[0].first == ServerAddr && h.clientIn[0].second == back, "client delivers sealed server DATA");
}

// Config validation refuses zero peer, zero player id, bad role, bad protocol range, zero/unbounded retries, bad hooks.
static void configAndHookValidation() {
    Harness h;
    auto dummyHooks = [&] {
        return sc::Hooks{
            [&] { return h.clientNow; },
            [&](uint8_t* p, size_t n) { std::memset(p, 1, n); },
            [&](sc::KeyMaterial& m) { m.serverStaticPublic = ServerPublic; return true; },
            [&](const hs::P2&) { return true; }};
    };
    auto dummySend = [](const sc::Address&, const uint8_t*, size_t) {};
    auto expectThrow = [&](sc::Config c, sc::Hooks hk, sc::Client::Send s, const char* why) {
        bool threw = false;
        try {
            sc::Client cl(std::move(c), std::move(hk), std::move(s));
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check_msg(threw, why);
    };
    { auto c = h.defaultClientConfig(); c.peer.ip = 0; expectThrow(c, dummyHooks(), dummySend, "peer ip 0 refused"); }
    { auto c = h.defaultClientConfig(); c.peer.port = 0; expectThrow(c, dummyHooks(), dummySend, "peer port 0 refused"); }
    { auto c = h.defaultClientConfig(); c.playerId = 0; expectThrow(c, dummyHooks(), dummySend, "playerId 0 refused"); }
    { auto c = h.defaultClientConfig(); c.role = hs::Role(0); expectThrow(c, dummyHooks(), dummySend, "bad role refused"); }
    { auto c = h.defaultClientConfig(); c.protoLow = 2; c.protoHigh = 1; expectThrow(c, dummyHooks(), dummySend, "proto range refused"); }
    { auto c = h.defaultClientConfig(); c.maxInitRetries = 0; expectThrow(c, dummyHooks(), dummySend, "0 retries refused"); }
    { auto c = h.defaultClientConfig(); c.maxInitRetries = sc::MaxInitRetriesCap + 1; expectThrow(c, dummyHooks(), dummySend, "unbounded retries refused"); }
    { auto c = h.defaultClientConfig(); c.pendingTimeoutMs = 500; c.retryMs = 1000; expectThrow(c, dummyHooks(), dummySend, "pending < retry refused"); }
    { auto hk = dummyHooks(); hk.keySource = {}; expectThrow(h.defaultClientConfig(), hk, dummySend, "missing keySource refused"); }
    { auto hk = dummyHooks(); hk.validateP2 = {}; expectThrow(h.defaultClientConfig(), hk, dummySend, "missing validateP2 refused"); }
    { expectThrow(h.defaultClientConfig(), dummyHooks(), {}, "missing send refused"); }
}

// Key source hook refusal, zero static key, and non-zero client index allocation.
static void keySourceAndClientIndex() {
    Harness h;
    h.keySourceOk = false;
    h.initDefault();
    check_msg(!h.client->start(), "start fails when keySource refuses");
    check_msg(h.client->state() == sc::State::Idle, "stays Idle when keySource refuses");
    check_msg(h.clientOut.empty(), "sends nothing when keySource refuses");
    check_msg(h.client->stats().keySourceFailed == 1 && h.keySourceCalls == 1, "keySourceFailed counted");

    // Zero static key from keySource is refused without sending.
    h.keySourceOk = true;
    h.serverPublic = Key{};
    check_msg(!h.client->start(), "zero static public key refused");
    check_msg(h.clientOut.empty() && h.client->state() == sc::State::Idle, "zero key sends nothing");

    // Valid keySource produces nonzero ci and valid INIT accepted by Dispatcher.
    h.serverPublic = ServerPublic;
    REQUIRE(h.client->start());
    REQUIRE(h.clientOut.size() == 1);
    sl::Frame f{};
    REQUIRE(sl::parse(h.clientOut[0].second.data(), h.clientOut[0].second.size(), f) == sl::Error::None);
    check_msg(f.header.kind == sl::Kind::Init && f.header.index != 0, "INIT carries nonzero client index");
    check_msg(h.client->pendingIndex() == f.header.index, "pendingIndex matches emitted INIT");
}

// Bounded pending retries: fresh ci and E per attempt, stale REPLY rejected, server accepts retry after E1 cached,
// and retries stop strictly at maxInitRetries or pendingTimeoutMs.
static void boundedPendingRetriesAndTimeout() {
    // 1. Retry cap exhaustion.
    {
        Harness h;
        auto ccfg = h.defaultClientConfig();
        ccfg.retryMs = 1000;
        ccfg.maxInitRetries = 3;
        ccfg.pendingTimeoutMs = 10000;
        h.init(h.defaultServerConfig(), ccfg);
        REQUIRE(h.client->start());
        check_msg(h.clientOut.size() == 1 && h.client->initAttempts() == 1, "attempt 1 sent");
        h.clientNow += 500;
        h.client->tick();
        check_msg(h.clientOut.size() == 1, "no retry before retryMs");
        h.clientNow += 500;
        h.client->tick();
        check_msg(h.clientOut.size() == 2 && h.client->initAttempts() == 2, "attempt 2 sent");
        h.clientNow += 1000;
        h.client->tick();
        check_msg(h.clientOut.size() == 3 && h.client->initAttempts() == 3, "attempt 3 sent");
        check_msg(h.client->isPending(), "attempt 3 still awaits REPLY");
        h.clientNow += 1000;
        h.client->tick();
        check_msg(h.clientOut.size() == 3 && h.client->state() == sc::State::Idle, "exhausted retries transition to Idle");
        check_msg(h.client->stats().initExhausted == 1, "initExhausted counted");
        // Further ticks send nothing.
        for (int i = 0; i < 5; ++i) {
            h.clientNow += 2000;
            h.client->tick();
        }
        check_msg(h.clientOut.size() == 3, "no INIT sent after exhaustion");

        // All 3 attempts used distinct nonzero client indexes and distinct ephemeral public keys E.
        sl::Frame f1{}, f2{}, f3{};
        REQUIRE(sl::parse(h.clientOut[0].second.data(), h.clientOut[0].second.size(), f1) == sl::Error::None);
        REQUIRE(sl::parse(h.clientOut[1].second.data(), h.clientOut[1].second.size(), f2) == sl::Error::None);
        REQUIRE(sl::parse(h.clientOut[2].second.data(), h.clientOut[2].second.size(), f3) == sl::Error::None);
        check_msg(f1.header.index != 0 && f2.header.index != 0 && f3.header.index != 0, "all retry indexes nonzero");
        check_msg(f1.header.index != f2.header.index && f2.header.index != f3.header.index, "retry indexes fresh");
        check_msg(std::memcmp(f1.payload, f2.payload, KeySize) != 0 &&
                      std::memcmp(f2.payload, f3.payload, KeySize) != 0,
                  "retry ephemeral public keys fresh");
    }

    // 2. Lost REPLY recovery: server saw INIT 1 (cached E1), server's pending session timed out, client retries INIT 2
    //    with fresh E2 and ci2; stale REPLY 1 is refused; REPLY 2 establishes the session!
    {
        Harness h;
        auto scfg = h.defaultServerConfig();
        scfg.pendingMs = 1500;
        auto ccfg = h.defaultClientConfig();
        ccfg.retryMs = 2000;
        ccfg.maxInitRetries = 3;
        ccfg.pendingTimeoutMs = 10000;
        h.init(scfg, ccfg);
        REQUIRE(h.client->start());
        REQUIRE(h.clientOut.size() == 1);
        // Server processes attempt 1, caches E1, emits REPLY 1 -- but REPLY 1 is dropped on the wire!
        h.server->receive(ClientAddr, h.clientOut[0].second.data(), h.clientOut[0].second.size());
        REQUIRE(h.serverOut.size() == 1);
        const auto staleReply1 = h.serverOut[0].second;
        // Advance past server pendingMs and client retryMs: server drops pending session (E1 stays in replay cache!).
        h.clientNow += 2000;
        h.serverNow += 2000;
        h.server->tick();
        REQUIRE(h.server->sessions() == 0 && h.server->replayCache() == 1);
        h.client->tick();
        REQUIRE(h.clientOut.size() == 2);
        // Late stale REPLY 1 arrives after attempt 2 was sent: must be refused (wrongIndex).
        h.client->receive(ServerAddr, staleReply1.data(), staleReply1.size());
        check_msg(h.client->isPending() && h.client->stats().wrongIndex == 1, "stale REPLY 1 refused after retry");
        // Attempt 2 reaches server: succeeds only because E2 != E1 (not dropped by server replay cache)!
        h.server->receive(ClientAddr, h.clientOut[1].second.data(), h.clientOut[1].second.size());
        REQUIRE(h.serverOut.size() == 2);
        check_msg(h.server->stats().replayedInit == 0, "fresh retry E2 not treated as replay");
        h.client->receive(ServerAddr, h.serverOut[1].second.data(), h.serverOut[1].second.size());
        check_msg(h.client->isLive(), "fresh retry REPLY 2 establishes live session");
    }

    // 3. Pending timeout bounds total pending wait even if maxInitRetries was not reached.
    {
        Harness h;
        auto ccfg = h.defaultClientConfig();
        ccfg.retryMs = 1000;
        ccfg.maxInitRetries = 10;
        ccfg.pendingTimeoutMs = 2500;
        h.init(h.defaultServerConfig(), ccfg);
        REQUIRE(h.client->start());
        h.clientNow += 1000;
        h.client->tick();
        check_msg(h.client->isPending() && h.clientOut.size() == 2, "attempt 2 before pending timeout");
        h.clientNow += 1500;
        h.client->tick();
        check_msg(h.client->state() == sc::State::Idle && h.client->stats().pendingExpired == 1,
                  "pendingTimeoutMs aborts pending handshake");
        check_msg(h.clientOut.size() == 2, "no more INITs after pendingTimeoutMs");
    }
}

// Address, framing, kind and plaintext inbound refusal.
static void staleAddressFramingAndPlaintextRefusal() {
    Harness h;
    h.initDefault();
    REQUIRE(h.client->start());
    REQUIRE(h.clientOut.size() == 1);
    h.server->receive(ClientAddr, h.clientOut[0].second.data(), h.clientOut[0].second.size());
    REQUIRE(h.serverOut.size() == 1);
    const auto realReply = h.serverOut[0].second;

    // REPLY from wrong IP or wrong port (stale address) is refused before parsing/state change.
    h.client->receive(StaleIpAddr, realReply.data(), realReply.size());
    h.client->receive(StalePortAddr, realReply.data(), realReply.size());
    check_msg(h.client->isPending() && h.client->stats().wrongAddress == 2, "REPLY from stale IP/port refused");

    // Plaintext version 2 broadcast datagram from peer while Pending is refused and never delivered.
    const auto plainV2 = makeV2Inner(24, 2);
    h.client->receive(ServerAddr, plainV2.data(), plainV2.size());
    check_msg(h.clientIn.empty() && h.client->stats().plaintextRefused == 1, "plaintext v2 refused while Pending");

    // Malformed frames (truncated, bad magic, bad flags, oversized) refused.
    std::vector<uint8_t> badMagic = realReply;
    badMagic[0] ^= 0xff;
    std::vector<uint8_t> badFlags = realReply;
    badFlags[7] = 1;
    std::vector<uint8_t> truncated(realReply.begin(), realReply.end() - 1);
    std::vector<uint8_t> extended = realReply;
    extended.push_back(0);
    h.client->receive(ServerAddr, badMagic.data(), badMagic.size());
    h.client->receive(ServerAddr, badFlags.data(), badFlags.size());
    h.client->receive(ServerAddr, truncated.data(), truncated.size());
    h.client->receive(ServerAddr, extended.data(), extended.size());
    check_msg(h.client->stats().malformed == 4 && h.client->isPending(), "malformed frames refused");

    // Inbound INIT on client side is wrongKind.
    h.client->receive(ServerAddr, h.clientOut[0].second.data(), h.clientOut[0].second.size());
    check_msg(h.client->stats().wrongKind == 1 && h.client->isPending(), "inbound INIT refused as wrongKind");

    // Real REPLY from peer still establishes cleanly!
    h.client->receive(ServerAddr, realReply.data(), realReply.size());
    REQUIRE(h.client->isLive());
    const auto first = makeV2Inner(16, 1);
    REQUIRE(h.client->sendInner(first.data(), first.size()));
    h.server->receive(ClientAddr, h.clientOut.back().second.data(), h.clientOut.back().second.size());
    REQUIRE(h.server->isLive(h.client->serverIndex()));

    // Server sends valid DATA: arriving from stale IP or stale port is refused, never delivered, and does NOT move replay.
    const auto back = makeV2Inner(20, 4);
    REQUIRE(h.server->sendData(h.client->playerId(), ClientAddr, back.data(), back.size()));
    const auto sealedBack = h.serverOut.back().second;
    h.client->receive(StaleIpAddr, sealedBack.data(), sealedBack.size());
    h.client->receive(StalePortAddr, sealedBack.data(), sealedBack.size());
    check_msg(h.clientIn.empty() && h.client->stats().wrongAddress == 4, "DATA from stale IP/port refused");

    // Plaintext version 2 from peer while Live is refused and never delivered.
    h.client->receive(ServerAddr, plainV2.data(), plainV2.size());
    check_msg(h.clientIn.empty() && h.client->stats().plaintextRefused == 2, "plaintext v2 refused while Live");

    // Same valid DATA from the real peer still opens and delivers!
    h.client->receive(ServerAddr, sealedBack.data(), sealedBack.size());
    check_msg(h.clientIn.size() == 1 && h.clientIn[0].second == back, "DATA from real peer delivers after stale refusals");

    // Replayed REPLY while Live is ignored as unexpectedReply; live session remains intact.
    h.client->receive(ServerAddr, realReply.data(), realReply.size());
    check_msg(h.client->isLive() && h.client->stats().unexpectedReply == 1, "REPLY while Live refused");
}

// Forged REPLY never reaches P2 validator and never corrupts pendingHandshake_; P2 validator refusal and serverIndex 0.
static void replyAuthenticationAndP2Validation() {
    // 1. Tampered REPLY does not call validateP2 and does not corrupt pendingHandshake_.
    {
        Harness h;
        h.initDefault();
        REQUIRE(h.client->start());
        h.server->receive(ClientAddr, h.clientOut[0].second.data(), h.clientOut[0].second.size());
        REQUIRE(h.serverOut.size() == 1);
        const auto realReply = h.serverOut[0].second;

        auto forged = realReply;
        forged.back() ^= 0x01;   // flip last byte of c2 tag
        h.client->receive(ServerAddr, forged.data(), forged.size());
        check_msg(h.client->isPending() && h.client->stats().badTag == 1, "tampered REPLY refused as badTag");
        check_msg(h.p2Calls == 0, "validateP2 never called before REPLY authentication");

        // Wrong index REPLY is refused before crypto.
        auto wrongIdx = realReply;
        setLE(wrongIdx, 8, h.client->pendingIndex() ^ 1u, 4);
        h.client->receive(ServerAddr, wrongIdx.data(), wrongIdx.size());
        check_msg(h.client->isPending() && h.client->stats().wrongIndex == 1 && h.p2Calls == 0,
                  "wrong-index REPLY refused");

        // Genuine REPLY arriving after forged REPLY still authenticates and establishes!
        h.client->receive(ServerAddr, realReply.data(), realReply.size());
        check_msg(h.client->isLive() && h.p2Calls == 1, "pendingHandshake intact after forged REPLY");
    }

    // 2. P2 validator refusal aborts to Idle and blocks sendInner without plaintext fallback.
    {
        Harness h;
        h.p2Accept = false;
        h.initDefault();
        REQUIRE(h.client->start());
        h.server->receive(ClientAddr, h.clientOut[0].second.data(), h.clientOut[0].second.size());
        REQUIRE(h.serverOut.size() == 1);
        h.client->receive(ServerAddr, h.serverOut[0].second.data(), h.serverOut[0].second.size());
        check_msg(h.p2Calls == 1 && h.client->stats().p2Refused == 1, "P2 validator refusal counted");
        check_msg(!h.client->isLive() && h.client->state() == sc::State::Idle, "P2 refusal transitions to Idle");
        const size_t sentBefore = h.clientOut.size();
        const auto inner = makeV2Inner(16, 1);
        check_msg(!h.client->sendInner(inner.data(), inner.size()) && h.clientOut.size() == sentBefore,
                  "sendInner drops after P2 refusal with no plaintext fallback");
    }

    // 3. Authenticated REPLY carrying serverIndex == 0 is refused before validateP2 / establishment.
    {
        Harness h;
        h.initDefault();
        REQUIRE(h.client->start());
        const auto& initFrame = h.clientOut[0].second;
        sl::Frame f{};
        REQUIRE(sl::parse(initFrame.data(), initFrame.size(), f) == sl::Error::None);
        // Build a genuine server REPLY using ServerSecret with P2.serverIndex = 0.
        Key E{};
        std::memcpy(E.data(), f.payload, KeySize);
        ks::Handshake shs;
        REQUIRE(ks::begin(shs, ServerPublic) == ks::Error::None);
        REQUIRE(ks::responderInit(shs, ServerSecret, E, initFrame.data()) == ks::Error::None);
        hs::P1 p1{};
        REQUIRE(hs::openInit(shs, f.payload + KeySize, hs::InitCipherSize, p1) == hs::Error::None);
        std::vector<uint8_t> hdr(sl::HeaderSize, 0);
        hdr[0] = 'D'; hdr[1] = 'S'; hdr[2] = 'R'; hdr[3] = '1';
        hdr[4] = uint8_t(sl::Version); hdr[5] = 0; hdr[6] = uint8_t(sl::Kind::Reply); hdr[7] = 0;
        setLE(hdr, 8, f.header.index, 4);
        Key fSec{};
        for (size_t i = 0; i < KeySize; ++i) fSec[i] = uint8_t(0x31 + i);
        Key F{};
        REQUIRE(ks::responderReply(shs, fSec, E, hdr.data(), F) == ks::Error::None);
        hs::P2 badP2{};
        badP2.serverIndex = 0;
        badP2.serverTime = h.serverNow;
        badP2.lifetime = 3600;
        badP2.protocol = 1;
        uint8_t c2[hs::ReplyCipherSize] = {};
        REQUIRE(hs::sealReply(shs, badP2, c2) == hs::Error::None);
        uint8_t body[sl::ReplySize - sl::HeaderSize - sl::TagBytes] = {};
        std::memcpy(body, F.data(), KeySize);
        std::memcpy(body + KeySize, c2, hs::ReplyCipherSize - hs::TagSize);
        const auto replyZero = sl::encode({sl::Kind::Reply, 0, f.header.index, 0}, body, sizeof body,
                                          c2 + hs::ReplyCipherSize - hs::TagSize);
        h.client->receive(ServerAddr, replyZero.data(), replyZero.size());
        check_msg(!h.client->isLive() && h.client->stats().badP2 == 1 && h.p2Calls == 0,
                  "serverIndex 0 refused before validateP2");
    }
}

// REFUSE handling: clock refusal with server time, wrong index/address refused, unauthenticated REFUSE while Pending
// does not break genuine REPLY, and REFUSE while Live is ignored without disrupting the session.
static void refuseHandlingAndResistance() {
    Harness h;
    h.serverNow = 5000000;
    h.clientNow = 1000000;   // far outside 60 s clock window
    h.initDefault();
    REQUIRE(h.client->start());
    h.server->receive(ClientAddr, h.clientOut[0].second.data(), h.clientOut[0].second.size());
    REQUIRE(h.serverOut.size() == 1);
    const auto clockRefuse = h.serverOut[0].second;
    REQUIRE(clockRefuse.size() == sl::RefuseTimeSize);

    // Wrong index REFUSE is ignored.
    auto wrongIdx = makeRefuseFrame(h.client->pendingIndex() ^ 0xffu, sc::Refusal::Full, false, 0);
    h.client->receive(ServerAddr, wrongIdx.data(), wrongIdx.size());
    check_msg(h.client->lastRefusal() == sc::Refusal::None && h.client->stats().wrongIndex == 1,
              "wrong-index REFUSE ignored");

    // Wrong address REFUSE is ignored.
    h.client->receive(StaleIpAddr, clockRefuse.data(), clockRefuse.size());
    check_msg(h.client->lastRefusal() == sc::Refusal::None && h.client->stats().wrongAddress == 1,
              "wrong-address REFUSE ignored");

    // Malformed REFUSE (nonzero reserved byte or wrong size for Clock) is ignored.
    auto badRes = makeRefuseFrame(h.client->pendingIndex(), sc::Refusal::Full, false, 0);
    badRes[sl::HeaderSize + 1] = 1;
    h.client->receive(ServerAddr, badRes.data(), badRes.size());
    auto shortClock = makeRefuseFrame(h.client->pendingIndex(), sc::Refusal::Clock, false, 0);
    h.client->receive(ServerAddr, shortClock.data(), shortClock.size());
    check_msg(h.client->lastRefusal() == sc::Refusal::None && h.client->stats().malformed == 2,
              "malformed REFUSE ignored");

    // Valid Clock REFUSE from peer for pendingIndex records reason & serverTime while keeping Pending alive.
    h.client->receive(ServerAddr, clockRefuse.data(), clockRefuse.size());
    check_msg(h.client->lastRefusal() == sc::Refusal::Clock && h.client->refuseServerTime() == h.serverNow &&
                  h.client->stats().refuseAccepted == 1 && h.client->isPending(),
              "valid Clock REFUSE recorded without aborting Pending");

    // Align client clock and retry: next INIT succeeds and clears lastRefusal.
    h.clientNow = h.serverNow;
    h.client->tick();   // retryMs = 1000, elapsed 4000000 > pendingTimeoutMs (6000), so start() fresh
    REQUIRE(h.client->start());
    const uint32_t activeIdx = h.client->pendingIndex();
    // Inject a forged REFUSE Full while Pending, BEFORE delivering the real REPLY.
    auto forgedRefuse = makeRefuseFrame(activeIdx, sc::Refusal::Full, false, 0);
    h.client->receive(ServerAddr, forgedRefuse.data(), forgedRefuse.size());
    check_msg(h.client->isPending() && h.client->lastRefusal() == sc::Refusal::Full,
              "forged REFUSE does not tear down Pending");
    // Now real server receives INIT and sends REPLY -> still establishes and clears lastRefusal!
    h.server->receive(ClientAddr, h.clientOut.back().second.data(), h.clientOut.back().second.size());
    h.client->receive(ServerAddr, h.serverOut.back().second.data(), h.serverOut.back().second.size());
    check_msg(h.client->isLive() && h.client->lastRefusal() == sc::Refusal::None,
              "genuine REPLY completes despite forged REFUSE");

    // REFUSE arriving while Live is ignored and never disrupts the live session.
    auto liveRefuse = makeRefuseFrame(h.client->localIndex(), sc::Refusal::InUse, false, 0);
    h.client->receive(ServerAddr, liveRefuse.data(), liveRefuse.size());
    check_msg(h.client->isLive() && h.client->lastRefusal() == sc::Refusal::None &&
                  h.client->stats().unexpectedRefuse == 1,
              "REFUSE while Live ignored");
}

// DATA authentication, replay refusal, out-of-order acceptance, forged-counter lockout resistance, and inner v2 check.
static void dataAuthReplayAndInnerEnvelope() {
    Harness h;
    h.initDefault();
    size_t cCur = 0, sCur = 0;
    h.connect(cCur, sCur);

    const auto p1 = makeV2Inner(24, 1);
    const auto p2 = makeV2Inner(28, 2);
    const auto p3 = makeV2Inner(32, 3);
    REQUIRE(h.server->sendData(h.client->playerId(), ClientAddr, p1.data(), p1.size()));
    const auto d1 = h.serverOut[sCur++].second;
    REQUIRE(h.server->sendData(h.client->playerId(), ClientAddr, p2.data(), p2.size()));
    const auto d2 = h.serverOut[sCur++].second;
    REQUIRE(h.server->sendData(h.client->playerId(), ClientAddr, p3.data(), p3.size()));
    const auto d3 = h.serverOut[sCur++].second;

    // Tampered DATA (flipped byte in payload / tag) is refused and never delivered.
    auto tampered = d1;
    tampered[sl::HeaderSize + 2] ^= 0x55;
    h.client->receive(ServerAddr, tampered.data(), tampered.size());
    check_msg(h.clientIn.empty() && h.client->stats().authFailed == 1, "tampered DATA refused");

    // Forged huge counter fails auth without moving the replay window.
    auto forgedHuge = d1;
    setLE(forgedHuge, 12, 5000000ULL, 8);
    h.client->receive(ServerAddr, forgedHuge.data(), forgedHuge.size());
    check_msg(h.clientIn.empty() && h.client->stats().authFailed == 2, "forged huge counter refused");

    // Wrong/stale localIndex refused as wrongIndex.
    auto wrongIdx = d1;
    setLE(wrongIdx, 8, h.client->localIndex() ^ 0x10u, 4);
    h.client->receive(ServerAddr, wrongIdx.data(), wrongIdx.size());
    check_msg(h.clientIn.empty() && h.client->stats().wrongIndex == 1, "wrong-index DATA refused");

    // Out-of-order valid DATA (d3, then d1, then d2) all authenticate and deliver!
    h.client->receive(ServerAddr, d3.data(), d3.size());
    h.client->receive(ServerAddr, d1.data(), d1.size());
    h.client->receive(ServerAddr, d2.data(), d2.size());
    REQUIRE(h.clientIn.size() == 3);
    check_msg(h.clientIn[0].second == p3 && h.clientIn[1].second == p1 && h.clientIn[2].second == p2,
              "out-of-order authenticated DATA delivered");

    // Replayed DATA (d1, d2, d3 again) refused and never delivered a second time.
    h.client->receive(ServerAddr, d1.data(), d1.size());
    h.client->receive(ServerAddr, d2.data(), d2.size());
    h.client->receive(ServerAddr, d3.data(), d3.size());
    check_msg(h.clientIn.size() == 3 && h.client->stats().replay == 3, "replayed DATA refused");

    // Non-v2 inner payload sealed by server is refused before delivery when requireBroadcastInner is true.
    const std::vector<uint8_t> notV2{'D', 'S', 'R', '1', 1, 0, 1, 0, 9, 9};
    REQUIRE(h.server->sendData(h.client->playerId(), ClientAddr, notV2.data(), notV2.size()));
    const auto dNotV2 = h.serverOut[sCur++].second;
    h.client->receive(ServerAddr, dNotV2.data(), dNotV2.size());
    check_msg(h.clientIn.size() == 3 && h.client->stats().badInner == 1, "non-v2 inbound inner refused");

    // Outbound non-v2 inner payload is refused without sending.
    const size_t sentBefore = h.clientOut.size();
    check_msg(!h.client->sendInner(notV2.data(), notV2.size()) && h.clientOut.size() == sentBefore &&
                  h.client->stats().outboundBadInner == 1,
              "non-v2 outbound inner refused");
}

// Never fall back to plaintext: Idle, Pending, Live (always sealed), oversize/empty failure, expired, closed.
static void noPlaintextFallbackAndExpiry() {
    // 1. Idle and Pending drop without plaintext; Live seals; oversize/empty drop without plaintext; close wipes.
    {
        Harness h;
        h.initDefault();
        const auto inner = makeV2Inner(24, 5);

        // Idle
        check_msg(!h.client->sendInner(inner.data(), inner.size()) && h.clientOut.empty(),
                  "sendInner while Idle sends nothing");
        check_msg(h.client->stats().outboundNotLive == 1, "outboundNotLive counted while Idle");

        // Pending
        REQUIRE(h.client->start());
        REQUIRE(h.clientOut.size() == 1);
        check_msg(!h.client->sendInner(inner.data(), inner.size()) && h.clientOut.size() == 1,
                  "sendInner while Pending sends nothing");
        check_msg(h.client->stats().outboundNotLive == 2, "outboundNotLive counted while Pending");

        // Establish Live
        size_t cCur = 0, sCur = 0;
        h.pump(cCur, sCur);
        REQUIRE(h.client->isLive());

        // Live: every emitted frame is valid version 4 DATA and opens on the real Dispatcher.
        REQUIRE(h.client->sendInner(inner.data(), inner.size()));
        const auto& wire = h.clientOut.back().second;
        sl::Frame f{};
        check_msg(sl::parse(wire.data(), wire.size(), f) == sl::Error::None && f.header.kind == sl::Kind::Data,
                  "Live sendInner emits sealed version 4 DATA");
        h.pump(cCur, sCur);
        REQUIRE(h.serverIn.size() == 1 && h.serverIn[0].second == inner);

        // Oversize (> 1200) and empty payloads fail and emit nothing (never plaintext).
        const auto big = makeV2Inner(sl::MaxInner + 1, 7);
        const size_t beforeFail = h.clientOut.size();
        check_msg(!h.client->sendInner(big.data(), big.size()) && h.clientOut.size() == beforeFail,
                  "oversize inner fails without plaintext");
        check_msg(!h.client->sendInner(nullptr, 0) && h.clientOut.size() == beforeFail,
                  "empty inner fails without plaintext");
        check_msg(h.client->stats().outboundFailed == 2, "outboundFailed counted");

        // Maximum 1200-byte v2 inner datagram succeeds and opens on server.
        const auto exactMax = makeV2Inner(sl::MaxInner, 9);
        REQUIRE(h.client->sendInner(exactMax.data(), exactMax.size()));
        check_msg(h.clientOut.back().second.size() == sl::MaxDatagram, "1200-byte inner produces 1236-byte DATA");
        h.pump(cCur, sCur);
        REQUIRE(h.serverIn.size() == 2 && h.serverIn[1].second == exactMax);

        // close() transitions to Idle, refuses outbound sendInner and inbound DATA.
        REQUIRE(h.server->sendData(h.client->playerId(), ClientAddr, inner.data(), inner.size()));
        const auto afterCloseData = h.serverOut[sCur++].second;
        h.client->close();
        check_msg(h.client->state() == sc::State::Idle && !h.client->isLive(), "close transitions to Idle");
        const size_t beforeClosedSend = h.clientOut.size();
        check_msg(!h.client->sendInner(inner.data(), inner.size()) && h.clientOut.size() == beforeClosedSend,
                  "sendInner after close drops without plaintext");
        h.client->receive(ServerAddr, afterCloseData.data(), afterCloseData.size());
        check_msg(h.clientIn.empty() && h.client->stats().unexpectedData == 1,
                  "inbound DATA after close refused");
    }

    // 2. Session inactivity expiry (sessionTimeoutMs).
    {
        Harness h;
        auto ccfg = h.defaultClientConfig();
        ccfg.sessionTimeoutMs = 5000;
        h.init(h.defaultServerConfig(), ccfg);
        size_t cCur = 0, sCur = 0;
        h.connect(cCur, sCur);
        h.clientNow += 4999;
        h.client->tick();
        check_msg(h.client->isLive(), "session still live just before sessionTimeoutMs");
        h.clientNow += 1;
        h.client->tick();
        check_msg(h.client->state() == sc::State::Idle && h.client->stats().sessionExpired == 1,
                  "session expires at sessionTimeoutMs");
        const size_t before = h.clientOut.size();
        const auto inner = makeV2Inner(16, 1);
        check_msg(!h.client->sendInner(inner.data(), inner.size()) && h.clientOut.size() == before,
                  "expired session drops outbound without plaintext");
    }

    // 3. P2 lifetime expiry (even while server DATA keeps arriving within sessionTimeoutMs).
    {
        Harness h;
        auto scfg = h.defaultServerConfig();
        scfg.lifetimeSeconds = 5;   // 5000 ms lifetime
        auto ccfg = h.defaultClientConfig();
        ccfg.sessionTimeoutMs = 10000;
        h.init(scfg, ccfg);
        size_t cCur = 0, sCur = 0;
        h.connect(cCur, sCur);
        const auto ping = makeV2Inner(16, 3);
        // Keep DATA flowing at +2s and +4s so inactivity timer never triggers.
        for (int step = 0; step < 2; ++step) {
            h.clientNow += 2000;
            h.serverNow += 2000;
            REQUIRE(h.server->sendData(h.client->playerId(), ClientAddr, ping.data(), ping.size()));
            h.pump(cCur, sCur);
            h.client->tick();
            check_msg(h.client->isLive(), "live within P2 lifetime");
        }
        // Advance past 5000 ms total lifetime: must expire on tick!
        h.clientNow += 1000;
        h.client->tick();
        check_msg(h.client->state() == sc::State::Idle && h.client->stats().lifetimeExpired == 1,
                  "session expires at P2 lifetime even with active DATA");
    }
}

int main() {
    try {
        appendixVectorRoundTrip();
        configAndHookValidation();
        keySourceAndClientIndex();
        boundedPendingRetriesAndTimeout();
        staleAddressFramingAndPlaintextRefusal();
        replyAuthenticationAndP2Validation();
        refuseHandlingAndResistance();
        dataAuthReplayAndInnerEnvelope();
        noPlaintextFallbackAndExpiry();
        if (failures) {
            std::fprintf(stderr, "sealed_client tests failed: %u\n", failures);
            return 1;
        }
        std::puts("sealed_client tests passed");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "sealed_client tests failed: %s\n", e.what());
        return 1;
    }
}
