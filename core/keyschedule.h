#pragma once
// The NK handshake's X25519/transcript key schedule (docs/design/transport-security.md on the
// design/st-transport branch, "Handshake" and Appendix A). Game-free and header-only, built on the vendored
// Monocypher 4.0.3: X25519, BLAKE2b-256 and the keyed BLAKE2b that serves as the pseudo-random function.
//
// This is the key schedule only. It takes the handshake's wire header and ephemeral public key, advances the
// transcript hash and derives the handshake keys and the two session keys. The caller owns the envelope, the AEAD
// (c1 and c2 are transcript inputs here), the plaintext encodings P1 and P2, the clocks, tokens and rate limits
// and every trust decision. Those are separate stages and are deliberately absent:
//
//   - No AEAD: the design's XChaCha20-Poly1305 seal/open, the nonce and associated-data construction and the
//     plaintext of INIT and REPLY are not implemented here. c1 and c2 enter as opaque transcript bytes.
//   - No trust, pinning, key distribution or invitation format.
//   - No plain/encrypt policy, HTTP, roaming, rekeying, server links or voice keys. In particular the design fixes
//     neither the rekey derivation nor how --link-key is mixed in, so they are not implemented.
//
// The schedule is the design's, with H a 32-byte BLAKE2b and PRF a BLAKE2b keyed with 32 bytes and truncated to 32:
//
//   ck0 = H("OpenStrand-NK-25519-XChaChaPoly-BLAKE2b-v1")     h = H(ck0 || S)
//   INIT:  h = H(h || hdr || E)   prk = PRF(ck0, DH(e, S))
//          ck1 = PRF(prk, 0x01)   k1 = PRF(prk, ck1 || 0x02)
//   REPLY: h = H(h || hdr || F)   prk = PRF(ck1, DH(f, E))
//          ck2 = PRF(prk, 0x01)   k2 = PRF(prk, ck2 || 0x02)
//   after c1 and c2 are mixed into h:
//          c2s = PRF(ck2, "c2s" || h)     s2c = PRF(ck2, "s2c" || h)
//
// All integers are little endian. The header is the sealed envelope's 20-byte header (seal.h); this module checks
// its magic, version, kind, flags and zero handshake counter, and leaves the index to the caller. X25519 results of
// 32 zero bytes (an all-zero or low-order point) are refused: DH() returns an error and the handshake does not
// advance. Invalid headers, wrong ciphertext sizes, wrong phases and a static/ephemeral key that does not match the
// transcript are refused the same way. The stack intermediates (the shared secret and prk) and the k1/k2 label are
// wiped before returning; the chain and handshake keys live in `Secret`, which wipes its bytes on destruction and
// when moved from. The caller still owns and must wipe the ephemeral private key it passes in.
#include "../vendor/monocypher/monocypher.h"
#include "seal.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <utility>

