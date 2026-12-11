// The opt-in version 4 relay adapter (sealed.h) over the existing relay core and the core's socket-free dispatcher,
// with an injected clock, randomness, credential validator and transport: a sealed client's INIT/REPLY/DATA reach the
// relay's player slots; the inner HELLO binds the handshake's player id without its own token; PUBLISH and the other
// messages are attributed to that id and no other; a session does not roam; plaintext cannot take a sealed slot back;
// a sealed BYE needs no token; the dispatcher's session/replay limits and the relay's rate hold; and the version 3
// presence and version 2 broadcast paths are left to the existing listener.
#include "sealed.h"
#include "../core/core.h"
#include "../core/sealed_broadcast.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#define TEST_LABEL "sealed"
#include "../common/test_support.h"

namespace dp = ds::dispatch;
namespace sl = ds::seal;
namespace ks = ds::keyschedule;
namespace hs = ds::handshake;
namespace ss = ds::session;
namespace bc = ds::broadcast;
namespace sc = ds::sealed_client;
namespace pr = world::presence;
using ds::relay::Buffer;
using ks::Key;
using ks::KeySize;
using world::Relay;
using world::RelayAddress;
using world::RelayConfig;

// The adapter's callbacks capture `this`; a copy or move would leave them pointing at the old object.
static_assert(!std::is_copy_constructible_v<world::SealedRelay> && !std::is_copy_assignable_v<world::SealedRelay>,
              "a SealedRelay must not be copied");
static_assert(!std::is_move_constructible_v<world::SealedRelay> && !std::is_move_assignable_v<world::SealedRelay>,
              "a SealedRelay must not be moved");
static_assert(!std::is_copy_constructible_v<sc::SealedBroadcast> && !std::is_copy_assignable_v<sc::SealedBroadcast>,
              "a SealedBroadcast must not be copied");
static_assert(!std::is_move_constructible_v<sc::SealedBroadcast> && !std::is_move_assignable_v<sc::SealedBroadcast>,
              "a SealedBroadcast must not be moved");

static Key keyFrom(uint8_t seed) {
    Key k{};
    for (size_t i = 0; i < k.size(); ++i) k[i] = uint8_t(seed * 37 + i * 13 + 1);
    return k;
}
// The 20-byte version 4 header of a kind (seal.h), written the way the design lays it out.
static std::vector<uint8_t> header(sl::Kind kind, uint32_t index, uint64_t counter) {
    std::vector<uint8_t> b(sl::HeaderSize, 0);
    b[0] = 'D'; b[1] = 'S'; b[2] = 'R'; b[3] = '1';
    b[4] = uint8_t(sl::Version); b[5] = uint8_t(sl::Version >> 8);
    b[6] = uint8_t(kind); b[7] = 0;
    for (unsigned i = 0; i < 4; ++i) b[8 + i] = uint8_t(index >> (8 * i));
    for (unsigned i = 0; i < 8; ++i) b[12 + i] = uint8_t(counter >> (8 * i));
    return b;
}
static bc::Presence blockOf(const ds::State& s) {
    ds::Packet q;
    q.kind = ds::Kind::Presence;
    q.state = s;
    const auto b = ds::encode(q);
    return bc::presenceOf(b.data());
}
static ds::State standing(std::array<double, 3> at) {
    ds::State s;
    s.position = at;
    s.action = 3;
    return s;
}
static Buffer helloInner(uint64_t id, const std::string& token, std::array<double, 3> at) {
    bc::Hello h;
    h.base.id = id;
    h.base.token = token;
    h.base.nickname = "sealed";
    h.base.sequence = 1;
    h.base.havePosition = true;
    h.base.position = at;
    h.game = 13300582;
    return bc::encode(h);
}
static Buffer publishInner(uint64_t player, uint32_t sequence, uint64_t stamp, std::array<double, 3> at) {
    const auto block = blockOf(standing(at));
    bc::Update u;
    u.player = player;
    u.sequence = sequence;
    u.stamp = stamp;
    u.parts = bc::HasPresence;
    u.presence = block.data();
    return bc::encodePublish(u);
}
static Buffer byeInner(uint64_t player, const std::string& token) {
    ds::relay::Bye b;
    b.id = player;
    b.token = token;
    return bc::encodeBye(b);
}

// One client end: builds INIT, accepts REPLY and seals DATA through the same core headers the dispatcher uses.
struct Client {
    Key serverPublic, ephemeralSecret;
    uint32_t ci;
    ks::Handshake handshake;
    ss::Session session;
    bool ready = false;
    Client(const Key& S, uint8_t seed, uint32_t index) : serverPublic(S), ephemeralSecret(keyFrom(seed)), ci(index) {}
    std::vector<uint8_t> buildInit(const hs::P1& p1) {
        auto hdr = header(sl::Kind::Init, ci, 0);
        REQUIRE(ks::begin(handshake, serverPublic) == ks::Error::None);
        Key E{};
        REQUIRE(ks::initiatorInit(handshake, ephemeralSecret, hdr.data(), E) == ks::Error::None);
        uint8_t c1[hs::InitCipherSize] = {};
        REQUIRE(hs::sealInit(handshake, p1, c1) == hs::Error::None);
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
        if (ss::establish(handshake, ss::Side::Client, ci, p2.serverIndex, session) != ss::Error::None) return p2;
        ready = true;
        return p2;
    }
    Buffer sealInner(const Buffer& inner) {
        Buffer out;
        REQUIRE(ss::seal(session, inner.data(), inner.size(), out) == ss::Error::None);
        return out;
    }
};

// A relay and the adapter over it, both with in-memory sinks. Nothing here opens a socket and nothing reads the game.
struct Fixture {
    uint64_t now = 1000000;
    uint64_t rng = 0x9e3779b97f4a7c15ULL;
    bool accept = true;
    unsigned validatorCalls = 0;
    uint64_t lastPlayer = 0;
    Key serverSecret = keyFrom(99), serverPublic = ks::publicKey(serverSecret);
    RelayConfig relayConfig;
    std::unique_ptr<Relay> relay;
    std::unique_ptr<world::SealedRelay> sealed;
    std::vector<std::pair<RelayAddress, Buffer>> relayOut;   // plaintext WELCOME/FRAME/... the relay sent
    std::vector<std::pair<RelayAddress, Buffer>> sealedOut;  // REPLY/REFUSE the dispatcher sent

