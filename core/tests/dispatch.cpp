// The server side of the version 4 sealed transport, without a socket (dispatch.h; docs/design/transport-security.md
// on the design/st-transport branch). The Appendix A handshake and first DATA datagram travel through the dispatcher
// byte for byte; framing and 1..1200-byte inner round trips; the INIT/REPLY/DATA lifecycle with the injected clock,
// randomness and credential validator; authentication before P1 is read; the clock window and its REFUSE; the client
// key cache (bounded, filled only after authentication, expired on time); malformed and stale inputs; one session per
// player; the bounded table and the pending/live timers; DATA replay, reordering and the forged-counter lock-out; and
// the source address reported to the caller without a roaming decision. Each protection has a mutant.
#include "../dispatch.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <deque>
#include <set>
#include <string>
#include <utility>
#include <vector>
#define TEST_LABEL "dispatch"
#include "../../common/test_support.h"

namespace dp = ds::dispatch;
namespace sl = ds::seal;
namespace ks = ds::keyschedule;
namespace hs = ds::handshake;
namespace ss = ds::session;
using ks::Key;
using ks::KeySize;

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
static Key keyFrom(uint8_t seed) {
    Key k{};
    for (size_t i = 0; i < KeySize; ++i) k[i] = uint8_t(seed * 37 + i * 13 + 1);
    return k;
}
static void append(std::vector<uint8_t>& out, const std::vector<uint8_t>& in) { out.insert(out.end(), in.begin(), in.end()); }
static void setLE(std::vector<uint8_t>& b, size_t at, uint64_t v, unsigned n) {
    for (unsigned i = 0; i < n; ++i) b[at + i] = uint8_t(v >> (8 * i));
}
static uint64_t getLE(const std::vector<uint8_t>& b, size_t at, unsigned n) {
    uint64_t v = 0;
    for (unsigned i = 0; i < n; ++i) v |= uint64_t(b[at + i]) << (8 * i);
    return v;
}
// The 20-byte version 4 header of a kind (seal.h), written the way the design lays it out.
static std::vector<uint8_t> header(sl::Kind kind, uint32_t index, uint64_t counter) {
    std::vector<uint8_t> b(sl::HeaderSize, 0);
    b[0] = 'D'; b[1] = 'S'; b[2] = 'R'; b[3] = '1';
    b[4] = uint8_t(sl::Version); b[5] = uint8_t(sl::Version >> 8);
    b[6] = uint8_t(kind); b[7] = 0;
    setLE(b, 8, index, 4);
    setLE(b, 12, counter, 8);
    return b;
}
static dp::Address address(uint16_t port) { return dp::Address{0x7f000001u, port}; }

// Appendix A values (docs/design/transport-security.md, "Appendix A: test vectors"); RFC 7748 public documentation
// keys used only in tests.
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

static hs::P1 makeP1(uint64_t id, const char* token, uint64_t time) {
    hs::P1 p;
    p.time = time;
    p.playerId = id;
    const size_t n = std::min(std::strlen(token), p.token.size());
    std::memcpy(p.token.data(), token, n);
    p.gameBuild = 13300582;
    for (size_t i = 0; i < p.modBuild.size(); ++i) p.modBuild[i] = uint8_t(0x10 + i);
    p.protoLow = 1;
    p.protoHigh = 1;
    p.role = hs::Role::Mod;
    return p;
}
static hs::P1 appendixP1() { return makeP1(0x0123456789abULL, "kat-token-0123456789", 1795900000000ULL); }

// The injected clock, random source, credential validator, and the two outbound sinks, recorded for the test.
struct Fixture {
    uint64_t now = 1000000;
    bool scripted = false;
    std::deque<std::vector<uint8_t>> randomScript;
    uint64_t rng = 0x9e3779b97f4a7c15ULL;
    bool accept = true;
    unsigned validatorCalls = 0;
    uint64_t lastPlayer = 0;
    std::array<uint8_t, KeySize> lastToken{};
    std::vector<std::pair<dp::Address, std::vector<uint8_t>>> sent;
    std::vector<std::pair<uint64_t, std::vector<uint8_t>>> delivered;

    void fill(uint8_t* p, size_t n) {
        if (scripted) {
            REQUIRE(!randomScript.empty());
            auto b = std::move(randomScript.front());
            randomScript.pop_front();
            REQUIRE(b.size() == n);
            std::memcpy(p, b.data(), n);
            return;
        }
        for (size_t i = 0; i < n; ++i) {
            rng ^= rng << 13;
            rng ^= rng >> 7;
            rng ^= rng << 17;
            p[i] = uint8_t(rng >> 32);
        }
    }
    dp::Hooks hooks() {
        return dp::Hooks{
            [this] { return now; },
            [this](uint8_t* p, size_t n) { fill(p, n); },
            [this](uint64_t id, const std::array<uint8_t, KeySize>& token) {
                ++validatorCalls;
                lastPlayer = id;
                lastToken = token;
                return accept;
            }};
    }
    dp::Dispatcher::Send sendHook() {
        return [this](const dp::Address& to, const uint8_t* p, size_t n) {
            sent.emplace_back(to, std::vector<uint8_t>(p, p + n));
        };
    }
    dp::Dispatcher::Deliver deliverHook() {
        return [this](uint64_t player, const dp::Address&, const uint8_t* p, size_t n) {
            delivered.emplace_back(player, std::vector<uint8_t>(p, p + n));
        };
    }
};