namespace ds::keyschedule {
constexpr size_t KeySize = 32, HashSize = 32, HeaderSize = 20;
constexpr size_t InitCipherSize = 144, ReplyCipherSize = 40;   // appendix A: P1 128 + tag, P2 24 + tag
constexpr char ProtocolName[] = "OpenStrand-NK-25519-XChaChaPoly-BLAKE2b-v1";

using Key = std::array<uint8_t, KeySize>;

enum class Error : uint8_t {
    None,
    Phase,      // a step was called out of order
    Header,     // not the wire header the step expects
    Size,       // a ciphertext of the wrong length
    Key,        // a static or ephemeral key does not match the handshake
    ZeroPoint,  // a public key of 32 zero bytes
    ZeroShared, // X25519 returned 32 zero bytes
};

// A 32-byte secret: zero on construction, wiped on destruction and when moved from, never copied.
struct Secret {
    uint8_t bytes[KeySize]{};
    Secret() = default;
    explicit Secret(const Key& key) { std::memcpy(bytes, key.data(), KeySize); }
    // Takes ownership of a temporary: copies it, then wipes it, so a PRF result does not linger in a Key.
    explicit Secret(Key&& key) {
        std::memcpy(bytes, key.data(), KeySize);
        crypto_wipe(key.data(), KeySize);
    }
    Secret(const Secret&) = delete;
    Secret& operator=(const Secret&) = delete;
    Secret(Secret&& other) noexcept {
        std::memcpy(bytes, other.bytes, KeySize);
        crypto_wipe(other.bytes, KeySize);
    }
    Secret& operator=(Secret&& other) noexcept {
        if (this != &other) {
            crypto_wipe(bytes, KeySize);
            std::memcpy(bytes, other.bytes, KeySize);
            crypto_wipe(other.bytes, KeySize);
        }
        return *this;
    }
    ~Secret() { crypto_wipe(bytes, KeySize); }
};

// The session keys, one per direction; wiped when destroyed.
struct SessionKeys {
    Secret c2s, s2c;
    SessionKeys() = default;
    SessionKeys(const SessionKeys&) = delete;
    SessionKeys& operator=(const SessionKeys&) = delete;
    SessionKeys(SessionKeys&&) = default;
    SessionKeys& operator=(SessionKeys&&) = default;
};

// One end's handshake state. Both roles walk Start -> Init -> InitCiphertext -> Reply -> Done.
enum class Phase : uint8_t { Start, Init, InitCiphertext, Reply, Done };
struct Handshake {
    Secret chain;          // ck0, then ck1, then ck2
    Secret handshakeKey;   // k1 while the INIT is being sealed/opened, then k2
    Key transcript{};      // h
    Key serverStatic{};    // S, the server's static public key
    Key clientEphemeral{}; // E
    Key serverEphemeral{}; // F
    Phase phase = Phase::Start;
};

// Primitive helpers, exposed so the test and later callers use the same implementation as the schedule.
inline Key hash(const uint8_t* data, size_t size) {
    Key out{};
    crypto_blake2b(out.data(), out.size(), data, size);
    return out;
}
inline Key prf(const uint8_t key[KeySize], const uint8_t* data, size_t size) {
    Key out{};
    crypto_blake2b_keyed(out.data(), out.size(), key, KeySize, data, size);
    return out;
}
inline Key hashParts(std::initializer_list<std::pair<const uint8_t*, size_t>> parts) {
    Key out{};
    crypto_blake2b_ctx ctx;
    crypto_blake2b_init(&ctx, out.size());
    for (const auto& part : parts)
        if (part.second) crypto_blake2b_update(&ctx, part.first, part.second);
    crypto_blake2b_final(&ctx, out.data());
    return out;
}
inline Key publicKey(const Key& secret) {
    Key out{};
    crypto_x25519_public_key(out.data(), secret.data());
    return out;
}
// False for a shared secret of 32 zero bytes; the output is wiped in that case. An all-zero public key is a
// low-order point and is refused by the same rule.
inline bool sharedSecret(Key& out, const Key& secret, const Key& publicKey) {
    crypto_x25519(out.data(), secret.data(), publicKey.data());
#ifndef MUTANT_HS_ZERO_SHARED
    Key zero{};
    if (crypto_verify32(out.data(), zero.data()) == 0) {
        crypto_wipe(out.data(), out.size());
        return false;
    }
#endif
    return true;
}

namespace detail {
inline bool same(const Key& a, const Key& b) { return crypto_verify32(a.data(), b.data()) == 0; }
inline uint64_t readLE(const uint8_t* p, unsigned n) {
    uint64_t v = 0;
    for (unsigned i = 0; i < n; ++i) v |= uint64_t(p[i]) << (8 * i);
    return v;
}
// The design's header for the step: DSR1, version 4, this kind, zero flags, zero handshake counter. The index is
// the caller's business.
inline bool validHeader(const uint8_t* h, seal::Kind kind) {
#ifndef MUTANT_HS_HEADER
    return h && readLE(h, 4) == seal::Magic && readLE(h + 4, 2) == seal::Version
        && h[6] == uint8_t(kind) && h[7] == 0 && readLE(h + 12, 8) == 0;
#else
    (void)kind;
    return h != nullptr;
#endif
}
// Mix the ephemeral public key and header into h, then derive the next chain key and handshake key from the DH.
// `dhPeer` is the point the DH multiplies (S for the client's INIT, E for the server's INIT, F and E for REPLY);
// `ephemeral` is the public key that went on the wire and is part of the transcript.
inline Error advance(Handshake& hs, const Key& secret, const Key& dhPeer, const Key& ephemeral,
                     const uint8_t header[HeaderSize], Phase phase) {
    Key shared{};
    if (!sharedSecret(shared, secret, dhPeer)) return Error::ZeroShared;
#ifndef MUTANT_HS_NO_HEADER
    hs.transcript = hashParts({{hs.transcript.data(), HashSize}, {header, HeaderSize}, {ephemeral.data(), KeySize}});
#else
    hs.transcript = hashParts({{hs.transcript.data(), HashSize}, {ephemeral.data(), KeySize}});
#endif
    Secret prk(prf(hs.chain.bytes, shared.data(), shared.size()));
    const uint8_t one = 1;
    hs.chain = Secret(prf(prk.bytes, &one, 1));
    uint8_t label[KeySize + 1];
    std::memcpy(label, hs.chain.bytes, KeySize);
    label[KeySize] = 2;
    hs.handshakeKey = Secret(prf(prk.bytes, label, sizeof label));
    crypto_wipe(label, sizeof label);
    crypto_wipe(shared.data(), shared.size());
    hs.phase = phase;
    return Error::None;
}
}  // namespace detail

// ck0 = H(protocol name), h = H(ck0 || S). An all-zero static public key is refused.
inline Error begin(Handshake& hs, const Key& serverStaticPublic) {
    Key zero{};
    if (detail::same(serverStaticPublic, zero)) return Error::ZeroPoint;
    hs.chain = Secret(hash(reinterpret_cast<const uint8_t*>(ProtocolName), sizeof ProtocolName - 1));
    hs.handshakeKey = Secret();
    hs.transcript = hashParts({{hs.chain.bytes, HashSize}, {serverStaticPublic.data(), KeySize}});
    hs.serverStatic = serverStaticPublic;
    hs.clientEphemeral = Key{};
    hs.serverEphemeral = Key{};
    hs.phase = Phase::Start;
    return Error::None;
}

// The client's INIT: E = X25519 public(e), then the schedule above. Fails without touching the state when the
// header is not an INIT header or the step is out of order.
inline Error initiatorInit(Handshake& hs, const Key& ephemeralSecret, const uint8_t header[HeaderSize], Key& ephemeralPublic) {
#ifndef MUTANT_HS_PHASE
    if (hs.phase != Phase::Start) return Error::Phase;
#endif
    if (!detail::validHeader(header, seal::Kind::Init)) return Error::Header;
    const Key e = publicKey(ephemeralSecret);
    hs.clientEphemeral = e;
    ephemeralPublic = e;
    return detail::advance(hs, ephemeralSecret, hs.serverStatic, e, header, Phase::Init);
}

// The server's INIT: checks that `staticSecret` is the key `begin` was given, then derives from DH(s, E).
inline Error responderInit(Handshake& hs, const Key& staticSecret, const Key& ephemeralPublic, const uint8_t header[HeaderSize]) {
#ifndef MUTANT_HS_PHASE
    if (hs.phase != Phase::Start) return Error::Phase;
#endif
    if (!detail::validHeader(header, seal::Kind::Init)) return Error::Header;
    if (!detail::same(publicKey(staticSecret), hs.serverStatic)) return Error::Key;
    hs.clientEphemeral = ephemeralPublic;
    return detail::advance(hs, staticSecret, ephemeralPublic, ephemeralPublic, header, Phase::Init);
}

// h = H(h || c1). c1 is the whole AEAD output, including its tag (144 bytes for the 128-byte P1).
inline Error mixInitCiphertext(Handshake& hs, const uint8_t* c1, size_t size) {
#ifndef MUTANT_HS_PHASE
    if (hs.phase != Phase::Init) return Error::Phase;
#endif
    if (!c1) return Error::Size;
#ifndef MUTANT_HS_SIZE
    if (size != InitCipherSize) return Error::Size;
#endif
#ifndef MUTANT_HS_NO_CIPHERTEXT
    hs.transcript = hashParts({{hs.transcript.data(), HashSize}, {c1, size}});
#endif
    hs.phase = Phase::InitCiphertext;
    return Error::None;
}

// The client's REPLY: DH(e, F) and the REPLY header/F mixed into h.
inline Error initiatorReply(Handshake& hs, const Key& ephemeralSecret, const Key& serverEphemeralPublic, const uint8_t header[HeaderSize]) {
#ifndef MUTANT_HS_PHASE
    if (hs.phase != Phase::InitCiphertext) return Error::Phase;
#endif
    if (!detail::validHeader(header, seal::Kind::Reply)) return Error::Header;
    if (!detail::same(publicKey(ephemeralSecret), hs.clientEphemeral)) return Error::Key;
    hs.serverEphemeral = serverEphemeralPublic;
    return detail::advance(hs, ephemeralSecret, serverEphemeralPublic, serverEphemeralPublic, header, Phase::Reply);
}

// The server's REPLY: F = X25519 public(f), DH(f, E) and the REPLY header/F mixed into h.
inline Error responderReply(Handshake& hs, const Key& ephemeralSecret, const Key& clientEphemeralPublic, const uint8_t header[HeaderSize], Key& serverEphemeralPublic) {
#ifndef MUTANT_HS_PHASE
    if (hs.phase != Phase::InitCiphertext) return Error::Phase;
#endif
    if (!detail::validHeader(header, seal::Kind::Reply)) return Error::Header;
    if (!detail::same(clientEphemeralPublic, hs.clientEphemeral)) return Error::Key;
    const Key f = publicKey(ephemeralSecret);
    hs.serverEphemeral = f;
    serverEphemeralPublic = f;
    return detail::advance(hs, ephemeralSecret, clientEphemeralPublic, f, header, Phase::Reply);
}

// h = H(h || c2). c2 is the whole AEAD output, including its tag (40 bytes for the 24-byte P2).
inline Error mixReplyCiphertext(Handshake& hs, const uint8_t* c2, size_t size) {
#ifndef MUTANT_HS_PHASE
    if (hs.phase != Phase::Reply) return Error::Phase;
#endif
    if (!c2) return Error::Size;
#ifndef MUTANT_HS_SIZE
    if (size != ReplyCipherSize) return Error::Size;
#endif
#ifndef MUTANT_HS_NO_CIPHERTEXT
    hs.transcript = hashParts({{hs.transcript.data(), HashSize}, {c2, size}});
#endif
    hs.phase = Phase::Done;
    return Error::None;
}

// c2s = PRF(ck2, "c2s" || h), s2c = PRF(ck2, "s2c" || h), after the REPLY ciphertext has been mixed in.
inline Error sessionKeys(const Handshake& hs, SessionKeys& out) {
#ifndef MUTANT_HS_PHASE
    if (hs.phase != Phase::Done) return Error::Phase;
#endif
    uint8_t label[3 + HashSize];
    std::memcpy(label, "c2s", 3);
    std::memcpy(label + 3, hs.transcript.data(), HashSize);
    Key c2s = prf(hs.chain.bytes, label, sizeof label);
    std::memcpy(label, "s2c", 3);
    Key s2c = prf(hs.chain.bytes, label, sizeof label);
    crypto_wipe(label, sizeof label);
#ifndef MUTANT_HS_KEYS_SWAPPED
    out.c2s = Secret(std::move(c2s));
    out.s2c = Secret(std::move(s2c));
#else
    out.c2s = Secret(std::move(s2c));
    out.s2c = Secret(std::move(c2s));
#endif
    return Error::None;
}
}  // namespace ds::keyschedule