    explicit Fixture(size_t maxSessions = 8, uint32_t broadcastRate = 100,
                     std::function<void(RelayConfig&)> tweak = {}) {
        relayConfig.token = "plain-group";
        relayConfig.seed = 1;
        relayConfig.maxPlayers = 16;
        relayConfig.broadcastRate = broadcastRate;
        relayConfig.flushMs = 0;   // a FRAME is sent as soon as it is filled, so a test needs no clock step
        if (tweak) tweak(relayConfig);
        relay = std::make_unique<Relay>(relayConfig, [this](const RelayAddress& a, const uint8_t* d, size_t n) {
            relayOut.emplace_back(a, Buffer(d, d + n));
        });
        dp::Config c;
        c.staticSecret = serverSecret;
        c.staticPublic = serverPublic;
        c.maxSessions = maxSessions;
        c.maxReplayCache = 32;
        c.pendingMs = 5000;
        c.sessionTimeoutMs = 10000;
        c.replayCacheMs = 120000;
        c.clockWindowMs = 60000;
        c.lifetimeSeconds = 3600;
        c.features = 0;
        c.protocol = 1;
        world::SealedConfig sc;
        sc.dispatch = c;
        sc.random = [this](uint8_t* p, size_t n) {
            for (size_t i = 0; i < n; ++i) {
                rng ^= rng << 13;
                rng ^= rng >> 7;
                rng ^= rng << 17;
                p[i] = uint8_t(rng >> 32);
            }
        };
        sc.validate = [this](uint64_t id, const std::array<uint8_t, 32>&) {
            ++validatorCalls;
            lastPlayer = id;
            return accept;
        };
        sealed = std::make_unique<world::SealedRelay>(std::move(sc), *relay,
                                                      [this](const RelayAddress& a, const uint8_t* d, size_t n) {
                                                          sealedOut.emplace_back(a, Buffer(d, d + n));
                                                      });
        // The opt-in socket/datagram seam: a relay owner wires version 4 to the adapter once. Unset in every server
        // default, so the old paths and malformed count are unchanged there.
        relay->setSealedReceiver([this](const RelayAddress& a, const uint8_t* d, size_t n, uint64_t t) {
            sealed->receive(a, d, n, t);
        });
        // The opt-in outbound seam: responses to a sealed slot go back through the adapter, never the plaintext sink.
        relay->setSealedSender([this](uint64_t id, const RelayAddress& a, const uint8_t* d, size_t n) {
            return sealed->send(id, a, d, n);
        });
    }
    // The handshake takes the injected clock from receive(), so `now` must be the same for the client's P1.
    bool connect(Client& client, uint64_t playerId, const RelayAddress& from, const std::string& token = "") {
        hs::P1 p1;
        p1.time = now;
        p1.playerId = playerId;
        const size_t n = std::min(token.size(), p1.token.size());
        std::memcpy(p1.token.data(), token.data(), n);
        p1.gameBuild = 13300582;
        for (size_t i = 0; i < p1.modBuild.size(); ++i) p1.modBuild[i] = uint8_t(0x20 + i);
        p1.protoLow = 1;
        p1.protoHigh = 1;
        p1.role = hs::Role::Mod;
        const auto init = client.buildInit(p1);
        const size_t before = sealedOut.size();
        if (!sealed->receive(from, init.data(), init.size(), now)) return false;
        if (sealedOut.size() != before + 1) return false;
        if (sealedOut.back().second.size() == sl::ReplySize) client.acceptReply(sealedOut.back().second);
        return client.ready;
    }
    bool sendInner(Client& client, const RelayAddress& from, const Buffer& inner) {
        const auto data = client.sealInner(inner);
        return sealed->receive(from, data.data(), data.size(), now);
    }
};

static const RelayAddress Address1{0x0a000001u, 40000};
static const RelayAddress Address2{0x0a000002u, 40001};
static const RelayAddress Address3{0x0a000003u, 40002};

// Opens every new sealed DATA datagram addressed to `to` with that client's session, in order, so its replay window
// stays in step with the server's counters. Returns the inner datagrams; fills `counters` with the DATA counters.
static std::vector<Buffer> drainSealed(Fixture& f, Client& c, const RelayAddress& to, size_t& from,
                                       std::vector<uint64_t>* counters = nullptr) {
    std::vector<Buffer> out;
    while (from < f.sealedOut.size()) {
        const auto& [address, bytes] = f.sealedOut[from++];
        if (!(address == to)) continue;
        sl::Frame frame{};
        REQUIRE(sl::parse(bytes.data(), bytes.size(), frame) == sl::Error::None);
        CHECK(frame.header.kind == sl::Kind::Data);
        if (counters) counters->push_back(frame.header.counter);
        Buffer inner;
        REQUIRE(ss::open(c.session, bytes.data(), bytes.size(), inner) == ss::Error::None);
        out.push_back(std::move(inner));
    }
    return out;
}

static size_t sealedTo(const Fixture& f, size_t from, const RelayAddress& to) {
    size_t n = 0;
    for (size_t i = from; i < f.sealedOut.size(); ++i)
        if (f.sealedOut[i].first == to) ++n;
    return n;
}

static bool carriesUpdateFrom(const std::vector<Buffer>& inners, uint64_t source) {
    for (const auto& bytes : inners) {
        bc::Message m;
        if (bc::parse(bytes.data(), bytes.size(), m) != ds::relay::Error::None || m.type != bc::Type::Frame) continue;
        for (const auto& u : m.frame.entries)
            if (u.player == source) return true;
    }
    return false;
}