static dp::Config config() {
    dp::Config c;
    c.staticSecret = ServerSecret;
    c.staticPublic = ServerPublic;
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

// One client end: builds INIT, accepts REPLY and seals DATA, all through the same core headers the dispatcher uses.
struct Client {
    Key serverPublic;
    Key ephemeralSecret;
    uint32_t ci;
    ks::Handshake handshake;
    ss::Session session;
    bool ready = false;

    Client(const Key& S, const Key& e, uint32_t index) : serverPublic(S), ephemeralSecret(e), ci(index) {}

    std::vector<uint8_t> buildInit(const hs::P1& p1) {
        auto hdr = header(sl::Kind::Init, ci, 0);
        CHECK(ks::begin(handshake, serverPublic) == ks::Error::None);
        Key E{};
        CHECK(ks::initiatorInit(handshake, ephemeralSecret, hdr.data(), E) == ks::Error::None);
        uint8_t c1[hs::InitCipherSize] = {};
        CHECK(hs::sealInit(handshake, p1, c1) == hs::Error::None);
        std::vector<uint8_t> out = hdr;
        out.insert(out.end(), E.begin(), E.end());
        out.insert(out.end(), c1, c1 + sizeof c1);
        return out;
    }
    // The same INIT with an arbitrary 128-byte plaintext (for a valid tag over a malformed P1).
    std::vector<uint8_t> buildInitRaw(const uint8_t plain[hs::P1Size]) {
        auto hdr = header(sl::Kind::Init, ci, 0);
        CHECK(ks::begin(handshake, serverPublic) == ks::Error::None);
        Key E{};
        CHECK(ks::initiatorInit(handshake, ephemeralSecret, hdr.data(), E) == ks::Error::None);
        uint8_t c1[hs::InitCipherSize] = {};
        hs::seal(c1, handshake.handshakeKey.bytes, 0, handshake.transcript.data(), ks::HashSize, plain, hs::P1Size);
        CHECK(ks::mixInitCiphertext(handshake, c1, sizeof c1) == ks::Error::None);
        std::vector<uint8_t> out = hdr;
        out.insert(out.end(), E.begin(), E.end());
        out.insert(out.end(), c1, c1 + sizeof c1);
        return out;
    }
    hs::P2 acceptReply(const std::vector<uint8_t>& reply) {
        hs::P2 p2{};
        if (reply.size() != sl::ReplySize) return p2;
        Key F{};
        std::memcpy(F.data(), reply.data() + sl::HeaderSize, KeySize);
        if (ks::initiatorReply(handshake, ephemeralSecret, F, reply.data()) != ks::Error::None) return p2;
        if (hs::openReply(handshake, reply.data() + sl::HeaderSize + KeySize, hs::ReplyCipherSize, p2) !=
            hs::Error::None)
            return p2;
        ks::SessionKeys keys;
        if (ks::sessionKeys(handshake, keys) != ks::Error::None) return p2;
        if (ss::establish(handshake, ss::Side::Client, ci, p2.serverIndex, session) != ss::Error::None) return p2;
        ready = true;
        return p2;
    }
    std::vector<uint8_t> sealInner(const std::vector<uint8_t>& inner) {
        sl::Buffer out;
        CHECK(ss::seal(session, inner.data(), inner.size(), out) == ss::Error::None);
        return out;
    }
    std::vector<uint8_t> sealInnerAt(uint64_t counter, const std::vector<uint8_t>& inner) {
        sl::Buffer out;
        CHECK(ss::sealAt(session, counter, inner.data(), inner.size(), out) == ss::Error::None);
        return out;
    }
};

static const uint8_t* ptr(const std::vector<uint8_t>& b) { return b.empty() ? nullptr : b.data(); }

// Sends a valid INIT and returns the one reply the dispatcher produced (or empty when it produced none).
static std::vector<uint8_t> initAndReply(dp::Dispatcher& d, Fixture& fx, Client& client, const hs::P1& p1,
                                         const dp::Address& from = address(4000)) {
    const auto init = client.buildInit(p1);
    const size_t before = fx.sent.size();
    d.receive(from, init.data(), init.size());
    if (fx.sent.size() != before + 1) return {};
    return fx.sent.back().second;
}

static void appendixVector() {
    Fixture fx;
    fx.now = 1795900000123ULL;
    fx.scripted = true;
    fx.randomScript.push_back(unhex("88776655"));           // allocateIndex: si little endian
    fx.randomScript.push_back(unhex(ServerEphemeralHex));   // the server's ephemeral secret f
    dp::Config cfg = config();
    dp::Dispatcher d(cfg, fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client client(ServerPublic, K(BobSecretHex), Ci);
    const hs::P1 p1 = appendixP1();
    const auto init = client.buildInit(p1);

    std::vector<uint8_t> expectedInit = unhex(InitHeaderHex);
    append(expectedInit, unhex(BobPublicHex));
    append(expectedInit, unhex(C1Hex));
    check_msg(init == expectedInit, "appendix INIT bytes");

    const dp::Address from = address(5000);
    d.receive(from, init.data(), init.size());
    REQUIRE(fx.sent.size() == 1);
    std::vector<uint8_t> expectedReply = unhex(ReplyHeaderHex);
    append(expectedReply, unhex(ServerEphemeralPublicHex));
    append(expectedReply, unhex(C2Hex));
    check_msg(fx.sent[0].first == from, "reply address");
    check_msg(fx.sent[0].second == expectedReply, "appendix REPLY bytes");

    const hs::P2 p2 = client.acceptReply(expectedReply);
    check_msg(client.ready, "client opens the appendix REPLY");
    check_msg(p2.serverIndex == Si && p2.serverTime == fx.now && p2.lifetime == 3600 && p2.features == 0 &&
                  p2.protocol == 1,
              "appendix P2 fields");
    check_msg(fx.validatorCalls == 1 && fx.lastPlayer == p1.playerId &&
                  !std::memcmp(fx.lastToken.data(), p1.token.data(), p1.token.size()),
              "credential validator sees the authenticated identity");

    const std::vector<uint8_t> inner = unhex("4453523102000000");
    const auto data = client.sealInnerAt(1, inner);
    check_msg(data == unhex(DataHex), "appendix first DATA bytes");
    d.receive(from, data.data(), data.size());
    REQUIRE(fx.delivered.size() == 1);
    check_msg(fx.delivered[0].first == p1.playerId && fx.delivered[0].second == inner, "first DATA delivered");
    check_msg(d.stats().init == 1 && d.stats().data == 1 && d.stats().pending == 1 && d.stats().established == 1 &&
                  d.stats().delivered == 1,
              "appendix lifecycle counters");
    check_msg(d.isLive(Si) && d.playerOf(Si) == p1.playerId, "the session is live with the authenticated player");
}

static void lifecycleAndSizes() {
    Fixture fx;
    dp::Config cfg = config();
    cfg.maxSessions = 4;
    dp::Dispatcher d(cfg, fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client client(ServerPublic, keyFrom(1), 0x0a0b0c0d);
    const hs::P1 p1 = makeP1(0x1111, "token", fx.now);
    const auto reply = initAndReply(d, fx, client, p1);
    REQUIRE(!reply.empty());
    check_msg(reply.size() == sl::ReplySize && reply.size() < sl::InitSize, "REPLY is smaller than INIT");
    const hs::P2 p2 = client.acceptReply(reply);
    check_msg(client.ready && p2.serverIndex != 0, "client completes the handshake");
    check_msg(d.known(p2.serverIndex) && d.pending() == 1 && d.live() == 0 && !d.isLive(p2.serverIndex),
              "the session starts pending");
    check_msg(d.playerOf(p2.serverIndex) == p1.playerId, "player identity is the authenticated P1 id");

    const dp::Address from = address(4100);
    const std::vector<uint8_t> first{0x01, 0x02, 0x03};
    auto data = client.sealInner(first);
    d.receive(from, data.data(), data.size());
    require_msg(fx.delivered.size() == 1, "first DATA delivered");
    check_msg(fx.delivered[0].first == p1.playerId && fx.delivered[0].second == first, "first DATA bytes and player");
    check_msg(d.isLive(p2.serverIndex) && d.live() == 1 && d.pending() == 0, "first DATA makes the session live");
    check_msg(d.stats().established == 1 && d.stats().delivered == 1, "established/delivered counters");

    // 1..1200-byte inner datagrams round trip; the 1200-byte maximum is the largest the envelope can carry.
    for (size_t n : {size_t(2), size_t(255), size_t(1200)}) {
        std::vector<uint8_t> inner(n);
        for (size_t i = 0; i < n; ++i) inner[i] = uint8_t(i * 7 + 3);
        auto datagram = client.sealInner(inner);
        check_msg(datagram.size() == sl::HeaderSize + n + sl::TagBytes, "DATA frame size");
        const size_t before = fx.delivered.size();
        d.receive(from, datagram.data(), datagram.size());
        check_msg(fx.delivered.size() == before + 1 && fx.delivered.back().second == inner, "inner datagram round trip");
    }
    // A frame one byte too long is refused; the inner limit is 1200.
    const std::vector<uint8_t> biggest(1200, 0x5a);
    auto maxData = client.sealInner(biggest);
    auto tooLong = maxData;
    tooLong.push_back(0);
    const size_t delivered = fx.delivered.size();
    d.receive(from, tooLong.data(), tooLong.size());
    check_msg(fx.delivered.size() == delivered, "an oversized DATA frame is refused");
    d.receive(from, maxData.data(), maxData.size());
    check_msg(fx.delivered.size() == delivered + 1 && fx.delivered.back().second == biggest, "1200-byte inner accepted");
}

static void malformedFrames() {
    Fixture fx;
    dp::Dispatcher d(config(), fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client client(ServerPublic, keyFrom(2), 0x0b0b0b0b);
    const auto init = client.buildInit(makeP1(0x2222, "token", fx.now));
    REQUIRE(init.size() == sl::InitSize);

    std::vector<std::vector<uint8_t>> samples;
    samples.push_back({});
    samples.push_back(std::vector<uint8_t>(19, 0));
    { auto b = init; b.resize(b.size() - 1); samples.push_back(std::move(b)); }
    { auto b = init; b.push_back(0); samples.push_back(std::move(b)); }
    { auto b = init; b[0] ^= 0x20; samples.push_back(std::move(b)); }
    { auto b = init; b[5] = 1; samples.push_back(std::move(b)); }
    { auto b = init; b[6] = 0; samples.push_back(std::move(b)); }
    { auto b = init; b[7] = 1; samples.push_back(std::move(b)); }
    { auto b = init; setLE(b, 12, 1, 8); samples.push_back(std::move(b)); }
    { auto b = header(sl::Kind::Data, 1, 0); b.insert(b.end(), 8, 0); samples.push_back(std::move(b)); }
    { auto b = header(sl::Kind::Data, 1, 1); b.insert(b.end(), sl::MaxDatagram + 1 - b.size(), 0);
      samples.push_back(std::move(b)); }

    for (const auto& sample : samples) {
        const size_t sent = fx.sent.size();
        const size_t delivered = fx.delivered.size();
        const uint64_t malformed = d.stats().malformed;
        d.receive(address(4200), ptr(sample), sample.size());
        check_msg(fx.sent.size() == sent && fx.delivered.size() == delivered, "malformed frame is dropped");
        check_msg(d.stats().malformed == malformed + 1, "malformed frame is counted");
    }

    // A server never processes REPLY or REFUSE; both are counted as the wrong kind and nothing else happens.
    Client other(ServerPublic, keyFrom(3), 0x0c0c0c0c);
    auto good = initAndReply(d, fx, other, makeP1(0x3333, "token", fx.now));
    REQUIRE(good.size() == sl::ReplySize);
    {   // a REPLY frame
        const uint64_t wrong = d.stats().wrongKind;
        const uint64_t data = d.stats().data;
        d.receive(address(4201), good.data(), good.size());
        check_msg(d.stats().wrongKind == wrong + 1 && d.stats().data == data, "a REPLY is the wrong kind");
    }
    {   // a REFUSE frame
        const std::vector<uint8_t> refuse = sl::encode({sl::Kind::Refuse, 0, 7, 0}, unhex("01000000").data(), 4, nullptr);
        const uint64_t wrong = d.stats().wrongKind;
        d.receive(address(4202), refuse.data(), refuse.size());
        check_msg(d.stats().wrongKind == wrong + 1, "a REFUSE is the wrong kind");
    }
}

static void clockWindow() {
    const struct Case {
        uint64_t timeOffset;
        bool refused;
    } cases[] = {{uint64_t(-60001), true}, {uint64_t(-60000), false}, {uint64_t(60000), false}, {uint64_t(60001), true}};
    for (const auto& c : cases) {
        Fixture fx;
        fx.now = 2000000;
        dp::Dispatcher d(config(), fx.hooks(), fx.sendHook(), fx.deliverHook());
        Client client(ServerPublic, keyFrom(uint8_t(10 + (c.refused ? 1 : 0))), 0x0d0d0d0d);
        const uint64_t time = uint64_t(int64_t(fx.now) + int64_t(c.timeOffset));
        const auto init = client.buildInit(makeP1(0x4444, "token", time));
        d.receive(address(4300), init.data(), init.size());
        REQUIRE(fx.sent.size() == 1);
        const auto& reply = fx.sent[0].second;
        if (c.refused) {
            check_msg(reply.size() == sl::RefuseTimeSize && reply.size() < init.size(), "clock REFUSE is 32 bytes");
            check_msg(reply[6] == uint8_t(sl::Kind::Refuse), "clock refusal kind");
            check_msg(getLE(reply, 8, 4) == 0x0d0d0d0d && reply[20] == uint8_t(dp::Refusal::Clock),
                      "clock REFUSE carries the client index and reason clock");
            check_msg(getLE(reply, 24, 8) == fx.now, "clock REFUSE carries the server's time");
            check_msg(d.sessions() == 0 && fx.validatorCalls == 0 && d.stats().clockRefused == 1,
                      "a stale INIT creates no session and asks no credential");
        } else {
            check_msg(reply.size() == sl::ReplySize, "an INIT at the clock-window edge is accepted");
            const hs::P2 p2 = client.acceptReply(reply);
            check_msg(client.ready && p2.serverIndex != 0 && d.sessions() == 1, "edge INIT completes");
        }
    }
}

static void authenticationBeforeIdentity() {
    Fixture fx;
    dp::Dispatcher d(config(), fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client client(ServerPublic, keyFrom(20), 0x0e0e0e0e);
    auto init = client.buildInit(makeP1(0x5555, "token", fx.now));
    init.back() ^= 0x01;   // break c1's tag
    d.receive(address(4400), init.data(), init.size());
    check_msg(fx.sent.empty() && fx.delivered.empty(), "a bad INIT tag is dropped with no reply");
    check_msg(d.sessions() == 0 && d.replayCache() == 0, "a bad tag establishes no identity and fills no cache");
    check_msg(fx.validatorCalls == 0, "the credential validator is not asked before authentication");
    check_msg(d.stats().badTag == 1, "the bad INIT tag is counted");
}

static void malformedPlaintext() {
    // A valid tag over a P1 the decoder refuses: padding and role, then player id 0 (a valid encoding but not an id).
    Fixture fx;
    dp::Dispatcher d(config(), fx.hooks(), fx.sendHook(), fx.deliverHook());
    {
        Client client(ServerPublic, keyFrom(21), 0x0f0f0f0f);
        uint8_t plain[hs::P1Size] = {};
        hs::encodeP1(makeP1(0x6666, "token", fx.now), plain);
        plain[hs::P1Size - 1] = 1;   // nonzero padding
        const auto init = client.buildInitRaw(plain);
        d.receive(address(4500), init.data(), init.size());
        check_msg(fx.sent.empty() && d.sessions() == 0 && d.stats().badPlaintext == 1,
                  "nonzero P1 padding is refused after authentication");
        check_msg(fx.validatorCalls == 0 && d.replayCache() == 0, "a malformed P1 is not admitted or cached");
    }
    {
        Client client(ServerPublic, keyFrom(22), 0x10101010);
        uint8_t plain[hs::P1Size] = {};
        hs::encodeP1(makeP1(0x6667, "token", fx.now), plain);
        plain[72] = 0;   // no role
        const auto init = client.buildInitRaw(plain);
        d.receive(address(4501), init.data(), init.size());
        check_msg(fx.sent.empty() && d.sessions() == 0 && d.stats().badPlaintext == 2,
                  "an unknown P1 role is refused");
    }
    {
        Client client(ServerPublic, keyFrom(23), 0x11111111);
        const auto init = client.buildInit(makeP1(0, "token", fx.now));
        d.receive(address(4502), init.data(), init.size());
        check_msg(fx.sent.empty() && d.sessions() == 0 && d.stats().missingPlayer == 1,
                  "player id 0 is not an identity");
        check_msg(fx.validatorCalls == 0, "player id 0 is refused before the credential validator");
    }
}

static void initialIndexZero() {
    Fixture fx;
    dp::Dispatcher d(config(), fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client client(ServerPublic, keyFrom(24), 0);   // ci = 0 is not a session index
    const auto init = client.buildInit(makeP1(0x7777, "token", fx.now));
    d.receive(address(4600), init.data(), init.size());
    check_msg(fx.sent.empty() && d.sessions() == 0 && d.stats().malformed == 1,
              "an INIT with index 0 is refused");
}

static void credentialRefusal() {
    Fixture fx;
    fx.accept = false;
    dp::Dispatcher d(config(), fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client client(ServerPublic, keyFrom(25), 0x12121212);
    const auto init = client.buildInit(makeP1(0x8888, "wrong", fx.now));
    d.receive(address(4700), init.data(), init.size());
    check_msg(fx.sent.empty() && d.sessions() == 0 && d.stats().badToken == 1,
              "a refused credential gets silence and no session");
    check_msg(fx.validatorCalls == 1 && fx.lastPlayer == 0x8888, "the validator was asked once for the authenticated id");
}

static void replayedInit() {
    Fixture fx;
    dp::Dispatcher d(config(), fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client client(ServerPublic, keyFrom(26), 0x13131313);
    const auto init = client.buildInit(makeP1(0x9999, "token", fx.now));
    d.receive(address(4800), init.data(), init.size());
    REQUIRE(fx.sent.size() == 1);
    REQUIRE(fx.validatorCalls == 1 && d.sessions() == 1);
    const size_t sent = fx.sent.size();
    d.receive(address(4800), init.data(), init.size());
    check_msg(fx.sent.size() == sent, "a replayed INIT gets no second reply");
    check_msg(d.sessions() == 1 && d.stats().replayedInit == 1 && fx.validatorCalls == 1,
              "the replay cache refuses the INIT after authentication and before the credential");
}

static void cacheExpiry() {
    Fixture fx;
    dp::Config cfg = config();
    cfg.replayCacheMs = 50;
    cfg.pendingMs = 100000;
    cfg.sessionTimeoutMs = 100000;
    dp::Dispatcher d(cfg, fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client client(ServerPublic, keyFrom(27), 0x14141414);
    const auto init = client.buildInit(makeP1(0xaaaa, "token", fx.now));
    d.receive(address(4900), init.data(), init.size());
    REQUIRE(fx.sent.size() == 1 && d.sessions() == 1);
    fx.now += 1000;
    d.tick();
    check_msg(d.replayCache() == 0, "a client key expires from the replay cache");
    const size_t sent = fx.sent.size();
    d.receive(address(4900), init.data(), init.size());
    REQUIRE(fx.sent.size() == sent + 1);
    const auto& reply = fx.sent.back().second;
    check_msg(reply.size() == sl::RefuseSize && reply[20] == uint8_t(dp::Refusal::InUse),
              "after cache expiry the same INIT meets the one-session rule");
    check_msg(d.stats().inUseRefused == 1 && d.sessions() == 1, "in-use refusal counted, one session kept");
}

static void oneSessionPerPlayer() {
    Fixture fx;
    dp::Dispatcher d(config(), fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client first(ServerPublic, keyFrom(28), 0x15151515);
    REQUIRE(initAndReply(d, fx, first, makeP1(0xbbbb, "token", fx.now)).size() == sl::ReplySize);
    REQUIRE(d.sessions() == 1);
    Client second(ServerPublic, keyFrom(29), 0x16161616);
    const auto reply = initAndReply(d, fx, second, makeP1(0xbbbb, "token", fx.now));
    REQUIRE(reply.size() == sl::RefuseSize);
    check_msg(reply[20] == uint8_t(dp::Refusal::InUse) && reply.size() < sl::InitSize, "a second session for the player is refused in use");
    check_msg(d.sessions() == 1 && d.stats().inUseRefused == 1, "the one-session rule keeps the table at one");
}

static void boundedSessionTable() {
    Fixture fx;
    dp::Config cfg = config();
    cfg.maxSessions = 2;
    dp::Dispatcher d(cfg, fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client a(ServerPublic, keyFrom(30), 0x17171717);
    Client b(ServerPublic, keyFrom(31), 0x18181818);
    Client c(ServerPublic, keyFrom(32), 0x19191919);
    REQUIRE(initAndReply(d, fx, a, makeP1(0xcc01, "token", fx.now)).size() == sl::ReplySize);
    REQUIRE(initAndReply(d, fx, b, makeP1(0xcc02, "token", fx.now)).size() == sl::ReplySize);
    REQUIRE(d.sessions() == 2);
    const auto reply = initAndReply(d, fx, c, makeP1(0xcc03, "token", fx.now));
    REQUIRE(reply.size() == sl::RefuseSize);
    check_msg(reply[20] == uint8_t(dp::Refusal::Full), "a full table refuses with reason full");
    check_msg(d.sessions() == 2 && d.stats().fullRefused == 1, "the session table stays at its bound");
}

static void indexUniqueness() {
    Fixture fx;
    dp::Config cfg = config();
    cfg.maxSessions = 24;
    cfg.maxReplayCache = 64;
    dp::Dispatcher d(cfg, fx.hooks(), fx.sendHook(), fx.deliverHook());
    std::set<uint32_t> indexes;
    for (int i = 0; i < 20; ++i) {
        Client client(ServerPublic, keyFrom(uint8_t(40 + i)), uint32_t(0x2000 + i));
        const auto reply = initAndReply(d, fx, client, makeP1(uint64_t(0xdd00 + i), "token", fx.now));
        REQUIRE(reply.size() == sl::ReplySize);
        const hs::P2 p2 = client.acceptReply(reply);
        REQUIRE(client.ready);
        check_msg(p2.serverIndex != 0, "a server index is nonzero");
        check_msg(indexes.insert(p2.serverIndex).second, "server indexes are distinct");
    }
    check_msg(d.sessions() == 20, "twenty bounded sessions");
}

static void timers() {
    {   // pending sessions expire; a live session uses its own, larger silence window
        Fixture fx;
        dp::Config cfg = config();
        cfg.pendingMs = 1000;
        cfg.sessionTimeoutMs = 10000;
        dp::Dispatcher d(cfg, fx.hooks(), fx.sendHook(), fx.deliverHook());
        Client client(ServerPublic, keyFrom(60), 0x1a1a1a1a);
        REQUIRE(initAndReply(d, fx, client, makeP1(0xee01, "token", fx.now)).size() == sl::ReplySize);
        REQUIRE(d.sessions() == 1 && d.pending() == 1);
        fx.now += 5000;
        d.tick();
        check_msg(d.sessions() == 0 && d.stats().expired == 1, "a pending session expires after pendingMs");
    }
    {   // live sessions expire after sessionTimeoutMs of silence
        Fixture fx;
        dp::Config cfg = config();
        cfg.pendingMs = 10000;
        cfg.sessionTimeoutMs = 1000;
        dp::Dispatcher d(cfg, fx.hooks(), fx.sendHook(), fx.deliverHook());
        Client client(ServerPublic, keyFrom(61), 0x1b1b1b1b);
        const auto reply = initAndReply(d, fx, client, makeP1(0xee02, "token", fx.now));
        REQUIRE(reply.size() == sl::ReplySize);
        const hs::P2 p2 = client.acceptReply(reply);
        REQUIRE(client.ready);
        const std::vector<uint8_t> inner{0x42};
        auto data = client.sealInner(inner);
        d.receive(address(5000), data.data(), data.size());
        REQUIRE(d.isLive(p2.serverIndex));
        fx.now += 5000;
        d.tick();
        check_msg(d.sessions() == 0 && d.stats().expired == 1, "a silent live session expires after sessionTimeoutMs");
    }
}

static void dataRefusals() {
    Fixture fx;
    dp::Dispatcher d(config(), fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client client(ServerPublic, keyFrom(70), 0x1c1c1c1c);
    const auto reply = initAndReply(d, fx, client, makeP1(0xffff, "token", fx.now));
    REQUIRE(reply.size() == sl::ReplySize);
    const hs::P2 p2 = client.acceptReply(reply);
    REQUIRE(client.ready);
    check_msg(d.known(p2.serverIndex), "the server holds the established session index");
    const dp::Address from = address(5100);
    const std::vector<uint8_t> inner{0xde, 0xad, 0xbe, 0xef};
    const auto good = client.sealInnerAt(1, inner);

    {   // a changed tag is refused and does not move the replay window
        auto forged = good;
        forged.back() ^= 0x01;
        const size_t delivered = fx.delivered.size();
        d.receive(from, forged.data(), forged.size());
        check_msg(fx.delivered.size() == delivered && d.stats().authFailed == 1, "a forged DATA tag is not delivered");
    }
    {   // a forged huge counter must not lock the real sender out: the header check, then the tag, then mark
        auto forged = good;
        setLE(forged, 12, 1000000000000ULL, 8);
        const size_t delivered = fx.delivered.size();
        d.receive(from, forged.data(), forged.size());
        check_msg(fx.delivered.size() == delivered, "a forged huge counter is refused");
        d.receive(from, good.data(), good.size());
        check_msg(fx.delivered.size() == delivered + 1 && fx.delivered.back().second == inner,
                  "the real sender still opens after a forged counter");
    }
    {   // a replay of the same counter is refused
        const size_t delivered = fx.delivered.size();
        d.receive(from, good.data(), good.size());
        check_msg(fx.delivered.size() == delivered && d.stats().replay == 1, "a replayed DATA is not delivered");
    }
    {   // out of order inside the window is accepted
        auto two = client.sealInnerAt(2, {0x02});
        auto three = client.sealInnerAt(3, {0x03});
        const size_t delivered = fx.delivered.size();
        d.receive(from, three.data(), three.size());
        d.receive(from, two.data(), two.size());
        check_msg(fx.delivered.size() == delivered + 2 && d.stats().delivered == delivered + 2,
                  "DATA out of order inside the window is delivered");
    }
    {   // an unknown session index is dropped before the tag
        auto other = good;
        setLE(other, 8, 0x12345678u, 4);
        const size_t delivered = fx.delivered.size();
        const uint64_t unknown = d.stats().unknownIndex;
        d.receive(from, other.data(), other.size());
        check_msg(fx.delivered.size() == delivered && d.stats().unknownIndex == unknown + 1,
                  "a DATA for an unknown index is dropped");
    }
    {   // one-byte cuts and extensions are refused
        const size_t delivered = fx.delivered.size();
        auto shortFrame = client.sealInnerAt(4, {0x04});
        shortFrame.pop_back();
        d.receive(from, shortFrame.data(), shortFrame.size());
        auto longFrame = client.sealInnerAt(5, {0x05});
        longFrame.push_back(0);
        d.receive(from, longFrame.data(), longFrame.size());
        check_msg(fx.delivered.size() == delivered, "cut and extended DATA frames are refused");
    }
}

static void sourceReportedNotDecided() {
    // The adapter looks a session up by index and reports the datagram's source; it stores no roaming decision.
    Fixture fx;
    dp::Dispatcher d(config(), fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client client(ServerPublic, keyFrom(80), 0x1d1d1d1d);
    const auto reply = initAndReply(d, fx, client, makeP1(0xabcd, "token", fx.now), address(6000));
    REQUIRE(reply.size() == sl::ReplySize);
    const hs::P2 p2 = client.acceptReply(reply);
    REQUIRE(client.ready);
    const auto data = client.sealInnerAt(1, {0x99});
    d.receive(address(6001), data.data(), data.size());
    REQUIRE(fx.delivered.size() == 1);
    check_msg(fx.delivered[0].first == 0xabcd, "the delivered player is the session's authenticated id");
    check_msg(d.isLive(p2.serverIndex), "the session is independent of the source address");
}

static void responsesSealedToTheBoundSource() {
    // A response goes back only to the address the session's first authenticated DATA came from, sealed with the
    // session's s2c key and its own counter. A missing session, another address or a payload that cannot be sealed
    // produces no datagram at all: the dispatcher has no plaintext fallback.
    Fixture fx;
    dp::Dispatcher d(config(), fx.hooks(), fx.sendHook(), fx.deliverHook());
    Client client(ServerPublic, keyFrom(81), 0x2e2e2e2e);
    const dp::Address bound = address(7000);
    const auto reply = initAndReply(d, fx, client, makeP1(0x1234, "token", fx.now), bound);
    REQUIRE(reply.size() == sl::ReplySize);
    client.acceptReply(reply);
    REQUIRE(client.ready);
    const auto data = client.sealInnerAt(1, {0x11});
    const size_t deliveredBefore = fx.delivered.size();
    d.receive(bound, data.data(), data.size());
    REQUIRE(fx.delivered.size() == deliveredBefore + 1);

    // The first response is a DATA frame naming the client's index with counter 1, and the client opens it.
    const std::vector<uint8_t> first{0x21, 0x22, 0x23};
    const size_t before = fx.sent.size();
    CHECK(d.sendData(0x1234, bound, first.data(), first.size()));
    REQUIRE(fx.sent.size() == before + 1);
    CHECK(fx.sent.back().first == bound);
    sl::Frame frame{};
    REQUIRE(sl::parse(fx.sent.back().second.data(), fx.sent.back().second.size(), frame) == sl::Error::None);
    CHECK(frame.header.kind == sl::Kind::Data && frame.header.index == client.ci && frame.header.counter == 1);
    sl::Buffer opened;
    CHECK(ss::open(client.session, fx.sent.back().second.data(), fx.sent.back().second.size(), opened) ==
          ss::Error::None);
    CHECK(opened == first);
    // The same server datagram is a replay to the client, and the next response uses the next counter.
    sl::Buffer again;
    CHECK(ss::open(client.session, fx.sent.back().second.data(), fx.sent.back().second.size(), again) ==
          ss::Error::Replay);

    const std::vector<uint8_t> second{0x31, 0x32};
    CHECK(d.sendData(0x1234, bound, second.data(), second.size()));
    REQUIRE(fx.sent.size() == before + 2);
    REQUIRE(sl::parse(fx.sent.back().second.data(), fx.sent.back().second.size(), frame) == sl::Error::None);
    CHECK(frame.header.counter == 2);
    CHECK(ss::open(client.session, fx.sent.back().second.data(), fx.sent.back().second.size(), opened) ==
          ss::Error::None);
    CHECK(opened == second);

    // No session for that player: nothing at all, not plaintext.
    size_t sent = fx.sent.size();
    CHECK(!d.sendData(0x9999, bound, first.data(), first.size()));
    CHECK(fx.sent.size() == sent && d.stats().outboundNoSession == 1);
    // Another address than the session's first authenticated DATA: refused.
    CHECK(!d.sendData(0x1234, address(7001), first.data(), first.size()));
    CHECK(fx.sent.size() == sent && d.stats().outboundWrongSource == 1);
    // A payload that cannot be sealed is dropped and does not consume a counter.
    std::vector<uint8_t> big(sl::MaxInner + 1, 0x5a);
    CHECK(!d.sendData(0x1234, bound, big.data(), big.size()));
    CHECK(fx.sent.size() == sent && d.stats().outboundFailed == 1);
    const std::vector<uint8_t> third{0x41};
    CHECK(d.sendData(0x1234, bound, third.data(), third.size()));
    REQUIRE(fx.sent.size() == sent + 1);
    REQUIRE(sl::parse(fx.sent.back().second.data(), fx.sent.back().second.size(), frame) == sl::Error::None);
    CHECK(frame.header.counter == 3);
    CHECK(ss::open(client.session, fx.sent.back().second.data(), fx.sent.back().second.size(), opened) ==
          ss::Error::None);
    CHECK(opened == third);
}

int main() {
    appendixVector();
    lifecycleAndSizes();
    malformedFrames();
    clockWindow();
    authenticationBeforeIdentity();
    malformedPlaintext();
    initialIndexZero();
    credentialRefusal();
    replayedInit();
    cacheExpiry();
    oneSessionPerPlayer();
    boundedSessionTable();
    indexUniqueness();
    timers();
    dataRefusals();
    sourceReportedNotDecided();
    responsesSealedToTheBoundSource();
    if (failures) {
        std::fprintf(stderr, "dispatch: %u failure(s)\n", failures);
        return 1;
    }
    std::printf("dispatch tests passed\n");
    return 0;
}
