// The NK handshake's X25519/transcript key schedule (keyschedule.h; docs/design/transport-security.md on the
// design/st-transport branch, "Handshake" and Appendix A). RFC 7748 X25519 and RFC 7693 BLAKE2b-512 primitives; the
// Appendix A key schedule through both roles with the known c1 and c2 as transcript inputs; refusals for all-zero
// and low-order points, wrong headers, wrong ciphertext sizes, a mismatched key and a wrong phase; and the wiping of
// Secret, SessionKeys and a Handshake's secret members.
#include "../keyschedule.h"
#include <cstddef>
#include <cstring>
#include <new>
#include <string>
#include <vector>
#define TEST_LABEL "keyschedule"
#include "../../common/test_support.h"
using namespace ds::keyschedule;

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
static void expect(const uint8_t* got, const char* hex, const char* what) {
    const auto want = unhex(hex);
    CHECK(want.size() == KeySize);
    check_msg(want.size() == KeySize && !std::memcmp(got, want.data(), KeySize), what);
}
static void expect(const Key& got, const char* hex, const char* what) { expect(got.data(), hex, what); }
static void expect(const Secret& got, const char* hex, const char* what) { expect(got.bytes, hex, what); }
static std::array<uint8_t, HeaderSize> HDR(const char* hex) {
    const auto v = unhex(hex);
    REQUIRE(v.size() == HeaderSize);
    std::array<uint8_t, HeaderSize> out{};
    std::memcpy(out.data(), v.data(), HeaderSize);
    return out;
}
static bool allZero(const uint8_t* p, size_t n) { for (size_t i = 0; i < n; ++i) if (p[i]) return false; return true; }

static const char* const InitHeaderHex = "4453523104000100443322110000000000000000";
static const char* const ReplyHeaderHex = "4453523104000200443322110000000000000000";