static bool countersContiguous(const std::vector<uint64_t>& counters) {
    if (counters.empty()) return false;
    for (size_t i = 0; i < counters.size(); ++i)
        if (counters[i] != i + 1) return false;
    return true;
}

// Two sealed clients at two addresses: WELCOME and the relay's other responses go back sealed, on each session's own
// counter, and an update one publishes reaches the other. Nothing for either sealed slot goes to the plaintext sink.
static void outboundTwoClientRoundTrip() {
    Fixture f;
    Client a(f.serverPublic, 20, 0x10101010), b(f.serverPublic, 21, 0x20202020);
    REQUIRE(f.connect(a, 30, Address1));
    REQUIRE(f.connect(b, 31, Address2));
    size_t markA = f.sealedOut.size(), markB = f.sealedOut.size();
    std::vector<uint64_t> countersA, countersB;

    REQUIRE(f.sendInner(a, Address1, helloInner(30, "", {0, 0, 0})));
    const auto welcomeA = drainSealed(f, a, Address1, markA, &countersA);
    REQUIRE(welcomeA.size() == 1);
    bc::Message m;
    REQUIRE(bc::parse(welcomeA[0].data(), welcomeA[0].size(), m) == ds::relay::Error::None);
    CHECK(m.type == bc::Type::Welcome && m.welcome.base.id == 30);

    // B joins next to A: B's WELCOME is sealed to B and A is told of him (a ROSTER, also sealed).
    REQUIRE(f.sendInner(b, Address2, helloInner(31, "", {0, 0, 0})));
    const auto welcomeB = drainSealed(f, b, Address2, markB, &countersB);
    bool sawWelcomeB = false;
    for (const auto& bytes : welcomeB) {
        bc::Message w;
        if (bc::parse(bytes.data(), bytes.size(), w) == ds::relay::Error::None && w.type == bc::Type::Welcome &&
            w.welcome.base.id == 31)
            sawWelcomeB = true;
    }
    CHECK(sawWelcomeB);
    drainSealed(f, a, Address1, markA, &countersA);   // A's ROSTER and any state, opening in order.

    // A publishes; B receives it as a sealed FRAME. B publishes; A receives it. Both addresses work in both ways.
    markB = f.sealedOut.size();
    REQUIRE(f.sendInner(a, Address1, publishInner(30, 1, f.now, {0, 0, 0})));
    CHECK(carriesUpdateFrom(drainSealed(f, b, Address2, markB, &countersB), 30));
    markA = f.sealedOut.size();
    REQUIRE(f.sendInner(b, Address2, publishInner(31, 2, f.now, {0, 0, 0})));
    CHECK(carriesUpdateFrom(drainSealed(f, a, Address1, markA, &countersA), 31));

    // Every response to a session used the next counter of that session: 1, 2, 3, ...
    CHECK(countersContiguous(countersA));
    CHECK(countersContiguous(countersB));
    // The relay never sent a sealed slot's datagram down the plaintext sink.
    for (const auto& [to, bytes] : f.relayOut) CHECK(!(to == Address1 || to == Address2));
}

// No response to a sealed slot is ever plaintext: a wrong address, a missing/expired session and a payload that does
// not seal all drop, and a relay response after the session expired is dropped (the relay slot is still there).
static void outboundRefusesAndDropsWithoutPlaintext() {
    Fixture f(8, 100, [](RelayConfig& c) { c.timeoutMs = 600000; });
    Client a(f.serverPublic, 30, 0x30303030);
    REQUIRE(f.connect(a, 40, Address1));
    size_t mark = f.sealedOut.size();
    REQUIRE(f.sendInner(a, Address1, helloInner(40, "", {0, 0, 0})));   // the mark advances below
    REQUIRE(drainSealed(f, a, Address1, mark).size() == 1);   // the WELCOME

    const std::vector<uint8_t> payload{1, 2, 3};
    size_t sent = f.sealedOut.size();
    CHECK(!f.sealed->send(40, Address2, payload.data(), payload.size()));   // not the session's source
    CHECK(f.sealedOut.size() == sent && f.sealed->dispatchStats().outboundWrongSource == 1);
    CHECK(!f.sealed->send(9999, Address1, payload.data(), payload.size()));   // no session
    CHECK(f.sealedOut.size() == sent && f.sealed->dispatchStats().outboundNoSession == 1);
    std::vector<uint8_t> big(sl::MaxInner + 1, 0x5a);
    CHECK(!f.sealed->send(40, Address1, big.data(), big.size()));   // the payload does not seal
    CHECK(f.sealedOut.size() == sent && f.sealed->dispatchStats().outboundFailed == 1);

    // Expire the dispatcher session only; the relay slot stays (its timeout is much longer).
    f.now += 15000;
    f.sealed->tick(f.now);
    CHECK(f.sealed->sessions() == 0 && f.relay->known(40));
    const auto before = f.sealed->dispatchStats().outboundNoSession;
    Client b(f.serverPublic, 31, 0x31313131);
    REQUIRE(f.connect(b, 41, Address2));
    size_t markA = f.sealedOut.size(), markB = f.sealedOut.size();
    REQUIRE(f.sendInner(b, Address2, helloInner(41, "", {0, 0, 0})));
    CHECK(!drainSealed(f, b, Address2, markB).empty());   // the new session's WELCOME is sealed
    CHECK(sealedTo(f, markA, Address1) == 0);             // nothing sealed to the old slot
    CHECK(f.sealed->dispatchStats().outboundNoSession > before);
    CHECK(f.relay->stats().sealedDropped > 0);            // the relay tried to tell the old slot and dropped it
    for (const auto& [to, bytes] : f.relayOut) CHECK(!(to == Address1));   // and never in plaintext
}

