// The NK handshake's P1/P2 plaintexts and authenticated INIT/REPLY seal/open (handshake.h; the transport-security
// design on the design/st-transport branch, "Handshake", "Sealed datagrams" and Appendix A). The Appendix A P1 and
// P2 bytes; the Appendix A c1, c2 and first DATA datagram through the vendored XChaCha20-Poly1305; the full
// handshake through both roles against the appendix; every ciphertext byte tampered refused before P1/P2 are
// interpreted; wrong sizes, wrong phases and invalid encodings refused with the handshake state unchanged; the
// nonce's counter and associated data; bounded lengths; and wiping of the P1 token and of a failed open's output.
#include "../handshake.h"
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <vector>
#define TEST_LABEL "handshake"
#include "../../common/test_support.h"
using namespace ds::handshake;
using ds::keyschedule::Handshake;
using ds::keyschedule::Phase;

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
static bool allZero(const void* p, size_t n) {
    const auto* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; ++i) if (b[i]) return false;
    return true;
}
static std::array<uint8_t, HeaderSize> HDR(const char* hex) {
    const auto v = unhex(hex);
    REQUIRE(v.size() == HeaderSize);
    std::array<uint8_t, HeaderSize> out{};
    std::memcpy(out.data(), v.data(), HeaderSize);
    return out;
}
static void expectBytes(const uint8_t* got, size_t size, const char* hex, const char* what) {
    const auto want = unhex(hex);
    check_msg(want.size() == size && !std::memcmp(got, want.data(), size), what);
}

// P1 has tail padding, so compare its fields rather than raw bytes.
static bool sameP1(const P1& a, const P1& b) {
    return a.time == b.time && a.playerId == b.playerId && a.gameBuild == b.gameBuild
        && a.protoLow == b.protoLow && a.protoHigh == b.protoHigh && a.role == b.role
        && !std::memcmp(a.token.data(), b.token.data(), a.token.size())
        && !std::memcmp(a.modBuild.data(), b.modBuild.data(), a.modBuild.size());
}
static bool sameP2(const P2& a, const P2& b) {
    return a.serverIndex == b.serverIndex && a.serverTime == b.serverTime && a.lifetime == b.lifetime
        && a.features == b.features && a.protocol == b.protocol;
}
// Fill every byte, including padding, with a sentinel value.
template <class T> static T sentinelOf() {
    T v{};
    auto* b = reinterpret_cast<uint8_t*>(&v);
    for (size_t i = 0; i < sizeof v; ++i) b[i] = 0x5A;
    return v;
}

static const char* const InitHeaderHex = "4453523104000100443322110000000000000000";
static const char* const ReplyHeaderHex = "4453523104000200443322110000000000000000";
static const char* const C1Hex =
    "e74ec0171d0985a0c1f3750db49f1f8376c28f75ca0558252a331dfa438a001e3372ee29d3ce4e896bd31ff019420c92"
    "e9f3e3ba813bb45067a3ad98b7c3a4c0d03a538552ad2b2ad4e4d95c20f50a1dc3bc99a9d6d5b5dc667034e950474834b"
    "31763c78b5fdee047a2170394f35e9b8822ba793381610af79e374744d5326c339b12b1120e513ff0b911f623e7e32a";
static const char* const C2Hex = "4fc1aaa00bc158d12c7ead6b07e2ddd1d1ce767b49ca42577af96412c14c0bd4544f984b75f7cb8d";
static const char* const K1Hex = "0333830138a93253977446c23199fd7c4a7f017dcff5c67eee7d87b90c351398";
static const char* const K2Hex = "e519326c26f94b661435f4afbf52abca4ee504463e53e8b2e840bf5adcf438d6";
static const char* const HInitHex = "cc1efc5c7e800a9c9a0f0a7d2f2c7b8d9675f3acda6c3102da69365d3d516615";
static const char* const HReplyHex = "3876b1e91c49dfcfefdb2e0ad85ea101ba69d55ec54b108a9ca599cf1939a05d";
static const char* const C2sHex = "5be6bc5de9835bb1a05d3d89a8acc69b93bdfc8de36f4827420aad760af81825";
static const char* const S2cHex = "0785b1ceff627158fac779f14d9778f5643ad70dedb00351673e7a0a46783668";
static const char* const P1Hex =
    "0047fb23a2010000ab896745230100006b61742d746f6b656e2d303132333435"
    "3637383900000000000000000000000066f3ca00101112131415161718191a1b"
    "1c1d1e1f01000100010000000000000000000000000000000000000000000000"
    "0000000000000000000000000000000000000000000000000000000000000000";
