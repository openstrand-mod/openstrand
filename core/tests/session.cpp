// The authenticated DATA datagram and its session replay window (session.h; the transport-security design on the
// design/st-transport branch, "Sealed datagrams" and "Counters and the replay window"). The Appendix A first DATA
// datagram through a session established from the full NK handshake; direction and session-index binding; strict
// inner and frame lengths; nonce/counter limits and no reuse; the replay table and reordering; authenticate before
// the window moves; the header as associated data; refusals before the tag; and an unestablished session.
#include "../session.h"
#include <cstddef>
#include <cstring>
#include <vector>
#define TEST_LABEL "session"
#include "../../common/test_support.h"

namespace ss = ds::session;
namespace sl = ds::seal;
namespace hs = ds::handshake;
namespace ks = ds::keyschedule;
using ks::Key;
using ks::KeySize;

static constexpr uint32_t Ci = 0x11223344;   // the client's index, the INIT and REPLY header index
static constexpr uint32_t Si = 0x55667788;   // the server's index, P2's server index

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
static std::array<uint8_t, hs::HeaderSize> HDR(const char* hex) {
    const auto v = unhex(hex);
    REQUIRE(v.size() == hs::HeaderSize);
    std::array<uint8_t, hs::HeaderSize> out{};
    std::memcpy(out.data(), v.data(), hs::HeaderSize);
    return out;
}
static bool allZero(const void* p, size_t n) {
    const auto* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; ++i) if (b[i]) return false;
    return true;
}
static void expectBytes(const uint8_t* got, size_t size, const char* hex, const char* what) {
    const auto want = unhex(hex);
    check_msg(want.size() == size && !std::memcmp(got, want.data(), size), what);
}
static void setCounter(sl::Buffer& b, uint64_t c) {
    for (unsigned i = 0; i < 8; ++i) b[12 + i] = uint8_t(c >> (8 * i));
}
static void setIndex(sl::Buffer& b, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b[8 + i] = uint8_t(v >> (8 * i));
}

// Appendix A values (docs/design/transport-security.md, "Appendix A: test vectors"); the keys are RFC 7748 public
// documentation values and are used only here.
static const char* const InitHeaderHex = "4453523104000100443322110000000000000000";
static const char* const ReplyHeaderHex = "4453523104000200443322110000000000000000";
static const char* const C1Hex =
    "e74ec0171d0985a0c1f3750db49f1f8376c28f75ca0558252a331dfa438a001e3372ee29d3ce4e896bd31ff019420c92"
    "e9f3e3ba813bb45067a3ad98b7c3a4c0d03a538552ad2b2ad4e4d95c20f50a1dc3bc99a9d6d5b5dc667034e950474834b"
    "31763c78b5fdee047a2170394f35e9b8822ba793381610af79e374744d5326c339b12b1120e513ff0b911f623e7e32a";
static const char* const C2Hex = "4fc1aaa00bc158d12c7ead6b07e2ddd1d1ce767b49ca42577af96412c14c0bd4544f984b75f7cb8d";
static const char* const C2sHex = "5be6bc5de9835bb1a05d3d89a8acc69b93bdfc8de36f4827420aad760af81825";
static const char* const S2cHex = "0785b1ceff627158fac779f14d9778f5643ad70dedb00351673e7a0a46783668";
static const char* const DataHex =
    "44535231040003008877665501000000000000009a4196901625de98ed2bb1b53b47bdd40644ad3a5c453206";