// A relay-level refusal to an authenticated sealed HELLO is sealed too, never plaintext.
static void sealedOriginRefusalIsSealed() {
    Fixture f(8, 100, [](RelayConfig& c) {
        c.pinBuild = true;
        c.game = 1;   // the sealed client's HELLO says 13300582
    });
    Client c(f.serverPublic, 32, 0x32323232);
    REQUIRE(f.connect(c, 50, Address1));
    size_t mark = f.sealedOut.size();
    REQUIRE(f.sendInner(c, Address1, helloInner(50, "", {0, 0, 0})));
    const auto refused = drainSealed(f, c, Address1, mark);
    REQUIRE(refused.size() == 1);
    bc::Message m;
    REQUIRE(bc::parse(refused[0].data(), refused[0].size(), m) == ds::relay::Error::None);
    CHECK(m.type == bc::Type::Refused && m.refused.reason == bc::Refusal::Build);
    CHECK(!f.relay->known(50) && f.relay->stats().refused == 1);
    for (const auto& [to, bytes] : f.relayOut) CHECK(!(to == Address1));
}

// A plaintext player (version 2, the legacy listener) is unaffected: its answers still use the plaintext sink, and a
// sealed client's answers still use the adapter. The two paths do not cross.
static void legacyPlaintextPlayerKeepsThePlainSink() {
    Fixture f;
    Client a(f.serverPublic, 35, 0x35353535);
    REQUIRE(f.connect(a, 70, Address1));
    size_t mark = f.sealedOut.size();
    REQUIRE(f.sendInner(a, Address1, helloInner(70, "", {0, 0, 0})));
    REQUIRE(drainSealed(f, a, Address1, mark).size() == 1);
    const size_t plainMark = f.relayOut.size();
    const auto plain = helloInner(71, "plain-group", {0, 0, 0});
    f.relay->receive(Address3, plain.data(), plain.size(), f.now);
    CHECK(f.relay->known(71));
    bool welcome = false;
    for (size_t i = plainMark; i < f.relayOut.size(); ++i) {
        bc::Message m;
        const auto& [to, bytes] = f.relayOut[i];
        if (to == Address3 && bc::parse(bytes.data(), bytes.size(), m) == ds::relay::Error::None &&
            m.type == bc::Type::Welcome && m.welcome.base.id == 71)
            welcome = true;
    }
    CHECK(welcome);
    CHECK(f.relay->stats().sealedReceived == 1);   // the plaintext HELLO never reached the adapter
    CHECK(sealedTo(f, 0, Address3) == 0);         // and nothing to the plaintext player was sealed
}

// An authenticated second id from a sealed slot's address cannot take (replace, cross) that slot.
static void secondAuthenticatedIdCannotTakeSealedAddress() {
    Fixture f;
    Client a(f.serverPublic, 33, 0x33333333), b(f.serverPublic, 34, 0x34343434);
    REQUIRE(f.connect(a, 60, Address1));
    REQUIRE(f.sendInner(a, Address1, helloInner(60, "", {0, 0, 0})));
    REQUIRE(f.relay->known(60));
    REQUIRE(f.connect(b, 61, Address1));   // the same address, a different handshake and player id
    const auto crossed = f.relay->stats().sealedCrossed;
    const size_t mark = f.sealedOut.size();
    REQUIRE(f.sendInner(b, Address1, helloInner(61, "", {0, 0, 0})));
    CHECK(f.relay->stats().sealedCrossed == crossed + 1);
    CHECK(f.relay->known(60) && !f.relay->known(61));
    CHECK(f.relay->players() == 1);
    CHECK(sealedTo(f, mark, Address1) == 0);   // no WELCOME or other response for the second id
    for (const auto& [to, bytes] : f.relayOut) CHECK(!(to == Address1));
}

// The dispatcher authenticates the player; the inner HELLO binds it to a relay slot although its token is wrong.
static void helloBindsAndIgnoresInnerToken() {
    Fixture f;
    Client c(f.serverPublic, 1, 0x11111111);
    REQUIRE(f.connect(c, 7, Address1));
    CHECK(f.validatorCalls == 1 && f.lastPlayer == 7);
    CHECK(f.sealed->sessions() == 1 && f.sealed->dispatchStats().pending == 1);
    size_t mark = f.sealedOut.size();
    CHECK(f.sendInner(c, Address1, helloInner(7, "not-the-relay-token", {1, 0, 2})));
    CHECK(f.sealed->live() == 1);
    CHECK(f.relay->known(7));
    CHECK(f.relay->players() == 1);
    CHECK(f.relay->stats().sealedReceived == 1 && f.relay->stats().sealedSpoofed == 0);
    CHECK(f.sealed->stats().delivered == 1);
    bool welcome = false;
    for (const auto& bytes : drainSealed(f, c, Address1, mark)) {
        bc::Message m;
        if (bc::parse(bytes.data(), bytes.size(), m) == ds::relay::Error::None && m.type == bc::Type::Welcome &&
            m.welcome.base.id == 7)
            welcome = true;
    }
    CHECK(welcome);
    for (const auto& [to, bytes] : f.relayOut) CHECK(!(to == Address1));   // and never plaintext
}

// The relay's opt-in seam routes version 4 to the adapter: an INIT written to Relay::receive is answered, not malformed.
static void relaySeamRoutesVersion4() {
    Fixture f;
    Client c(f.serverPublic, 80, 0x12345678);
    hs::P1 p1;
    p1.time = f.now;
    p1.playerId = 25;
    p1.gameBuild = 13300582;
    p1.protoLow = 1;
    p1.protoHigh = 1;
    p1.role = hs::Role::Mod;
    const auto init = c.buildInit(p1);
    const size_t before = f.sealedOut.size();
    f.relay->receive(Address1, init.data(), init.size(), f.now);
    REQUIRE(f.sealedOut.size() == before + 1);
    CHECK(f.sealedOut.back().second.size() == sl::ReplySize);
    c.acceptReply(f.sealedOut.back().second);
    CHECK(c.ready && f.sealed->sessions() == 1);
}