static const char* const P2Hex = "887766557b47fb23a2010000100e00000000000001000000";
static const char* const DataHex =
    "44535231040003008877665501000000000000009a4196901625de98ed2bb1b53b47bdd40644ad3a5c453206";

static const Key S = K("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
static const Key s = K("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
static const Key e = K("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
static const Key E = K("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f");
static const Key f = K("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4");
static const Key F = K("1c9fd88f45606d932a80c71824ae151d15d73e77de38e8e000852e614fae7019");

// Appendix A's primitive vectors: the vendored XChaCha20-Poly1305 against the RFC 8439 (IETF nonce) and
// draft-irtf-cfrg-xchacha A.3.1 (24-byte nonce) known answers. These check the library the AEAD helpers are built
// on, so an update of the vendored files is caught here as well as in the handshake vectors.
static void primitivesAead() {
    const char* text = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, "
                       "sunscreen would be it.";
    const std::vector<uint8_t> plain(text, text + std::strlen(text));
    CHECK(plain.size() == 114);
    const Key key = K("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f");
    const auto aad = unhex("50515253c0c1c2c3c4c5c6c7");
    {   // RFC 8439 section 2.8.2 (ChaCha20-Poly1305, 12-byte nonce).
        const auto nonce = unhex("070000004041424344454647");
        CHECK(nonce.size() == 12);
        std::vector<uint8_t> ct(plain.size()), opened(plain.size());
        uint8_t tag[TagSize];
        crypto_aead_ctx ctx;
        crypto_aead_init_ietf(&ctx, key.data(), nonce.data());
        crypto_aead_write(&ctx, ct.data(), tag, aad.data(), aad.size(), plain.data(), plain.size());
        crypto_wipe(&ctx, sizeof ctx);
        expectBytes(tag, TagSize, "1ae10b594f09e26a7e902ecbd0600691", "RFC 8439 tag");
        expectBytes(ct.data(), 24,
                    "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fe", "RFC 8439 ciphertext prefix");
        crypto_aead_init_ietf(&ctx, key.data(), nonce.data());
        CHECK(crypto_aead_read(&ctx, opened.data(), tag, aad.data(), aad.size(), ct.data(), ct.size()) == 0);
        crypto_wipe(&ctx, sizeof ctx);
        CHECK(!std::memcmp(opened.data(), plain.data(), plain.size()));
    }
    {   // draft-irtf-cfrg-xchacha appendix A.3.1 (XChaCha20-Poly1305, 24-byte nonce).
        const auto nonce = unhex("404142434445464748494a4b4c4d4e4f5051525354555657");
        CHECK(nonce.size() == NonceSize);
        std::vector<uint8_t> ct(plain.size()), opened(plain.size());
        uint8_t tag[TagSize];
        crypto_aead_lock(ct.data(), tag, key.data(), nonce.data(), aad.data(), aad.size(), plain.data(), plain.size());
        expectBytes(tag, TagSize, "c0875924c1c7987947deafd8780acf49", "XChaCha A.3.1 tag");
        expectBytes(ct.data(), 32,
                    "bd6d179d3e83d43b9576579493c0e939572a1700252bfaccbed2902c21396cbb", "XChaCha A.3.1 ciphertext prefix");
        CHECK(crypto_aead_unlock(opened.data(), tag, key.data(), nonce.data(), aad.data(), aad.size(),
                                 ct.data(), ct.size()) == 0);
        CHECK(!std::memcmp(opened.data(), plain.data(), plain.size()));
        tag[0] ^= 1;
        CHECK(crypto_aead_unlock(opened.data(), tag, key.data(), nonce.data(), aad.data(), aad.size(),
                                 ct.data(), ct.size()) != 0);
    }
}

static P1 appendixP1() {
    P1 p;
    p.time = 1795900000000ULL;
    p.playerId = 0x0123456789abULL;
    const char* token = "kat-token-0123456789";
    std::memcpy(p.token.data(), token, std::strlen(token));
    p.gameBuild = 13300582;
    for (size_t i = 0; i < p.modBuild.size(); ++i) p.modBuild[i] = uint8_t(0x10 + i);
    p.protoLow = 1;
    p.protoHigh = 1;
    p.role = Role::Mod;
    return p;
}
static P2 appendixP2() {
    P2 p;
    p.serverIndex = 0x55667788;
    p.serverTime = 1795900000123ULL;
    p.lifetime = 3600;
    p.features = 0;
    p.protocol = 1;
    return p;
}

static void plaintexts() {
    const P1 p1 = appendixP1();
    const P2 p2 = appendixP2();
    uint8_t encoded1[P1Size], encoded2[P2Size];
    encodeP1(p1, encoded1);
    encodeP2(p2, encoded2);
    expectBytes(encoded1, P1Size, P1Hex, "P1 Appendix A bytes");
    expectBytes(encoded2, P2Size, P2Hex, "P2 Appendix A bytes");
    CHECK(P1Size == 128 && P2Size == 24);

    P1 back1;
    P2 back2;
    CHECK(decodeP1(encoded1, P1Size, back1) == Error::None);
    CHECK(decodeP2(encoded2, P2Size, back2) == Error::None);
    CHECK(back1.time == p1.time && back1.playerId == p1.playerId && back1.gameBuild == p1.gameBuild);
    CHECK(back1.protoLow == 1 && back1.protoHigh == 1 && back1.role == Role::Mod);
    CHECK(!std::memcmp(back1.token.data(), p1.token.data(), 32));
    CHECK(!std::memcmp(back1.modBuild.data(), p1.modBuild.data(), 16));
    CHECK(back2.serverIndex == p2.serverIndex && back2.serverTime == p2.serverTime);
    CHECK(back2.lifetime == 3600 && back2.features == 0 && back2.protocol == 1);

    {   // The encoder zeroes every padding byte, and the token is opaque 32 bytes.
        P1 p = p1;
        for (auto& b : p.token) b = 0xFF;
        uint8_t out[P1Size];
        std::memset(out, 0xAA, sizeof out);
        encodeP1(p, out);
        CHECK(allZero(out + 73, P1Size - 73));
        P1 back;
        CHECK(decodeP1(out, P1Size, back) == Error::None && !std::memcmp(back.token.data(), p.token.data(), 32));
        uint8_t out2[P2Size];
        std::memset(out2, 0xAA, sizeof out2);
        encodeP2(p2, out2);
        CHECK(out2[22] == 0 && out2[23] == 0);
        // An unknown role cannot be encoded.
        P1 bad = p1;
        bad.role = Role(5);
        bool threw = false;
        try { encodeP1(bad, out); } catch (const std::invalid_argument&) { threw = true; }
        CHECK(threw);
    }

    {   // Length: exactly 128 and 24. `out` is untouched by a refused decode.
        uint8_t buf[P1Size + 1] = {};
        std::memcpy(buf, encoded1, P1Size);
        const P1 sentinel = sentinelOf<P1>();
        for (size_t size : {size_t(0), size_t(1), size_t(127), size_t(129)}) {
            P1 out = sentinel;
            CHECK(decodeP1(buf, size, out) == Error::Size);
            CHECK(sameP1(out, sentinel));
        }
        P1 out = sentinel;
        CHECK(decodeP1(nullptr, P1Size, out) == Error::Size && sameP1(out, sentinel));
        uint8_t buf2[P2Size + 1] = {};
        std::memcpy(buf2, encoded2, P2Size);
        const P2 sentinel2 = sentinelOf<P2>();
        for (size_t size : {size_t(0), size_t(23), size_t(25)}) {
            P2 out2 = sentinel2;
            CHECK(decodeP2(buf2, size, out2) == Error::Size);
            CHECK(sameP2(out2, sentinel2));
        }
        { P2 out2 = sentinel2; CHECK(decodeP2(nullptr, P2Size, out2) == Error::Size); }
    }

    {   // Padding and role are part of the fixed encoding. Every P1 padding byte and both P2 padding bytes matter.
        const P1 sentinel = sentinelOf<P1>();
        for (size_t at = 73; at < P1Size; ++at) {
            auto changed = unhex(P1Hex);
            changed[at] = 1;
            P1 out = sentinel;
            CHECK(decodeP1(changed.data(), changed.size(), out) == Error::Plaintext);
            CHECK(sameP1(out, sentinel));
        }
        for (uint8_t role : {uint8_t(0), uint8_t(5), uint8_t(255)}) {
            auto changed = unhex(P1Hex);
            changed[72] = role;
            P1 out = sentinel;
            CHECK(decodeP1(changed.data(), changed.size(), out) == Error::Plaintext);
            CHECK(sameP1(out, sentinel));
        }
        const P2 sentinel2 = sentinelOf<P2>();
        for (size_t at : {size_t(22), size_t(23)}) {
            auto changed = unhex(P2Hex);
            changed[at] = 1;
            P2 out2 = sentinel2;
            CHECK(decodeP2(changed.data(), changed.size(), out2) == Error::Plaintext);
            CHECK(sameP2(out2, sentinel2));
        }
    }
}

static void appendixAead() {
    const auto c1 = unhex(C1Hex);
    const auto c2 = unhex(C2Hex);
    CHECK(c1.size() == InitCipherSize && InitCipherSize == 144);
    CHECK(c2.size() == ReplyCipherSize && ReplyCipherSize == 40);
    uint8_t p1[P1Size], p2[P2Size];
    encodeP1(appendixP1(), p1);
    encodeP2(appendixP2(), p2);
    const auto hInit = unhex(HInitHex);
    const auto hReply = unhex(HReplyHex);

    {   // c1 and c2 from the appendix, with k1/k2, counter 0, ad = h.
        uint8_t out[InitCipherSize];
        seal(out, K(K1Hex).data(), 0, hInit.data(), hInit.size(), p1, P1Size);
        expectBytes(out, sizeof out, C1Hex, "c1 Appendix A bytes");
        uint8_t opened[P1Size];
        CHECK(open(opened, K(K1Hex).data(), 0, hInit.data(), hInit.size(), c1.data(), P1Size));
        CHECK(!std::memcmp(opened, p1, P1Size));
        seal(out, K(K2Hex).data(), 0, hReply.data(), hReply.size(), p2, P2Size);
        expectBytes(out, ReplyCipherSize, C2Hex, "c2 Appendix A bytes");
        CHECK(open(opened, K(K2Hex).data(), 0, hReply.data(), hReply.size(), c2.data(), P2Size));
        CHECK(!std::memcmp(opened, p2, P2Size));
    }

    {   // The first DATA datagram: c2s, counter 1, the 20-byte header as ad and the inner 8-byte datagram.
        const auto hdr = HDR("4453523104000300887766550100000000000000");
        const auto inner = unhex("4453523102000000");
        uint8_t sealed[MaxInner];
        seal(sealed, K(C2sHex).data(), 1, hdr.data(), hdr.size(), inner.data(), inner.size());
        std::vector<uint8_t> datagram(hdr.begin(), hdr.end());
        datagram.insert(datagram.end(), sealed, sealed + inner.size() + TagSize);
        CHECK(datagram.size() == 44);
        expectBytes(datagram.data(), datagram.size(), DataHex, "first DATA Appendix A bytes");
        uint8_t opened[8];
        CHECK(open(opened, K(C2sHex).data(), 1, hdr.data(), hdr.size(), sealed, inner.size()));
        CHECK(!std::memcmp(opened, inner.data(), inner.size()));
        // Reflection: the client-to-server key never opens the server-to-client direction.
        std::memset(opened, 0x7E, sizeof opened);
        CHECK(!open(opened, K(S2cHex).data(), 1, hdr.data(), hdr.size(), sealed, inner.size()));
        CHECK(allZero(opened, sizeof opened));
        // Counter 2 under the same key makes another ciphertext; the nonce is the counter then zeros.
        uint8_t next[8 + TagSize];
        seal(next, K(C2sHex).data(), 2, hdr.data(), hdr.size(), inner.data(), inner.size());
        CHECK(std::memcmp(sealed, next, inner.size()) != 0);
        // A changed counter needs the matching nonce: the counter-1 datagram never opens as counter 2.
        CHECK(!open(opened, K(C2sHex).data(), 2, hdr.data(), hdr.size(), sealed, inner.size()));
        // The header is associated data: opening under a changed header fails.
        auto hdr2 = hdr;
        hdr2[6] = 1;   // DATA -> INIT
        CHECK(!open(opened, K(C2sHex).data(), 1, hdr2.data(), hdr2.size(), sealed, inner.size()));
        CHECK(allZero(opened, sizeof opened));
    }
}

static void makeServerInit(Handshake& hs) {
    CHECK(ds::keyschedule::begin(hs, S) == ds::keyschedule::Error::None);
    CHECK(ds::keyschedule::responderInit(hs, s, E, HDR(InitHeaderHex).data()) == ds::keyschedule::Error::None);
}
static void makeServerReply(Handshake& hs) {
    makeServerInit(hs);
    const auto c1 = unhex(C1Hex);
    CHECK(ds::keyschedule::mixInitCiphertext(hs, c1.data(), c1.size()) == ds::keyschedule::Error::None);
    Key Fout{};
    CHECK(ds::keyschedule::responderReply(hs, f, E, HDR(ReplyHeaderHex).data(), Fout) == ds::keyschedule::Error::None);
    CHECK(!std::memcmp(Fout.data(), F.data(), KeySize));
}
// A client that has sent its INIT and now expects the REPLY: the Reply phase with k2 and h after F, before c2.
static void makeClientAtReply(Handshake& hs) {
    CHECK(ds::keyschedule::begin(hs, S) == ds::keyschedule::Error::None);
    Key Eout{};
    CHECK(ds::keyschedule::initiatorInit(hs, e, HDR(InitHeaderHex).data(), Eout) == ds::keyschedule::Error::None);
    CHECK(!std::memcmp(Eout.data(), E.data(), KeySize));
    const auto c1 = unhex(C1Hex);
    CHECK(ds::keyschedule::mixInitCiphertext(hs, c1.data(), c1.size()) == ds::keyschedule::Error::None);
    CHECK(ds::keyschedule::initiatorReply(hs, e, F, HDR(ReplyHeaderHex).data()) == ds::keyschedule::Error::None);
}

static void handshakeRoundTrip() {
    Handshake client, server;
    const P1 p1 = appendixP1();
    const P2 p2 = appendixP2();
    const auto initHeader = HDR(InitHeaderHex);
    const auto replyHeader = HDR(ReplyHeaderHex);

    CHECK(ds::keyschedule::begin(client, S) == ds::keyschedule::Error::None);
    Key Eout{};
    CHECK(ds::keyschedule::initiatorInit(client, e, initHeader.data(), Eout) == ds::keyschedule::Error::None);
    uint8_t c1[InitCipherSize];
    CHECK(sealInit(client, p1, c1) == Error::None);
    expectBytes(c1, sizeof c1, C1Hex, "sealInit matches c1");
    std::vector<uint8_t> init(initHeader.begin(), initHeader.end());
    init.insert(init.end(), Eout.begin(), Eout.end());
    init.insert(init.end(), c1, c1 + InitCipherSize);
    CHECK(init.size() == ds::seal::InitSize && ds::seal::InitSize == 196);

    CHECK(ds::keyschedule::begin(server, S) == ds::keyschedule::Error::None);
    CHECK(ds::keyschedule::responderInit(server, s, E, initHeader.data()) == ds::keyschedule::Error::None);
    P1 gotP1;
    CHECK(openInit(server, c1, sizeof c1, gotP1) == Error::None);
    CHECK(server.phase == Phase::InitCiphertext);
    CHECK(gotP1.time == p1.time && gotP1.playerId == p1.playerId && gotP1.gameBuild == p1.gameBuild);
    CHECK(gotP1.protoLow == 1 && gotP1.protoHigh == 1 && gotP1.role == Role::Mod);
    CHECK(!std::memcmp(gotP1.token.data(), p1.token.data(), 32));
    CHECK(!std::memcmp(gotP1.modBuild.data(), p1.modBuild.data(), 16));

    Key Fout{};
    CHECK(ds::keyschedule::responderReply(server, f, E, replyHeader.data(), Fout) == ds::keyschedule::Error::None);
    uint8_t c2[ReplyCipherSize];
    CHECK(sealReply(server, p2, c2) == Error::None);
    expectBytes(c2, sizeof c2, C2Hex, "sealReply matches c2");
    std::vector<uint8_t> reply(replyHeader.begin(), replyHeader.end());
    reply.insert(reply.end(), Fout.begin(), Fout.end());
    reply.insert(reply.end(), c2, c2 + ReplyCipherSize);
    CHECK(reply.size() == ds::seal::ReplySize && ds::seal::ReplySize == 92);

    CHECK(ds::keyschedule::initiatorReply(client, e, F, replyHeader.data()) == ds::keyschedule::Error::None);
    P2 gotP2;
    CHECK(openReply(client, c2, sizeof c2, gotP2) == Error::None);
    CHECK(client.phase == Phase::Done && server.phase == Phase::Done);
    CHECK(gotP2.serverIndex == p2.serverIndex && gotP2.serverTime == p2.serverTime);
    CHECK(gotP2.lifetime == 3600 && gotP2.features == 0 && gotP2.protocol == 1);

    ds::keyschedule::SessionKeys ck, sk;
    CHECK(ds::keyschedule::sessionKeys(client, ck) == ds::keyschedule::Error::None);
    CHECK(ds::keyschedule::sessionKeys(server, sk) == ds::keyschedule::Error::None);
    expectBytes(ck.c2s.bytes, KeySize, C2sHex, "client c2s");
    expectBytes(ck.s2c.bytes, KeySize, S2cHex, "client s2c");
    expectBytes(sk.c2s.bytes, KeySize, C2sHex, "server c2s");
    expectBytes(sk.s2c.bytes, KeySize, S2cHex, "server s2c");
}

static void phasesAndSizes() {
    const P1 p1 = appendixP1();
    const P2 p2 = appendixP2();
    const auto c1 = unhex(C1Hex);
    const auto c2 = unhex(C2Hex);
    {   // Wrong phase: every wrapper refuses before touching anything.
        Handshake hs;
        uint8_t out[InitCipherSize];
        P1 p;
        CHECK(sealInit(hs, p1, out) == Error::Phase);
        CHECK(openInit(hs, c1.data(), c1.size(), p) == Error::Phase);
        P2 q;
        CHECK(sealReply(hs, p2, out) == Error::Phase);
        CHECK(openReply(hs, c2.data(), c2.size(), q) == Error::Phase);
        CHECK(ds::keyschedule::begin(hs, S) == ds::keyschedule::Error::None);
        Key Eout{};
        CHECK(ds::keyschedule::initiatorInit(hs, e, HDR(InitHeaderHex).data(), Eout) == ds::keyschedule::Error::None);
        CHECK(sealReply(hs, p2, out) == Error::Phase);
        CHECK(openReply(hs, c2.data(), c2.size(), q) == Error::Phase);
        CHECK(sealInit(hs, p1, out) == Error::None);
        CHECK(sealInit(hs, p1, out) == Error::Phase);   // already past the INIT
    }
    {   // Wrong sizes are refused before any AEAD work, and the phase is unchanged.
        Handshake server;
        makeServerInit(server);
        Key before = server.transcript;
        const P1 sentinel = sentinelOf<P1>();
        for (size_t size : {size_t(0), size_t(1), size_t(143), size_t(145), size_t(200)}) {
            P1 out = sentinel;
            CHECK(openInit(server, c1.data(), size, out) == Error::Size);
            CHECK(server.phase == Phase::Init && !std::memcmp(&server.transcript, &before, sizeof before));
            CHECK(sameP1(out, sentinel));
        }
        { P1 out = sentinel; CHECK(openInit(server, nullptr, c1.size(), out) == Error::Size); }

        Handshake client;
        makeClientAtReply(client);
        std::memcpy(&before, &client.transcript, sizeof before);
        const P2 sentinel2 = sentinelOf<P2>();
        for (size_t size : {size_t(0), size_t(39), size_t(41), size_t(100)}) {
            P2 out = sentinel2;
            CHECK(openReply(client, c2.data(), size, out) == Error::Size);
            CHECK(client.phase == Phase::Reply && !std::memcmp(&client.transcript, &before, sizeof before));
            CHECK(sameP2(out, sentinel2));
        }
        { P2 out = sentinel2; CHECK(openReply(client, nullptr, c2.size(), out) == Error::Size); }
    }
    {   // A valid tag over a malformed P1/P2 (nonzero padding, unknown role) is decryption after authentication,
        // then a refused encoding: the state does not advance and no field reaches the caller.
        Handshake client, server;
        CHECK(ds::keyschedule::begin(client, S) == ds::keyschedule::Error::None);
        Key Eout{};
        CHECK(ds::keyschedule::initiatorInit(client, e, HDR(InitHeaderHex).data(), Eout) == ds::keyschedule::Error::None);
        uint8_t plain[P1Size];
        encodeP1(p1, plain);
        plain[73] = 1;   // a nonzero padding byte
        uint8_t badC1[InitCipherSize];
        seal(badC1, client.handshakeKey.bytes, 0, client.transcript.data(), HashSize, plain, P1Size);

        makeServerInit(server);
        const P1 sentinel = sentinelOf<P1>();
        P1 got = sentinel;
        Key chain{};
        std::memcpy(chain.data(), server.chain.bytes, KeySize);
        const auto transcript = server.transcript;
        CHECK(openInit(server, badC1, sizeof badC1, got) == Error::Plaintext);
        CHECK(server.phase == Phase::Init);
        CHECK(sameP1(got, sentinel));
        CHECK(!std::memcmp(server.chain.bytes, chain.data(), KeySize));
        CHECK(!std::memcmp(server.transcript.data(), transcript.data(), HashSize));
        // The same holds for an unknown role.
        plain[73] = 0;
        plain[72] = 9;
        seal(badC1, client.handshakeKey.bytes, 0, client.transcript.data(), HashSize, plain, P1Size);
        got = sentinel;
        CHECK(openInit(server, badC1, sizeof badC1, got) == Error::Plaintext && server.phase == Phase::Init);
        CHECK(sameP1(got, sentinel));

        Handshake srv2, cli2;
        makeServerReply(srv2);
        makeClientAtReply(cli2);
        uint8_t plain2[P2Size];
        encodeP2(p2, plain2);
        plain2[22] = 1;
        uint8_t badC2[ReplyCipherSize];
        seal(badC2, cli2.handshakeKey.bytes, 0, cli2.transcript.data(), HashSize, plain2, P2Size);
        const P2 sentinel2 = sentinelOf<P2>();
        P2 got2 = sentinel2;
        CHECK(openReply(cli2, badC2, sizeof badC2, got2) == Error::Plaintext);
        CHECK(cli2.phase == Phase::Reply && sameP2(got2, sentinel2));
    }
}

static void tamperSweep() {
    const auto c1 = unhex(C1Hex);
    const auto c2 = unhex(C2Hex);
    {   // Every byte of INIT: the tag check runs before P1 is read, so the answer is Auth, not Plaintext, and the
        // handshake and the caller's output do not change.
        for (size_t at = 0; at < c1.size(); ++at) {
            Handshake server;
            makeServerInit(server);
            Key chain{}, key{};
            std::memcpy(chain.data(), server.chain.bytes, KeySize);
            std::memcpy(key.data(), server.handshakeKey.bytes, KeySize);
            const auto transcript = server.transcript;
            auto bad = c1;
            bad[at] ^= 0x01;
            const P1 sentinel = sentinelOf<P1>();
            P1 out = sentinel;
            CHECK(openInit(server, bad.data(), bad.size(), out) == Error::Auth);
            CHECK(server.phase == Phase::Init);
            CHECK(sameP1(out, sentinel));
            CHECK(!std::memcmp(server.chain.bytes, chain.data(), KeySize));
            CHECK(!std::memcmp(server.handshakeKey.bytes, key.data(), KeySize));
            CHECK(!std::memcmp(server.transcript.data(), transcript.data(), HashSize));
        }
        // After a refused INIT the same server still opens the untouched one: the refusal is not sticky.
        Handshake server;
        makeServerInit(server);
        auto bad = c1;
        bad[0] ^= 0x80;
        P1 discarded;
        CHECK(openInit(server, bad.data(), bad.size(), discarded) == Error::Auth);
        P1 good;
        CHECK(openInit(server, c1.data(), c1.size(), good) == Error::None);
        CHECK(good.playerId == appendixP1().playerId);
    }
    {   // Every byte of REPLY, at the server's Reply phase / the client's Reply phase.
        for (size_t at = 0; at < c2.size(); ++at) {
            Handshake client;
            makeClientAtReply(client);
            const auto transcript = client.transcript;
            auto bad = c2;
            bad[at] ^= 0x01;
            const P2 sentinel = sentinelOf<P2>();
            P2 out = sentinel;
            CHECK(openReply(client, bad.data(), bad.size(), out) == Error::Auth);
            CHECK(client.phase == Phase::Reply);
            CHECK(sameP2(out, sentinel));
            CHECK(!std::memcmp(client.transcript.data(), transcript.data(), HashSize));
        }
    }
    {   // Truncation and extension are already a size refusal; a changed associated data refuses too.
        Handshake client;
        makeClientAtReply(client);
        P2 out;
        auto shortened = c2;
        shortened.pop_back();
        CHECK(openReply(client, shortened.data(), shortened.size(), out) == Error::Size);
        auto extended = c2;
        extended.push_back(0);
        CHECK(openReply(client, extended.data(), extended.size(), out) == Error::Size);
        // The tag is bound to the transcript: a REPLY sealed over a changed h does not open.
        uint8_t plain2[P2Size];
        encodeP2(appendixP2(), plain2);
        auto otherAad = client.transcript;
        otherAad[0] ^= 0x01;
        uint8_t sealedP2[ReplyCipherSize];
        seal(sealedP2, client.handshakeKey.bytes, 0, otherAad.data(), otherAad.size(), plain2, P2Size);
        const P2 sentinel = sentinelOf<P2>();
        P2 got = sentinel;
        CHECK(openReply(client, sealedP2, sizeof sealedP2, got) == Error::Auth);
        CHECK(client.phase == Phase::Reply && sameP2(got, sentinel));
    }
}

static void lengthsAndWipe() {
    const Key key = K(C2sHex);
    uint8_t aad[HeaderSize] = {};
    {   // Bounded lengths: every inner size the envelope carries, 0 through 1200, round-trips.
        std::vector<uint8_t> plain(MaxInner), sealed(MaxInner + TagSize), opened(MaxInner);
        for (size_t n = 0; n <= MaxInner; ++n) {
            if (n) for (size_t i = 0; i < n; ++i) plain[i] = uint8_t(i * 31 + n);
            uint64_t counter = 1 + n;
            seal(sealed.data(), key.data(), counter, aad, sizeof aad, plain.data(), n);
            CHECK(open(opened.data(), key.data(), counter, aad, sizeof aad, sealed.data(), n));
            CHECK(!std::memcmp(opened.data(), plain.data(), n));
        }
        // 1200 inner bytes + 20 header + 16 tag is the envelope's 1236-byte maximum.
        CHECK(HeaderSize + MaxInner + TagSize == ds::seal::MaxDatagram && ds::seal::MaxDatagram == 1236);
    }
    {   // A failed open wipes its output, so no stale plaintext survives; the successful path writes exactly it.
        uint8_t sealedBuf[P1Size + TagSize];
        uint8_t plain[P1Size];
        encodeP1(appendixP1(), plain);
        seal(sealedBuf, key.data(), 7, aad, sizeof aad, plain, P1Size);
        uint8_t opened[P1Size];
        std::memset(opened, 0x7E, sizeof opened);
        CHECK(open(opened, key.data(), 7, aad, sizeof aad, sealedBuf, P1Size));
        CHECK(!std::memcmp(opened, plain, P1Size));
        sealedBuf[P1Size] ^= 0x01;   // break the tag
        std::memset(opened, 0x7E, sizeof opened);
        CHECK(!open(opened, key.data(), 7, aad, sizeof aad, sealedBuf, P1Size));
        CHECK(allZero(opened, sizeof opened));
    }
    {   // Wiping a decoded P1 removes the token; a wiped P2 is all zero.
        P1 p = appendixP1();
        std::memset(p.token.data(), 0xFF, p.token.size());
        CHECK(!allZero(p.token.data(), p.token.size()));
        wipe(p);
        CHECK(allZero(&p, sizeof p));
        P2 q = appendixP2();
        wipe(q);
        CHECK(allZero(&q, sizeof q));
        // A decoded P1 keeps only what the caller asked for; it is the caller's to wipe too.
        uint8_t encoded[P1Size];
        encodeP1(appendixP1(), encoded);
        P1 decoded;
        CHECK(decodeP1(encoded, sizeof encoded, decoded) == Error::None && !allZero(decoded.token.data(), 32));
        wipe(decoded);
        CHECK(allZero(&decoded, sizeof decoded));
    }
}

int main() {
    primitivesAead(); plaintexts(); appendixAead(); handshakeRoundTrip(); phasesAndSizes(); tamperSweep(); lengthsAndWipe();
    if (failures) return 1;
    std::puts("handshake tests passed");
    return 0;
}