static void primitives() {
    // RFC 7748 section 6.1.
    const Key alice = K("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    const Key bob = K("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    const Key alicePublic = K("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
    const Key bobPublic = K("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f");
    expect(publicKey(alice).data(), "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a", "Alice public key");
    expect(publicKey(bob).data(), "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f", "Bob public key");
    Key shared{};
    CHECK(sharedSecret(shared, alice, bobPublic));
    expect(shared, "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742", "DH(Alice, Bob)");
    CHECK(sharedSecret(shared, bob, alicePublic));
    expect(shared, "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742", "DH(Bob, Alice)");

    // RFC 7748 section 5.2, first vector.
    const Key scalar = K("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4");
    const Key u = K("e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c");
    CHECK(sharedSecret(shared, scalar, u));
    expect(shared, "c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552", "RFC 7748 5.2 first vector");

    // RFC 7693: BLAKE2b-512 of "abc", through the vendored library directly (the schedule uses its 32-byte form).
    uint8_t digest[64]{};
    crypto_blake2b(digest, sizeof digest, reinterpret_cast<const uint8_t*>("abc"), 3);
    const auto want = unhex("ba80a53f981c4d0d6a2797b69f12f6e94c212f14685ac4b74b12bb6fdbffa2d1"
                            "7d87c5392aab792dc252d5de4533cc9518d38aa8dbf1925ab92386edd4009923");
    CHECK(want.size() == sizeof digest && !std::memcmp(digest, want.data(), sizeof digest));

    // The protocol name and H(ck0 || S): the first two values of Appendix A's handshake.
    const Key ck0 = hash(reinterpret_cast<const uint8_t*>(ProtocolName), sizeof ProtocolName - 1);
    expect(ck0, "2c37a1441ac0a278eda512c4692272dd1d736a027f5a2895c4b95ffc35e84d4a", "ck0");
    const Key h0 = hashParts({{ck0.data(), HashSize}, {alicePublic.data(), KeySize}});
    expect(h0, "05676d1ac2891e916dc758bd3a84c27360135c926cd74c19b809a3649b5b273b", "h after S");

    // An all-zero public key is a low-order point: refused, and the output is wiped.
    Key zero{};
    shared = K("ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff");
    CHECK(!sharedSecret(shared, alice, zero));
    CHECK(allZero(shared.data(), shared.size()));
}

static void appendixA() {
    const Key S = K("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
    const Key s = K("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    const Key e = K("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    const Key E = K("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f");
    const Key f = K("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4");
    const Key F = K("1c9fd88f45606d932a80c71824ae151d15d73e77de38e8e000852e614fae7019");
    const auto initHeader = HDR(InitHeaderHex);
    const auto replyHeader = HDR(ReplyHeaderHex);
    const auto c1 = unhex("e74ec0171d0985a0c1f3750db49f1f8376c28f75ca0558252a331dfa438a001e3372ee29d3ce4e896bd3"
                          "1ff019420c92e9f3e3ba813bb45067a3ad98b7c3a4c0d03a538552ad2b2ad4e4d95c20f50a1dc3bc99a9d6d5"
                          "b5dc667034e950474834b31763c78b5fdee047a2170394f35e9b8822ba793381610af79e374744d5326c339b"
                          "12b1120e513ff0b911f623e7e32a");
    const auto c2 = unhex("4fc1aaa00bc158d12c7ead6b07e2ddd1d1ce767b49ca42577af96412c14c0bd4544f984b75f7cb8d");
    CHECK(c1.size() == InitCipherSize);
    CHECK(c2.size() == ReplyCipherSize);

    // Both roles run the schedule; every value they produce is compared with the appendix and with the other role.
    Handshake client, server;
    CHECK(begin(client, S) == Error::None);
    CHECK(begin(server, S) == Error::None);
    expect(client.chain, "2c37a1441ac0a278eda512c4692272dd1d736a027f5a2895c4b95ffc35e84d4a", "client ck0");
    expect(client.transcript, "05676d1ac2891e916dc758bd3a84c27360135c926cd74c19b809a3649b5b273b", "client h after S");

    Key derivedE{};
    CHECK(initiatorInit(client, e, initHeader.data(), derivedE) == Error::None);
    expect(derivedE.data(), "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f", "client ephemeral public key");
    expect(client.transcript, "cc1efc5c7e800a9c9a0f0a7d2f2c7b8d9675f3acda6c3102da69365d3d516615", "client h after INIT header and E");
    expect(client.handshakeKey, "0333830138a93253977446c23199fd7c4a7f017dcff5c67eee7d87b90c351398", "client k1");
    CHECK(responderInit(server, s, E, initHeader.data()) == Error::None);
    expect(server.transcript, "cc1efc5c7e800a9c9a0f0a7d2f2c7b8d9675f3acda6c3102da69365d3d516615", "server h after INIT header and E");
    expect(server.handshakeKey, "0333830138a93253977446c23199fd7c4a7f017dcff5c67eee7d87b90c351398", "server k1");
    CHECK(!std::memcmp(client.chain.bytes, server.chain.bytes, KeySize));
    CHECK(!std::memcmp(client.transcript.data(), server.transcript.data(), HashSize));

    CHECK(mixInitCiphertext(client, c1.data(), c1.size()) == Error::None);
    CHECK(mixInitCiphertext(server, c1.data(), c1.size()) == Error::None);
    expect(client.transcript, "01f9da26bd1b5e9cc4e6710fe4a29f7ec4285b3e216b118b3b6502f4b0131040", "client h after c1");
    CHECK(!std::memcmp(client.transcript.data(), server.transcript.data(), HashSize));

    CHECK(initiatorReply(client, e, F, replyHeader.data()) == Error::None);
    expect(client.transcript, "3876b1e91c49dfcfefdb2e0ad85ea101ba69d55ec54b108a9ca599cf1939a05d", "client h after REPLY header and F");
    expect(client.handshakeKey, "e519326c26f94b661435f4afbf52abca4ee504463e53e8b2e840bf5adcf438d6", "client k2");
    Key derivedF{};
    CHECK(responderReply(server, f, E, replyHeader.data(), derivedF) == Error::None);
    expect(derivedF.data(), "1c9fd88f45606d932a80c71824ae151d15d73e77de38e8e000852e614fae7019", "server ephemeral public key");
    expect(server.transcript, "3876b1e91c49dfcfefdb2e0ad85ea101ba69d55ec54b108a9ca599cf1939a05d", "server h after REPLY header and F");
    expect(server.handshakeKey, "e519326c26f94b661435f4afbf52abca4ee504463e53e8b2e840bf5adcf438d6", "server k2");
    CHECK(!std::memcmp(client.chain.bytes, server.chain.bytes, KeySize));

    CHECK(mixReplyCiphertext(client, c2.data(), c2.size()) == Error::None);
    CHECK(mixReplyCiphertext(server, c2.data(), c2.size()) == Error::None);
    expect(client.transcript, "4fbf4088396ebefa8cb9e3a113f79ebd48c2b18743ef021ba2d79b13cc89e8ff", "client h after c2");

    SessionKeys clientKeys, serverKeys;
    CHECK(sessionKeys(client, clientKeys) == Error::None);
    CHECK(sessionKeys(server, serverKeys) == Error::None);
    expect(clientKeys.c2s, "5be6bc5de9835bb1a05d3d89a8acc69b93bdfc8de36f4827420aad760af81825", "client c2s");
    expect(clientKeys.s2c, "0785b1ceff627158fac779f14d9778f5643ad70dedb00351673e7a0a46783668", "client s2c");
    expect(serverKeys.c2s, "5be6bc5de9835bb1a05d3d89a8acc69b93bdfc8de36f4827420aad760af81825", "server c2s");
    expect(serverKeys.s2c, "0785b1ceff627158fac779f14d9778f5643ad70dedb00351673e7a0a46783668", "server s2c");
    CHECK(!std::memcmp(clientKeys.c2s.bytes, serverKeys.c2s.bytes, KeySize));
    CHECK(!std::memcmp(clientKeys.s2c.bytes, serverKeys.s2c.bytes, KeySize));
}

static void refusals() {
    const Key S = K("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
    const Key s = K("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    const Key bob = K("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    const Key e = bob;
    const Key E = K("de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f");
    const Key f = K("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4");
    const Key F = K("1c9fd88f45606d932a80c71824ae151d15d73e77de38e8e000852e614fae7019");
    const auto initHeader = HDR(InitHeaderHex);
    const auto replyHeader = HDR(ReplyHeaderHex);
    const auto c1 = unhex("e74ec0171d0985a0c1f3750db49f1f8376c28f75ca0558252a331dfa438a001e3372ee29d3ce4e896bd3"
                          "1ff019420c92e9f3e3ba813bb45067a3ad98b7c3a4c0d03a538552ad2b2ad4e4d95c20f50a1dc3bc99a9d6d5"
                          "b5dc667034e950474834b31763c78b5fdee047a2170394f35e9b8822ba793381610af79e374744d5326c339b"
                          "12b1120e513ff0b911f623e7e32a");
    const auto c2 = unhex("4fc1aaa00bc158d12c7ead6b07e2ddd1d1ce767b49ca42577af96412c14c0bd4544f984b75f7cb8d");
    CHECK(c1.size() == InitCipherSize && c2.size() == ReplyCipherSize);

    {   // All-zero and low-order points are refused, at begin and at the DH; a wrong static key is refused.
        Handshake hs;
        Key zero{};
        CHECK(begin(hs, zero) == Error::ZeroPoint);
        Key low = K("0100000000000000000000000000000000000000000000000000000000000000");   // u = 1, a low-order point
        CHECK(begin(hs, low) == Error::None);
        Key ignored{};
        CHECK(initiatorInit(hs, e, initHeader.data(), ignored) == Error::ZeroShared);
        CHECK(begin(hs, S) == Error::None);
        CHECK(responderInit(hs, s, zero, initHeader.data()) == Error::ZeroShared);
        CHECK(begin(hs, S) == Error::None);
        CHECK(responderInit(hs, s, low, initHeader.data()) == Error::ZeroShared);
        CHECK(begin(hs, S) == Error::None);
        CHECK(responderInit(hs, bob, E, initHeader.data()) == Error::Key);
    }
    {   // Headers: every field of INIT and REPLY is checked; the index is not.
        auto rejectsInit = [&](const std::array<uint8_t, HeaderSize>& header) {
            Handshake hs;
            CHECK(begin(hs, S) == Error::None);
            Key Eout{};
            CHECK(initiatorInit(hs, e, header.data(), Eout) == Error::Header);
            CHECK(hs.phase == Phase::Start);
        };
        for (int i = 0; i < 4; ++i) { auto h = initHeader; h[i] ^= 1; rejectsInit(h); }
        for (uint16_t v : {uint16_t(0), uint16_t(1), uint16_t(3), uint16_t(5), uint16_t(0xffff)}) {
            auto h = initHeader; h[4] = uint8_t(v); h[5] = uint8_t(v >> 8); rejectsInit(h);
        }
        for (uint8_t kind : {uint8_t(0), uint8_t(2), uint8_t(3), uint8_t(4), uint8_t(255)}) {
            auto h = initHeader; h[6] = kind; rejectsInit(h);
        }
        { auto h = initHeader; h[7] = 1; rejectsInit(h); }
        { auto h = initHeader; h[12] = 1; rejectsInit(h); }
        { auto h = initHeader; for (uint32_t index : {uint32_t(0), uint32_t(0xffffffff)}) {
              for (unsigned i = 0; i < 4; ++i) h[8 + i] = uint8_t(index >> (8 * i));
              Handshake hs; CHECK(begin(hs, S) == Error::None); Key Eout{};
              CHECK(initiatorInit(hs, e, h.data(), Eout) == Error::None);
          } }

        auto rejectsReply = [&](const std::array<uint8_t, HeaderSize>& header) {
            Handshake client;
            CHECK(begin(client, S) == Error::None);
            Key Eout{};
            CHECK(initiatorInit(client, e, initHeader.data(), Eout) == Error::None);
            CHECK(mixInitCiphertext(client, c1.data(), c1.size()) == Error::None);
            CHECK(initiatorReply(client, e, F, header.data()) == Error::Header);
            CHECK(client.phase == Phase::InitCiphertext);
        };
        for (int i = 0; i < 4; ++i) { auto h = replyHeader; h[i] ^= 1; rejectsReply(h); }
        { auto h = replyHeader; h[6] = uint8_t(ds::seal::Kind::Init); rejectsReply(h); }
        { auto h = replyHeader; h[7] = 1; rejectsReply(h); }
        { auto h = replyHeader; h[19] = 8; rejectsReply(h); }
    }
    {   // Ciphertext sizes. A null pointer is refused too.
        Handshake hs;
        CHECK(begin(hs, S) == Error::None);
        Key Eout{};
        CHECK(initiatorInit(hs, e, initHeader.data(), Eout) == Error::None);
        CHECK(mixInitCiphertext(hs, nullptr, InitCipherSize) == Error::Size);
        CHECK(mixInitCiphertext(hs, c1.data(), InitCipherSize - 1) == Error::Size);
        auto tooLong1 = c1;
        tooLong1.push_back(0xAA);
        CHECK(mixInitCiphertext(hs, tooLong1.data(), tooLong1.size()) == Error::Size);
        CHECK(mixInitCiphertext(hs, c1.data(), InitCipherSize) == Error::None);
        CHECK(initiatorReply(hs, e, F, replyHeader.data()) == Error::None);
        CHECK(mixReplyCiphertext(hs, nullptr, ReplyCipherSize) == Error::Size);
        CHECK(mixReplyCiphertext(hs, c2.data(), ReplyCipherSize - 1) == Error::Size);
        auto tooLong2 = c2;
        tooLong2.push_back(0xAA);
        CHECK(mixReplyCiphertext(hs, tooLong2.data(), tooLong2.size()) == Error::Size);
        CHECK(mixReplyCiphertext(hs, c2.data(), ReplyCipherSize) == Error::None);
        SessionKeys keys;
        CHECK(sessionKeys(hs, keys) == Error::None);
    }
    {   // Phase order: no reply before the INIT ciphertext, no session before the REPLY ciphertext, no second INIT.
        Handshake hs;
        CHECK(begin(hs, S) == Error::None);
        Key ignored{};
        CHECK(initiatorReply(hs, e, F, replyHeader.data()) == Error::Phase);
        CHECK(mixReplyCiphertext(hs, c2.data(), c2.size()) == Error::Phase);
        SessionKeys keys;
        CHECK(sessionKeys(hs, keys) == Error::Phase);
        CHECK(initiatorInit(hs, e, initHeader.data(), ignored) == Error::None);
        CHECK(initiatorInit(hs, e, initHeader.data(), ignored) == Error::Phase);
        CHECK(initiatorReply(hs, e, F, replyHeader.data()) == Error::Phase);   // c1 not mixed yet
        CHECK(mixInitCiphertext(hs, c1.data(), c1.size()) == Error::None);
        CHECK(initiatorReply(hs, e, F, replyHeader.data()) == Error::None);
        CHECK(sessionKeys(hs, keys) == Error::Phase);                          // c2 not mixed yet
    }
    {   // A key that does not match this handshake's transcript is refused.
        Handshake client;
        CHECK(begin(client, S) == Error::None);
        Key Eout{};
        CHECK(initiatorInit(client, e, initHeader.data(), Eout) == Error::None);
        CHECK(mixInitCiphertext(client, c1.data(), c1.size()) == Error::None);
        CHECK(initiatorReply(client, s, F, replyHeader.data()) == Error::Key);   // the wrong ephemeral secret (Alice, not Bob)
        CHECK(client.phase == Phase::InitCiphertext);

        Handshake server;
        CHECK(begin(server, S) == Error::None);
        CHECK(responderInit(server, s, E, initHeader.data()) == Error::None);
        CHECK(mixInitCiphertext(server, c1.data(), c1.size()) == Error::None);
        Key Fout{};
        Key wrongE{};
        CHECK(responderReply(server, f, wrongE, replyHeader.data(), Fout) == Error::Key);
        CHECK(server.phase == Phase::InitCiphertext);
    }
}

static void transcriptChanges() {
    // A changed ciphertext changes the final session keys: c1 and c2 are part of the transcript. (The AEAD that
    // produces them and checks their tags is a later stage; here they are the appendix's bytes with one bit flipped.)
    const Key S = K("8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
    const Key e = K("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    const Key F = K("1c9fd88f45606d932a80c71824ae151d15d73e77de38e8e000852e614fae7019");
    const auto initHeader = HDR(InitHeaderHex);
    const auto replyHeader = HDR(ReplyHeaderHex);
    auto c1 = unhex("e74ec0171d0985a0c1f3750db49f1f8376c28f75ca0558252a331dfa438a001e3372ee29d3ce4e896bd3"
                    "1ff019420c92e9f3e3ba813bb45067a3ad98b7c3a4c0d03a538552ad2b2ad4e4d95c20f50a1dc3bc99a9d6d5"
                    "b5dc667034e950474834b31763c78b5fdee047a2170394f35e9b8822ba793381610af79e374744d5326c339b"
                    "12b1120e513ff0b911f623e7e32a");
    auto c2 = unhex("4fc1aaa00bc158d12c7ead6b07e2ddd1d1ce767b49ca42577af96412c14c0bd4544f984b75f7cb8d");
    auto run = [&](const std::vector<uint8_t>& transcript1, const std::vector<uint8_t>& transcript2, Key& c2s, Key& s2c) {
        Handshake client;
        CHECK(begin(client, S) == Error::None);
        Key Eout{};
        CHECK(initiatorInit(client, e, initHeader.data(), Eout) == Error::None);
        CHECK(mixInitCiphertext(client, transcript1.data(), transcript1.size()) == Error::None);
        CHECK(initiatorReply(client, e, F, replyHeader.data()) == Error::None);
        CHECK(mixReplyCiphertext(client, transcript2.data(), transcript2.size()) == Error::None);
        SessionKeys keys;
        CHECK(sessionKeys(client, keys) == Error::None);
        std::memcpy(c2s.data(), keys.c2s.bytes, KeySize);
        std::memcpy(s2c.data(), keys.s2c.bytes, KeySize);
    };
    Key c2s{};
    Key s2c{};
    run(c1, c2, c2s, s2c);
    const Key baseline2s = c2s, baselines = s2c;
    for (size_t at : {size_t(0), size_t(1), size_t(31), size_t(32), size_t(143)}) {
        auto changed = c1; changed[at] ^= 1;
        run(changed, c2, c2s, s2c);
        CHECK(std::memcmp(c2s.data(), baseline2s.data(), KeySize) != 0);
        CHECK(std::memcmp(s2c.data(), baselines.data(), KeySize) != 0);
    }
    for (size_t at : {size_t(0), size_t(16), size_t(39)}) {
        auto changed = c2; changed[at] ^= 1;
        run(c1, changed, c2s, s2c);
        CHECK(std::memcmp(c2s.data(), baseline2s.data(), KeySize) != 0);
        CHECK(std::memcmp(s2c.data(), baselines.data(), KeySize) != 0);
    }
}

static void wiping() {
    CHECK(sizeof(Secret) == KeySize);
    {   // Destruction wipes the bytes.
        alignas(Secret) unsigned char storage[sizeof(Secret)];
        std::memset(storage, 0xAA, sizeof storage);
        auto* secret = new (storage) Secret();
        std::memset(secret->bytes, 0x5A, KeySize);
        CHECK(!allZero(secret->bytes, KeySize));
        secret->~Secret();
        CHECK(allZero(storage, sizeof storage));
    }
    {   // Moving copies then wipes the source; a move assignment wipes both the old target and the source.
        Secret a;
        std::memset(a.bytes, 0x5A, KeySize);
        Secret b(std::move(a));
        CHECK(allZero(a.bytes, KeySize));
        CHECK(b.bytes[0] == 0x5A && b.bytes[KeySize - 1] == 0x5A);
        Secret c;
        std::memset(c.bytes, 0x77, KeySize);
        c = std::move(b);
        CHECK(allZero(b.bytes, KeySize));
        CHECK(c.bytes[0] == 0x5A && c.bytes[KeySize - 1] == 0x5A);
    }
    {   // SessionKeys and a Handshake wipe their secret members when destroyed.
        alignas(SessionKeys) unsigned char keysStorage[sizeof(SessionKeys)];
        std::memset(keysStorage, 0xAA, sizeof keysStorage);
        auto* keys = new (keysStorage) SessionKeys();
        std::memset(keys->c2s.bytes, 0x11, KeySize);
        std::memset(keys->s2c.bytes, 0x22, KeySize);
        keys->~SessionKeys();
        CHECK(allZero(keysStorage, 2 * KeySize));

        alignas(Handshake) unsigned char hsStorage[sizeof(Handshake)];
        std::memset(hsStorage, 0xAA, sizeof hsStorage);
        auto* hs = new (hsStorage) Handshake();
        std::memset(hs->chain.bytes, 0x33, KeySize);
        std::memset(hs->handshakeKey.bytes, 0x44, KeySize);
        hs->~Handshake();
        const size_t chainAt = offsetof(Handshake, chain) + offsetof(Secret, bytes);
        const size_t keyAt = offsetof(Handshake, handshakeKey) + offsetof(Secret, bytes);
        CHECK(allZero(hsStorage + chainAt, KeySize));
        CHECK(allZero(hsStorage + keyAt, KeySize));
    }
}

int main() {
    primitives(); appendixA(); refusals(); transcriptChanges(); wiping();
    if (failures) return 1;
    std::puts("keyschedule tests passed");
    return 0;
}