// The first authenticated DATA must be HELLO: a PUBLISH before it has no slot and is dropped, not attributed.
static void firstInnerMustBeHello() {
    Fixture f;
    Client c(f.serverPublic, 2, 0x22222222);
    REQUIRE(f.connect(c, 8, Address1));
    CHECK(f.sendInner(c, Address1, publishInner(8, 1, f.now, {0, 0, 0})));
    CHECK(!f.relay->known(8));
    CHECK(f.relay->stats().sealedUnknown == 1 && f.relay->stats().published == 0);
    CHECK(f.sendInner(c, Address1, helloInner(8, "", {0, 0, 0})));
    CHECK(f.sendInner(c, Address1, publishInner(8, 1, f.now, {0, 0, 0})));
    CHECK(f.relay->known(8) && f.relay->stats().published == 1);
}

// PUBLISH and HELLO naming another player than the handshake proved are refused, never re-attributed.
static void namedAnotherPlayerRefused() {
    Fixture f;
    Client a(f.serverPublic, 3, 0x33333333);
    Client b(f.serverPublic, 4, 0x44444444);
    REQUIRE(f.connect(a, 10, Address1));
    REQUIRE(f.connect(b, 11, Address2));
    REQUIRE(f.sendInner(a, Address1, helloInner(10, "", {0, 0, 0})));
    REQUIRE(f.sendInner(b, Address2, helloInner(11, "", {0, 0, 0})));
    const uint64_t published = f.relay->stats().published;
    CHECK(f.sendInner(b, Address2, publishInner(10, 1, f.now, {0, 0, 0})));
    CHECK(f.relay->stats().sealedSpoofed == 1);
    CHECK(f.relay->stats().published == published);
    CHECK(f.sendInner(b, Address2, helloInner(10, "", {0, 0, 0})));
    CHECK(f.relay->stats().sealedSpoofed == 2);
    CHECK(f.relay->known(10) && f.relay->known(11));
}

// A session stays at the address of its first authenticated DATA; there is no roaming at this layer.
static void noRoaming() {
    Fixture f;
    Client c(f.serverPublic, 5, 0x55555555);
    REQUIRE(f.connect(c, 12, Address1));
    REQUIRE(f.sendInner(c, Address1, helloInner(12, "", {0, 0, 0})));
    const uint64_t published = f.relay->stats().published;
    CHECK(f.sendInner(c, Address2, publishInner(12, 1, f.now, {0, 0, 0})));
    CHECK(f.relay->stats().sealedMoved == 1);
    CHECK(f.relay->stats().published == published);
    CHECK(f.relay->known(12));
}

// A sealed slot is not taken by the plaintext token path: no HELLO, from either address, can replace it.
static void plaintextCannotTakeSealedSlot() {
    Fixture f;
    Client c(f.serverPublic, 6, 0x66666666);
    REQUIRE(f.connect(c, 13, Address1));
    REQUIRE(f.sendInner(c, Address1, helloInner(13, "", {0, 0, 0})));
    const auto other = helloInner(13, "plain-group", {0, 0, 0});
    f.relay->receive(Address2, other.data(), other.size(), f.now);
    CHECK(f.relay->stats().sealedPlaintext == 1);
    CHECK(f.relay->known(13) && f.relay->players() == 1);
    const auto sameAddress = helloInner(14, "plain-group", {0, 0, 0});
    f.relay->receive(Address1, sameAddress.data(), sameAddress.size(), f.now);
    CHECK(f.relay->stats().sealedPlaintext == 2);
    CHECK(f.relay->known(13) && !f.relay->known(14));
}

// The handshake already spoke for the player, so a sealed BYE needs no inner token.
static void sealedByeNeedsNoToken() {
    Fixture f;
    Client c(f.serverPublic, 7, 0x77777777);
    REQUIRE(f.connect(c, 14, Address1));
    REQUIRE(f.sendInner(c, Address1, helloInner(14, "", {0, 0, 0})));
    REQUIRE(f.relay->known(14));
    CHECK(f.sendInner(c, Address1, byeInner(14, "")));
    CHECK(!f.relay->known(14));
    CHECK(f.relay->players() == 0);
}

// The dispatcher's bounded session table and the relay's per-player rate still apply to the sealed path.
static void sessionAndRateLimits() {
    {
        Fixture f(1);
        Client a(f.serverPublic, 8, 0x88888888);
        Client b(f.serverPublic, 9, 0x99999999);
        REQUIRE(f.connect(a, 20, Address1));
        CHECK(!f.connect(b, 21, Address2));
        REQUIRE(!f.sealedOut.empty());
        CHECK(f.sealed->dispatchStats().fullRefused == 1);
        CHECK(f.sealedOut.back().second.size() == sl::RefuseSize || f.sealedOut.back().second.size() == sl::RefuseTimeSize);
        CHECK(f.relay->players() == 0);   // no inner HELLO arrived; nothing was attributed
    }
    {
        Fixture f(2);
        Client a(f.serverPublic, 10, 0xaaaaaaa1);
        Client b(f.serverPublic, 11, 0xaaaaaaa2);
        REQUIRE(f.connect(a, 22, Address1));
        CHECK(!f.connect(b, 22, Address2));
        CHECK(f.sealed->dispatchStats().inUseRefused == 1);
    }
    {
        Fixture f(8, 10);
        Client c(f.serverPublic, 12, 0xbbbbbbb1);
        REQUIRE(f.connect(c, 23, Address1));
        REQUIRE(f.sendInner(c, Address1, helloInner(23, "", {0, 0, 0})));
        for (uint32_t i = 1; i <= 40; ++i) f.sendInner(c, Address1, publishInner(23, i, f.now, {0, 0, 0}));
        CHECK(f.relay->stats().rateDropped > 0);
        CHECK(f.relay->stats().published <= 10);
    }
}