static const Key S = K("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
static const Key s = K("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
static const Key e = K("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
static const Key E = K("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f");
static const Key f = K("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4");
static const Key F = K("1c9fd88f45606d932a80c71824ae151d15d73e77de38e8e000852e614fae7019");

static hs::P1 appendixP1() {
    hs::P1 p;
    p.time = 1795900000000ULL;
    p.playerId = 0x0123456789abULL;
    const char* token = "kat-token-0123456789";
    std::memcpy(p.token.data(), token, std::strlen(token));
    p.gameBuild = 13300582;
    for (size_t i = 0; i < p.modBuild.size(); ++i) p.modBuild[i] = uint8_t(0x10 + i);
    p.protoLow = 1;
    p.protoHigh = 1;
    p.role = hs::Role::Mod;
    return p;
}
static hs::P2 appendixP2() {
    hs::P2 p;
    p.serverIndex = Si;
    p.serverTime = 1795900000123ULL;
    p.lifetime = 3600;
    p.features = 0;
    p.protocol = 1;
    return p;
}

// The full Appendix A handshake through both roles, as handshake-test does, leaving both ends Done with the
// appendix's c2s and s2c.
static void runHandshake(ks::Handshake& client, ks::Handshake& server) {
    const auto initHeader = HDR(InitHeaderHex);
    const auto replyHeader = HDR(ReplyHeaderHex);
    CHECK(ks::begin(client, S) == ks::Error::None);
    Key eOut{};
    CHECK(ks::initiatorInit(client, e, initHeader.data(), eOut) == ks::Error::None);
    CHECK(!std::memcmp(eOut.data(), E.data(), KeySize));
    uint8_t c1[hs::InitCipherSize];
    CHECK(hs::sealInit(client, appendixP1(), c1) == hs::Error::None);
    expectBytes(c1, sizeof c1, C1Hex, "handshake c1");

    CHECK(ks::begin(server, S) == ks::Error::None);
    CHECK(ks::responderInit(server, s, E, initHeader.data()) == ks::Error::None);
    hs::P1 gotP1;
    CHECK(hs::openInit(server, c1, sizeof c1, gotP1) == hs::Error::None);
    CHECK(gotP1.playerId == appendixP1().playerId);
    hs::wipe(gotP1);

    Key fOut{};
    CHECK(ks::responderReply(server, f, E, replyHeader.data(), fOut) == ks::Error::None);
    CHECK(!std::memcmp(fOut.data(), F.data(), KeySize));
    uint8_t c2[hs::ReplyCipherSize];
    CHECK(hs::sealReply(server, appendixP2(), c2) == hs::Error::None);
    expectBytes(c2, sizeof c2, C2Hex, "handshake c2");

    CHECK(ks::initiatorReply(client, e, F, replyHeader.data()) == ks::Error::None);
    hs::P2 gotP2;
    CHECK(hs::openReply(client, c2, sizeof c2, gotP2) == hs::Error::None);
    CHECK(gotP2.serverIndex == Si);
    hs::wipe(gotP2);
    CHECK(client.phase == ks::Phase::Done && server.phase == ks::Phase::Done);
}

static void makeSessions(ss::Session& client, ss::Session& server) {
    ks::Handshake ch, sh;
    runHandshake(ch, sh);
    CHECK(ss::establish(ch, ss::Side::Client, Ci, Si, client) == ss::Error::None);
    CHECK(ss::establish(sh, ss::Side::Server, Si, Ci, server) == ss::Error::None);
}

// The Appendix A first DATA datagram through a session built from the handshake, then the server's first answer.
static void appendixData() {
    ss::Session client, server;
    makeSessions(client, server);
    CHECK(client.ready && client.side == ss::Side::Client && client.localIndex == Ci && client.remoteIndex == Si);
    CHECK(server.ready && server.side == ss::Side::Server && server.localIndex == Si && server.remoteIndex == Ci);
    CHECK(!std::memcmp(client.keys.c2s.bytes, server.keys.c2s.bytes, KeySize));
    CHECK(!std::memcmp(client.keys.s2c.bytes, server.keys.s2c.bytes, KeySize));
    expectBytes(client.keys.c2s.bytes, KeySize, C2sHex, "client c2s");
    expectBytes(client.keys.s2c.bytes, KeySize, S2cHex, "client s2c");

    const auto inner = unhex("4453523102000000");
    sl::Buffer d;
    CHECK(ss::seal(client, inner.data(), inner.size(), d) == ss::Error::None);
    CHECK(d.size() == 44);
    expectBytes(d.data(), d.size(), DataHex, "first DATA Appendix A bytes");
    sl::Frame f;
    CHECK(sl::parse(d.data(), d.size(), f) == sl::Error::None);
    CHECK(f.header.kind == sl::Kind::Data && f.header.flags == 0);
    CHECK(f.header.index == Si && f.header.counter == 1);
    CHECK(f.payloadSize == inner.size() && f.tagSize == sl::TagBytes);

    sl::Buffer got;
    CHECK(ss::open(server, d.data(), d.size(), got) == ss::Error::None);
    CHECK(got.size() == inner.size() && !std::memcmp(got.data(), inner.data(), inner.size()));
    CHECK(server.replay.highest() == 1);

    // The server's first datagram goes the other way: s2c, the client's index, its own counter 1.
    const uint8_t answer[8] = {'D', 'S', 'R', '1', 2, 0, 0, 1};
    sl::Buffer rd;
    CHECK(ss::seal(server, answer, sizeof answer, rd) == ss::Error::None);
    CHECK(sl::parse(rd.data(), rd.size(), f) == sl::Error::None);
    CHECK(f.header.index == Ci && f.header.counter == 1);
    CHECK(ss::open(client, rd.data(), rd.size(), got) == ss::Error::None);
    CHECK(got.size() == sizeof answer && !std::memcmp(got.data(), answer, sizeof answer));
    CHECK(client.replay.highest() == 1);
}

static void directionBinding() {
    ss::Session client, server;
    makeSessions(client, server);
    const uint8_t inner[4] = {1, 2, 3, 4};

    // The normal directions: the client seals for the server, and the server opens it.
    sl::Buffer d;
    CHECK(ss::seal(client, inner, sizeof inner, d) == ss::Error::None);
    sl::Buffer got;
    CHECK(ss::open(server, d.data(), d.size(), got) == ss::Error::None);
    CHECK(got.size() == sizeof inner && !std::memcmp(got.data(), inner, sizeof inner));

    // Reflection: a datagram sealed by one side must not open at that same side. Put the sender's own index on the
    // wire so the session-index check cannot be what refuses it; only the direction's key can.
    client.remoteIndex = client.localIndex;
    sl::Buffer c;
    CHECK(ss::seal(client, inner, sizeof inner, c) == ss::Error::None);
    uint8_t out[ss::MaxInner];
    size_t n = 0;
    CHECK(ss::open(client, c.data(), c.size(), out, sizeof out, n) == ss::Error::Auth);
    CHECK(allZero(out, sizeof inner));
    CHECK(client.replay.highest() == 0);
    CHECK(ss::open(server, c.data(), c.size(), out, sizeof out, n) == ss::Error::Index);

    server.remoteIndex = server.localIndex;
    server.sent = 4;   // keep its own counter above the client's, which already filled the window at 1
    sl::Buffer sd;
    CHECK(ss::seal(server, inner, sizeof inner, sd) == ss::Error::None);
    CHECK(ss::open(server, sd.data(), sd.size(), out, sizeof out, n) == ss::Error::Auth);
    CHECK(allZero(out, sizeof inner));
    CHECK(server.replay.highest() == 1);   // only the client's first datagram moved it
    CHECK(ss::open(client, sd.data(), sd.size(), out, sizeof out, n) == ss::Error::Index);
}

static void counterLimits() {
    const uint8_t inner[3] = {1, 2, 3};
    {   // An explicit counter never goes backwards or repeats; a forward gap is allowed.
        ss::Session client, server;
        makeSessions(client, server);
        sl::Buffer d;
        CHECK(ss::sealAt(client, 5, inner, sizeof inner, d) == ss::Error::None);
        CHECK(ss::sealAt(client, 5, inner, sizeof inner, d) == ss::Error::Counter);
        CHECK(ss::sealAt(client, 4, inner, sizeof inner, d) == ss::Error::Counter);
        CHECK(ss::sealAt(client, 0, inner, sizeof inner, d) == ss::Error::Counter);
        CHECK(ss::sealAt(client, sl::CounterLimit, inner, sizeof inner, d) == ss::Error::Counter);
        CHECK(ss::sealAt(client, 6, inner, sizeof inner, d) == ss::Error::None);
        CHECK(client.sent == 6);
    }
    {   // The largest counter is usable once, then the sender is exhausted rather than wrapping or reusing.
        ss::Session client, server;
        makeSessions(client, server);
        client.sent = sl::CounterLimit - 2;
        sl::Buffer d;
        CHECK(ss::seal(client, inner, sizeof inner, d) == ss::Error::None);
        sl::Frame f;
        CHECK(sl::parse(d.data(), d.size(), f) == sl::Error::None && f.header.counter == sl::CounterLimit - 1);
        sl::Buffer got;
        CHECK(ss::open(server, d.data(), d.size(), got) == ss::Error::None);
        CHECK(ss::seal(client, inner, sizeof inner, d) == ss::Error::Counter);
        CHECK(client.sent == sl::CounterLimit - 1);
    }
    {   // Receive: a DATA frame with counter 0, 2^63 or above is refused by the frame, before the window.
        ss::Session client, server;
        makeSessions(client, server);
        sl::Buffer d;
        CHECK(ss::seal(client, inner, sizeof inner, d) == ss::Error::None);
        for (uint64_t c : {uint64_t(0), sl::CounterLimit, sl::CounterLimit + 7, UINT64_MAX}) {
            auto bad = d;
            setCounter(bad, c);
            uint8_t out[ss::MaxInner];
            size_t n = 0;
            CHECK(ss::open(server, bad.data(), bad.size(), out, sizeof out, n) == ss::Error::Counter);
            CHECK(server.replay.highest() == 0);
        }
    }
}

static void nonceNeverReused() {
    ss::Session client, server;
    makeSessions(client, server);
    const uint8_t inner[4] = {9, 8, 7, 6};
    sl::Buffer a, b;
    CHECK(ss::seal(client, inner, sizeof inner, a) == ss::Error::None);
    CHECK(ss::seal(client, inner, sizeof inner, b) == ss::Error::None);
    CHECK(a != b);
    sl::Frame fa, fb;
    CHECK(sl::parse(a.data(), a.size(), fa) == sl::Error::None && fa.header.counter == 1);
    CHECK(sl::parse(b.data(), b.size(), fb) == sl::Error::None && fb.header.counter == 2);
    // The same inner under the same key with another counter is another ciphertext (a nonce per datagram).
    CHECK(std::memcmp(fa.payload, fb.payload, sizeof inner) != 0);
    sl::Buffer got;
    CHECK(ss::open(server, b.data(), b.size(), got) == ss::Error::None);
    CHECK(ss::open(server, a.data(), a.size(), got) == ss::Error::None);   // reordered within the window
}

static void strictLengths() {
    ss::Session client, server;
    makeSessions(client, server);
    sl::Buffer out;
    CHECK(ss::seal(client, nullptr, 0, out) == ss::Error::Length);
    std::vector<uint8_t> tooBig(ss::MaxInner + 1, 0x42);
    CHECK(ss::seal(client, tooBig.data(), tooBig.size(), out) == ss::Error::Oversize);
    CHECK(client.sent == 0);   // a refused seal consumed no counter

    std::vector<uint8_t> inner(ss::MaxInner);
    for (size_t n = 1; n <= ss::MaxInner; ++n) {
        for (size_t i = 0; i < n; ++i) inner[i] = uint8_t(i * 13 + n);
        sl::Buffer d;
        CHECK(ss::seal(client, inner.data(), n, d) == ss::Error::None);
        CHECK(d.size() == ss::HeaderSize + n + ss::TagBytes);
        sl::Buffer got;
        CHECK(ss::open(server, d.data(), d.size(), got) == ss::Error::None);
        CHECK(got.size() == n && !std::memcmp(got.data(), inner.data(), n));
    }
    CHECK(client.sent == ss::MaxInner);
    CHECK(server.replay.highest() == ss::MaxInner);

    // The next datagram, counter 1201: the DATA frame is variable length, so the edges are its minimum and maximum.
    sl::Buffer base;
    CHECK(ss::seal(client, inner.data(), 5, base) == ss::Error::None);
    CHECK(base.size() == ss::HeaderSize + 5 + ss::TagBytes);
    sl::Buffer got;
    auto truncated = base;   // still a well-formed shorter frame; its tag no longer matches
    truncated.pop_back();
    CHECK(ss::open(server, truncated.data(), truncated.size(), got) == ss::Error::Auth);
    CHECK(server.replay.highest() == ss::MaxInner);

    sl::Buffer maxFrame;
    CHECK(ss::seal(client, inner.data(), ss::MaxInner, maxFrame) == ss::Error::None);
    CHECK(maxFrame.size() == ss::MaxDatagram && ss::MaxDatagram == 1236);
    auto over = maxFrame;
    over.push_back(0);
    CHECK(ss::open(server, over.data(), over.size(), got) == ss::Error::Oversize);
    // 36 bytes with a valid DATA header and a tag, but no inner byte: below the DATA minimum.
    sl::Buffer stub(base.begin(), base.begin() + ss::HeaderSize);
    stub.resize(ss::HeaderSize + ss::TagBytes, 0);
    CHECK(ss::open(server, stub.data(), stub.size(), got) == ss::Error::Length);

    // A short capacity and a null output are refused before the tag and do not move the window.
    uint8_t small[4] = {};
    size_t size = 0;
    CHECK(ss::open(server, base.data(), base.size(), small, sizeof small, size) == ss::Error::Length);
    CHECK(size == 0 && server.replay.highest() == ss::MaxInner);
    CHECK(ss::open(server, base.data(), base.size(), nullptr, ss::MaxInner, size) == ss::Error::Length);
    CHECK(server.replay.highest() == ss::MaxInner);
    CHECK(ss::open(server, base.data(), base.size(), got) == ss::Error::None && got.size() == 5);
}

static void replayWindow() {
    ss::Session client, server;
    makeSessions(client, server);
    const uint8_t inner[4] = {7, 7, 7, 7};
    sl::Buffer d1, d2, d3, d1026, d5000, d3977;
    CHECK(ss::sealAt(client, 1, inner, sizeof inner, d1) == ss::Error::None);
    CHECK(ss::sealAt(client, 2, inner, sizeof inner, d2) == ss::Error::None);
    CHECK(ss::sealAt(client, 3, inner, sizeof inner, d3) == ss::Error::None);
    CHECK(ss::sealAt(client, 1026, inner, sizeof inner, d1026) == ss::Error::None);
    CHECK(ss::sealAt(client, 3977, inner, sizeof inner, d3977) == ss::Error::None);   // sealed before the jump
    CHECK(ss::sealAt(client, 5000, inner, sizeof inner, d5000) == ss::Error::None);
    sl::Buffer got;
    CHECK(ss::open(server, d1.data(), d1.size(), got) == ss::Error::None && server.replay.highest() == 1);
    CHECK(ss::open(server, d1.data(), d1.size(), got) == ss::Error::Replay);   // duplicate
    CHECK(ss::open(server, d3.data(), d3.size(), got) == ss::Error::None);     // reordered, gap at 2
    CHECK(ss::open(server, d2.data(), d2.size(), got) == ss::Error::None);     // fills the gap
    CHECK(ss::open(server, d2.data(), d2.size(), got) == ss::Error::Replay);
    CHECK(ss::open(server, d1026.data(), d1026.size(), got) == ss::Error::None && server.replay.highest() == 1026);
    CHECK(ss::open(server, d2.data(), d2.size(), got) == ss::Error::Replay);   // 1024 below: old
    CHECK(ss::open(server, d5000.data(), d5000.size(), got) == ss::Error::None && server.replay.highest() == 5000);
    CHECK(ss::open(server, d3977.data(), d3977.size(), got) == ss::Error::None);   // 1023 below, not seen
    CHECK(ss::open(server, d3977.data(), d3977.size(), got) == ss::Error::Replay);
}

static void authenticateBeforeWindow() {
    ss::Session client, server;
    makeSessions(client, server);
    const uint8_t inner[4] = {1, 2, 3, 4};
    sl::Buffer good;
    CHECK(ss::seal(client, inner, sizeof inner, good) == ss::Error::None);
    sl::Buffer got;
    CHECK(ss::open(server, good.data(), good.size(), got) == ss::Error::None);
    CHECK(server.replay.highest() == 1);

    // A forged datagram with a huge counter and a bad tag must not move the window.
    auto forged = good;
    setCounter(forged, 1000000);
    uint8_t out[ss::MaxInner];
    size_t n = 0;
    std::memset(out, 0x5A, sizeof out);
    CHECK(ss::open(server, forged.data(), forged.size(), out, sizeof out, n) == ss::Error::Auth);
    CHECK(allZero(out, sizeof inner));
    CHECK(server.replay.highest() == 1);
    CHECK(server.replay.check(1000000) == sl::Freshness::Fresh);

    // The real sender is not locked out: its next datagram still opens.
    sl::Buffer next;
    CHECK(ss::seal(client, inner, sizeof inner, next) == ss::Error::None);
    CHECK(ss::open(server, next.data(), next.size(), got) == ss::Error::None);
    CHECK(server.replay.highest() == 2);
}

static void headerIsAssociatedData() {
    ks::Handshake ch, sh;
    runHandshake(ch, sh);
    ss::Session client, serverA, serverB;
    CHECK(ss::establish(ch, ss::Side::Client, Ci, Si, client) == ss::Error::None);
    CHECK(ss::establish(sh, ss::Side::Server, Si, Ci, serverA) == ss::Error::None);
    CHECK(ss::establish(sh, ss::Side::Server, Si + 1, Ci, serverB) == ss::Error::None);

    const uint8_t inner[4] = {4, 3, 2, 1};
    sl::Buffer d;
    CHECK(ss::seal(client, inner, sizeof inner, d) == ss::Error::None);   // header index si
    sl::Buffer got;
    CHECK(ss::open(serverA, d.data(), d.size(), got) == ss::Error::None);

    // Change only the index to the other server's: it accepts that index, but the tag was over si.
    auto moved = d;
    setIndex(moved, Si + 1);
    uint8_t out[ss::MaxInner];
    size_t n = 0;
    std::memset(out, 0x5A, sizeof out);
    CHECK(ss::open(serverB, moved.data(), moved.size(), out, sizeof out, n) == ss::Error::Auth);
    CHECK(allZero(out, sizeof inner));
    CHECK(serverB.replay.highest() == 0);
}

static void indexAndMalformed() {
    ss::Session client, server;
    makeSessions(client, server);
    const uint8_t inner[4] = {1, 2, 3, 4};
    sl::Buffer d;
    CHECK(ss::seal(client, inner, sizeof inner, d) == ss::Error::None);
    uint8_t out[ss::MaxInner];
    size_t n = 0;

    // A datagram naming another session is refused before the tag, and the window does not move.
    auto wrong = d;
    setIndex(wrong, Si + 1);
    CHECK(ss::open(server, wrong.data(), wrong.size(), out, sizeof out, n) == ss::Error::Index);
    CHECK(server.replay.highest() == 0);

    // Bad magic, version and flags, and an unknown kind, are malformed.
    for (size_t at : {size_t(0), size_t(4), size_t(7)}) {
        auto bad = d;
        bad[at] ^= 0x01;
        CHECK(ss::open(server, bad.data(), bad.size(), out, sizeof out, n) == ss::Error::Malformed);
        CHECK(server.replay.highest() == 0);
    }
    auto unknown = d;
    unknown[6] = 5;
    CHECK(ss::open(server, unknown.data(), unknown.size(), out, sizeof out, n) == ss::Error::Malformed);

    // A well-formed INIT or REPLY is a different kind, not DATA. The client expects their index (ci).
    std::vector<uint8_t> init = unhex(InitHeaderHex);
    const auto c1 = unhex(C1Hex);
    init.insert(init.end(), E.begin(), E.end());
    init.insert(init.end(), c1.begin(), c1.end());
    CHECK(init.size() == sl::InitSize && sl::InitSize == 196);
    CHECK(ss::open(client, init.data(), init.size(), out, sizeof out, n) == ss::Error::Kind);
    std::vector<uint8_t> reply = unhex(ReplyHeaderHex);
    const auto c2 = unhex(C2Hex);
    reply.insert(reply.end(), F.begin(), F.end());
    reply.insert(reply.end(), c2.begin(), c2.end());
    CHECK(reply.size() == sl::ReplySize && sl::ReplySize == 92);
    CHECK(ss::open(client, reply.data(), reply.size(), out, sizeof out, n) == ss::Error::Kind);
}

static void tamperSweep() {
    ss::Session client, server;
    makeSessions(client, server);
    const uint8_t inner[8] = {'D', 'S', 'R', '1', 2, 0, 0, 1};
    sl::Buffer good;
    CHECK(ss::seal(client, inner, sizeof inner, good) == ss::Error::None);

    // Every byte in turn, and each one-byte cut and extension, is refused; a refusal never moves the window.
    uint8_t out[ss::MaxInner];
    size_t n = 0;
    for (size_t at = 0; at < good.size(); ++at) {
        auto bad = good;
        bad[at] ^= 0x01;
        server.replay.reset();
        std::memset(out, 0x5A, sizeof out);
        CHECK(ss::open(server, bad.data(), bad.size(), out, sizeof out, n) != ss::Error::None);
        CHECK(server.replay.highest() == 0);
    }
    for (size_t size : {good.size() - 1, good.size() + 1}) {
        sl::Buffer bad(good.begin(), good.begin() + (size < good.size() ? size : good.size()));
        if (size > good.size()) bad.push_back(0);
        server.replay.reset();
        CHECK(ss::open(server, bad.data(), bad.size(), out, sizeof out, n) != ss::Error::None);
        CHECK(server.replay.highest() == 0);
    }
    // The untouched datagram still opens after all of that.
    server.replay.reset();
    sl::Buffer got;
    CHECK(ss::open(server, good.data(), good.size(), got) == ss::Error::None);
    CHECK(got.size() == sizeof inner && !std::memcmp(got.data(), inner, sizeof inner));
}

static void unestablishedSession() {
    ss::Session s;
    const uint8_t inner[1] = {0};
    sl::Buffer d;
    CHECK(ss::seal(s, inner, sizeof inner, d) == ss::Error::Phase);
    uint8_t out[ss::MaxInner];
    size_t n = 0;
    CHECK(ss::open(s, inner, sizeof inner, out, sizeof out, n) == ss::Error::Phase);
    // A handshake that is not Done cannot establish a session.
    ks::Handshake hs;
    CHECK(ss::establish(hs, ss::Side::Client, Ci, Si, s) == ss::Error::Phase);
    CHECK(!s.ready);

    // A moved-from session is not usable: its keys have been wiped, so it neither seals nor opens.
    ks::Handshake ch, sh;
    runHandshake(ch, sh);
    ss::Session a, b, moved;
    CHECK(ss::establish(ch, ss::Side::Client, Ci, Si, a) == ss::Error::None);
    CHECK(ss::establish(sh, ss::Side::Server, Si, Ci, b) == ss::Error::None);
    moved = std::move(a);
    CHECK(moved.ready && !a.ready);
    CHECK(ss::seal(a, inner, sizeof inner, d) == ss::Error::Phase);
    CHECK(ss::seal(moved, inner, sizeof inner, d) == ss::Error::None);
}

int main() {
    appendixData(); directionBinding(); counterLimits(); nonceNeverReused(); strictLengths(); replayWindow();
    authenticateBeforeWindow(); headerIsAssociatedData(); indexAndMalformed(); tamperSweep(); unestablishedSession();
    if (failures) return 1;
    std::puts("session tests passed");
    return 0;
}