// Version 3 presence and version 2 broadcast are not consumed by the adapter: the existing listener still takes them.
static void v3AndV2StayOnTheOldListener() {
    Fixture f;
    pr::Header h;
    h.type = pr::Type::Hello;
    h.sender = 1;
    h.sequence = 1;
    std::array<uint8_t, pr::HelloBody> body{};
    const auto v3 = pr::seal(h, body.data(), body.size(), pr::keyOf("link-key"));
    CHECK(!world::isSealed(v3.data(), v3.size()));
    CHECK(!f.sealed->receive(Address1, v3.data(), v3.size(), f.now));
    CHECK(f.sealed->dispatchStats().received == 0);
    const auto v2 = helloInner(99, "plain-group", {0, 0, 0});
    CHECK(!world::isSealed(v2.data(), v2.size()));
    CHECK(!f.sealed->receive(Address2, v2.data(), v2.size(), f.now));
    CHECK(f.sealed->dispatchStats().received == 0);
    f.relay->receive(Address2, v2.data(), v2.size(), f.now);
    CHECK(f.relay->known(99));
    CHECK(f.relay->stats().sealedReceived == 0);
    // A truncated version 4 datagram is still the dispatcher's: it counts it malformed instead of trying version 2/3.
    const std::array<uint8_t, 6> shortV4{'D', 'S', 'R', '1', uint8_t(sl::Version), 0};
    CHECK(world::isSealed(shortV4.data(), shortV4.size()));
    CHECK(f.sealed->receive(Address1, shortV4.data(), shortV4.size(), f.now));
    CHECK(f.sealed->dispatchStats().received == 1 && f.sealed->dispatchStats().malformed == 1);
}

// The credential policy is the caller's: a refused validator gets no reply and no session.
static void credentialRefused() {
    Fixture f;
    f.accept = false;
    Client c(f.serverPublic, 13, 0xccccccc1);
    CHECK(!f.connect(c, 24, Address1));
    CHECK(f.validatorCalls == 1);
    CHECK(f.sealedOut.empty());
    CHECK(f.sealed->sessions() == 0);
    CHECK(f.relay->players() == 0);
}

static const sc::Address RelayPeerAddr{0x7f000001u, 49100};
static const sc::Address StaleRelayPeerAddr{0x7f000002u, 49100};

// One real opt-in sealed broadcast peer (core/sealed_broadcast.h) bound to a fixture and a simulated client address.
struct PairedPeer {
    Fixture& fixture;
    RelayAddress localAddr;
    uint64_t rng;
    bool acceptP2 = true;
    unsigned p2Calls = 0;
    std::vector<std::pair<sc::Address, Buffer>> wireOut;
    std::unique_ptr<sc::SealedBroadcast> client;

    PairedPeer(Fixture& f, uint64_t playerId, const std::string& nickname, RelayAddress addr, uint64_t seed,
               uint32_t retryMs = 1000, uint32_t sessionTimeoutMs = 10000)
        : fixture(f), localAddr(addr), rng(seed) {
        sc::Config tc;
        tc.peer = RelayPeerAddr;
        tc.playerId = playerId;
        tc.gameBuild = 13300582;
        for (size_t i = 0; i < tc.modBuild.size(); ++i) tc.modBuild[i] = uint8_t(0x20 + i);
        tc.protoLow = 1;
        tc.protoHigh = 1;
        tc.role = hs::Role::Mod;
        tc.retryMs = retryMs;
        tc.maxInitRetries = 4;
        tc.pendingTimeoutMs = retryMs * 5;
        tc.sessionTimeoutMs = sessionTimeoutMs;

        sc::Hooks hooks{
            [this] { return fixture.now; },
            [this](uint8_t* p, size_t n) {
                for (size_t i = 0; i < n; ++i) {
                    rng ^= rng << 13;
                    rng ^= rng >> 7;
                    rng ^= rng << 17;
                    p[i] = uint8_t(rng >> 32);
                }
            },
            [this](sc::KeyMaterial& m) {
                m.serverStaticPublic = fixture.serverPublic;
                const char* pass = "paired-pass";
                std::memcpy(m.token.data(), pass, std::strlen(pass));
                return true;
            },
            [this](const hs::P2& p2) {
                ++p2Calls;
                return acceptP2 && p2.protocol == 1;
            }};

        bc::ClientConfig bcfg;
        bcfg.id = playerId;
        bcfg.token = "";   // empty inner token: the NK handshake authenticates the player
        bcfg.nickname = nickname;
        bcfg.game = 13300582;
        bcfg.helloMs = 500;
        bcfg.silentMs = 3000;
        bcfg.delayMs = 100;

        client = std::make_unique<sc::SealedBroadcast>(
            std::move(tc), std::move(hooks),
            [this](const sc::Address& to, const uint8_t* d, size_t n) {
                wireOut.emplace_back(to, Buffer(d, d + n));
            },
            std::move(bcfg));
    }
};

static void pumpPaired(Fixture& f, PairedPeer& a, size_t& aCur, PairedPeer& b, size_t& bCur, size_t& sCur) {
    for (unsigned round = 0; round < 32; ++round) {
        bool moved = false;
        while (aCur < a.wireOut.size()) {
            const auto& [to, bytes] = a.wireOut[aCur++];
            CHECK(to == RelayPeerAddr);
            CHECK(world::isSealed(bytes.data(), bytes.size()));   // every client wire datagram is version 4
            f.relay->receive(a.localAddr, bytes.data(), bytes.size(), f.now);
            moved = true;
        }
        while (bCur < b.wireOut.size()) {
            const auto& [to, bytes] = b.wireOut[bCur++];
            CHECK(to == RelayPeerAddr);
            CHECK(world::isSealed(bytes.data(), bytes.size()));   // every client wire datagram is version 4
            f.relay->receive(b.localAddr, bytes.data(), bytes.size(), f.now);
            moved = true;
        }
        while (sCur < f.sealedOut.size()) {
            const auto& [to, bytes] = f.sealedOut[sCur++];
            CHECK(world::isSealed(bytes.data(), bytes.size()));   // every server response to sealed slots is version 4
            if (to == a.localAddr) a.client->receive(RelayPeerAddr, bytes.data(), bytes.size());
            else if (to == b.localAddr) b.client->receive(RelayPeerAddr, bytes.data(), bytes.size());
            moved = true;
        }
        if (!moved) break;
    }
}

// Two real paired in-memory relay sessions: two ds::broadcast::Client instances wrapped by SealedBroadcast talk
// bidirectionally through Relay + SealedRelay (HELLO/WELCOME, ROSTER, PUBLISH/FRAME, STATE/SHARE, SIGNAL/SIGNALLED,
// BYE/LEAVE) with empty inner tokens and zero plaintext ever sent on either side.
static void pairedBroadcastClientsRoundTrip() {
    Fixture f;

    // Constructor refuses mismatched transport playerId vs inner broadcast id.
    {
        bool threw = false;
        try {
            sc::Config tc;
            tc.peer = RelayPeerAddr;
            tc.playerId = 100;
            sc::Hooks hooks{
                [&] { return f.now; },
                [](uint8_t* p, size_t n) { std::memset(p, 1, n); },
                [&](sc::KeyMaterial& m) { m.serverStaticPublic = f.serverPublic; return true; },
                [](const hs::P2&) { return true; }};
            bc::ClientConfig bcfg;
            bcfg.id = 101;
            bcfg.nickname = "mismatch";
            sc::SealedBroadcast bad(tc, hooks, [](const sc::Address&, const uint8_t*, size_t) {}, bcfg);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        CHECK(threw);
    }

    PairedPeer alice(f, 100, "Alice", Address1, 0x1111222233334444ULL);
    PairedPeer bob(f, 101, "Bob", Address2, 0x5555666677778888ULL);
    size_t aCur = 0, bCur = 0, sCur = 0;

    // Mode-owned broadcast ticks before handshake completes must emit zero wire datagrams (never plaintext).
    alice.client->broadcast().setPosition({10, 0, 10}, 1);
    bob.client->broadcast().setPosition({12, 0, 10}, 1);
    alice.client->broadcast().tick(f.now);
    CHECK(alice.wireOut.empty() && alice.client->stats().outboundNotLive >= 1);

    REQUIRE(alice.client->start());
    REQUIRE(bob.client->start());
    CHECK(alice.client->state() == sc::State::Pending && bob.client->state() == sc::State::Pending);
    // While Pending, inner mode traffic still drops without plaintext fallback.
    f.now += 500;
    const size_t pendingWireCount = alice.wireOut.size();
    alice.client->broadcast().tick(f.now);
    CHECK(alice.wireOut.size() == pendingWireCount);

    // Complete handshakes (INIT -> REPLY -> Live).
    pumpPaired(f, alice, aCur, bob, bCur, sCur);
    REQUIRE(alice.client->isLive() && bob.client->isLive());
    CHECK(alice.p2Calls == 1 && bob.p2Calls == 1);

    // Advance to next helloMs so both send sealed inner HELLO -> server replies sealed WELCOME and ROSTER (ENTER).
    f.now += 500;
    alice.client->tick();
    bob.client->tick();
    pumpPaired(f, alice, aCur, bob, bCur, sCur);
    f.now += 500;
    alice.client->tick();
    bob.client->tick();
    pumpPaired(f, alice, aCur, bob, bCur, sCur);
    REQUIRE(alice.client->online() && bob.client->online());
    CHECK(alice.client->broadcast().nearby().count(101) == 1);
    CHECK(bob.client->broadcast().nearby().count(100) == 1);
    CHECK(f.relay->known(100) && f.relay->known(101) && f.relay->areNear(100, 101));

    // Exchange shown state (STATE -> SHARE), presence updates (PUBLISH -> FRAME) and a ping (SIGNAL -> SIGNALLED).
    const std::vector<uint8_t> aliceName{'A', 'l', 'i', 'c', 'e'};
    const std::vector<uint8_t> bobName{'B', 'o', 'b'};
    REQUIRE(alice.client->broadcast().setState(bc::StateKind::Name, aliceName));
    REQUIRE(bob.client->broadcast().setState(bc::StateKind::Name, bobName));
    REQUIRE(alice.client->broadcast().signal(bc::SignalKind::Ping, 1, 0, {10, 0, 10}, f.now));
    for (int step = 0; step < 4; ++step) {
        f.now += 60;
        alice.client->broadcast().setLocal(standing({10.0 + step * 0.5, 0, 10}), true, false, f.now, false);
        bob.client->broadcast().setLocal(standing({12.0 + step * 0.5, 0, 10}), true, false, f.now, false);
        alice.client->tick();
        bob.client->tick();
        pumpPaired(f, alice, aCur, bob, bCur, sCur);
    }
    const auto* bobSawAliceName = bob.client->broadcast().state(100, bc::StateKind::Name);
    const auto* aliceSawBobName = alice.client->broadcast().state(101, bc::StateKind::Name);
    REQUIRE(bobSawAliceName != nullptr && *bobSawAliceName == aliceName);
    REQUIRE(aliceSawBobName != nullptr && *aliceSawBobName == bobName);
    CHECK(bob.client->broadcast().live(100, f.now));
    CHECK(alice.client->broadcast().live(101, f.now));
    const auto bobSignals = bob.client->broadcast().takeSignals();
    bool sawPing = false;
    for (const auto& s : bobSignals)
        if (s.source == 100 && s.kind == bc::SignalKind::Ping && s.serial == 1) sawPing = true;
    CHECK(sawPing);

    // Zero plaintext datagrams ever reached the relay's plaintext sink for either sealed client.
    for (const auto& [to, bytes] : f.relayOut) CHECK(!(to == Address1 || to == Address2));

    // Bob closes cleanly: sealed BYE removes Bob from relay and delivers sealed LEAVE to Alice.
    bob.client->close();
    CHECK(bob.client->state() == sc::State::Idle && !bob.client->isLive());
    pumpPaired(f, alice, aCur, bob, bCur, sCur);
    CHECK(!f.relay->known(101) && alice.client->broadcast().nearby().count(101) == 0);
    // After close, Bob's broadcast client emits nothing on the wire (no plaintext fallback).
    const size_t bobAfterClose = bob.wireOut.size();
    f.now += 1000;
    bob.client->broadcast().tick(f.now);
    CHECK(bob.wireOut.size() == bobAfterClose);
}

// Paired client transport refusals over the live relay: inbound plaintext v2 refused, stale address refused,
// server DATA replay refused, lost REPLY recovered via bounded fresh retry, and session timeout drops without plaintext.
static void pairedBroadcastRefusalsAndRecovery() {
    Fixture f;
    PairedPeer alice(f, 110, "Alice", Address1, 0xaaaa1111bbbb2222ULL, 1000, 4000);
    PairedPeer bob(f, 111, "Bob", Address2, 0xcccc3333dddd4444ULL, 1000, 4000);
    size_t aCur = 0, bCur = 0, sCur = 0;

    // Inject a forged plaintext v2 WELCOME while Alice is Pending: must be refused, never making Alice online.
    REQUIRE(alice.client->start());
    bc::Welcome fakeWelcome;
    fakeWelcome.base.id = 110;
    fakeWelcome.base.sequence = 1;
    fakeWelcome.base.stream = 1;
    fakeWelcome.serverTime = f.now;
    const auto plainWelcome = bc::encode(fakeWelcome);
    alice.client->receive(RelayPeerAddr, plainWelcome.data(), plainWelcome.size());
    CHECK(!alice.client->broadcast().online() && alice.client->stats().plaintextRefused == 1);

    // Drop server's first REPLY to Alice (after server cached E1), expire server pending session, retry fresh E2.
    f.relay->receive(alice.localAddr, alice.wireOut[aCur++].second.data(), alice.wireOut[0].second.size(), f.now);
    REQUIRE(f.sealedOut.size() == 1);
    const auto droppedReply1 = f.sealedOut[sCur++].second;   // dropped on wire
    f.now += 6000;                                           // past server pendingMs (5000) and client retryMs (1000)
    f.sealed->tick(f.now);
    // Client pendingTimeoutMs is 5000, so start() again cleanly, then test retry within pendingTimeoutMs.
    alice.client->tick();
    CHECK(alice.client->state() == sc::State::Idle);
    // Now start with pendingTimeoutMs = 5000, retryMs = 1000 and drop INIT 1 on wire before server sees it.
    REQUIRE(alice.client->start());
    aCur = alice.wireOut.size();   // drop INIT 1
    f.now += 1000;
    alice.client->tick();          // sends INIT 2 with fresh ci and E
    REQUIRE(alice.wireOut.size() == aCur + 1);
    REQUIRE(bob.client->start());
    pumpPaired(f, alice, aCur, bob, bCur, sCur);
    REQUIRE(alice.client->isLive() && bob.client->isLive());
    // Stale droppedReply1 from earlier handshake must be ignored as unexpectedReply.
    alice.client->receive(RelayPeerAddr, droppedReply1.data(), droppedReply1.size());
    CHECK(alice.client->isLive() && alice.client->stats().unexpectedReply == 1);

    // Bring both online and capture one sealed server DATA datagram for Alice.
    alice.client->broadcast().setPosition({0, 0, 0}, 1);
    bob.client->broadcast().setPosition({2, 0, 0}, 1);
    alice.client->tick();
    bob.client->tick();
    const size_t beforeServerData = f.sealedOut.size();
    pumpPaired(f, alice, aCur, bob, bCur, sCur);
    REQUIRE(alice.client->online() && bob.client->online());
    Buffer capturedForAlice;
    for (size_t i = beforeServerData; i < f.sealedOut.size(); ++i)
        if (f.sealedOut[i].first == alice.localAddr) { capturedForAlice = f.sealedOut[i].second; break; }
    REQUIRE(!capturedForAlice.empty());

    // Delivering captured DATA from a stale server address is refused.
    const uint64_t deliveredBefore = alice.client->stats().delivered;
    alice.client->receive(StaleRelayPeerAddr, capturedForAlice.data(), capturedForAlice.size());
    CHECK(alice.client->stats().wrongAddress == 1 && alice.client->stats().delivered == deliveredBefore);

    // Replaying captured DATA from the real server address is refused.
    alice.client->receive(RelayPeerAddr, capturedForAlice.data(), capturedForAlice.size());
    CHECK(alice.client->stats().replay == 1 && alice.client->stats().delivered == deliveredBefore);

    // Silence past Alice's sessionTimeoutMs (4000 ms): transport expires, outbound broadcast drops without plaintext,
    // and broadcast::Client cleanly goes offline without sending plaintext.
    const size_t aliceWireBeforeExpiry = alice.wireOut.size();
    f.now += 4000;
    alice.client->tick();
    CHECK(alice.client->state() == sc::State::Idle && alice.client->stats().sessionExpired == 1);
    CHECK(alice.wireOut.size() == aliceWireBeforeExpiry);   // zero plaintext sent
    CHECK(!alice.client->broadcast().online());             // silentMs (3000) also elapsed -> cleanly offline
    for (const auto& [to, bytes] : f.relayOut) CHECK(!(to == Address1 || to == Address2));
}

int main() {
    try {
        helloBindsAndIgnoresInnerToken();
        relaySeamRoutesVersion4();
        firstInnerMustBeHello();
        namedAnotherPlayerRefused();
        noRoaming();
        plaintextCannotTakeSealedSlot();
        sealedByeNeedsNoToken();
        sessionAndRateLimits();
        v3AndV2StayOnTheOldListener();
        credentialRefused();
        outboundTwoClientRoundTrip();
        outboundRefusesAndDropsWithoutPlaintext();
        sealedOriginRefusalIsSealed();
        legacyPlaintextPlayerKeepsThePlainSink();
        secondAuthenticatedIdCannotTakeSealedAddress();
        pairedBroadcastClientsRoundTrip();
        pairedBroadcastRefusalsAndRecovery();
        if (failures) {
            std::fprintf(stderr, "sealed adapter tests failed: %u\n", failures);
            return 1;
        }
        std::puts("sealed adapter tests passed");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "sealed adapter tests failed: %s\n", e.what());
        return 1;
    }
}
