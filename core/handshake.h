#pragma once
// The NK handshake's fixed plaintexts (P1 and P2) and its authenticated XChaCha20-Poly1305 seal/open
// (docs/design/transport-security.md on the design/st-transport branch, "Handshake", "Sealed datagrams" and
// Appendix A). Game-free and header-only, built on the vendored Monocypher 4.0.3 and the key schedule in
// keyschedule.h.
//
// This file is the AEAD half of stage 1. It fixes the two handshake plaintexts byte for byte, derives the AEAD
// nonce and associated data the design specifies, and seals/opens the INIT and REPLY ciphertexts against a
// keyschedule::Handshake. A packet is authenticated (tag checked) before any field of P1 or P2 is read: the tag
// runs over the transcript `h` as associated data, and a failed open leaves the handshake state untouched and wipes
// the caller's output, so no stale or partial plaintext can be interpreted. Secrets (the token inside P1 and a
// failed open's output buffer) are wiped. It deliberately contains no policy: no clock window, token policy,
// build/protocol pinning, session limits, trust model or key distribution. The role field is checked to be one of
// the four defined values, but whether that role may connect is policy. Those checks read the decoded P1/P2 and
// belong to the server and mod stages.
//
// P1 (128 bytes) is the INIT plaintext: u64 time (Unix milliseconds, the client's estimate of the server's clock),
// u64 player id, token[32], u32 game build, u8[16] mod build, u16 lowest protocol, u16 highest protocol, u8 role
// (1 mod, 2 launcher voice, 3 server link, 4 HTTP client), zero padding to 128. P2 (24 bytes) is the REPLY
// plaintext: u32 server index, u64 server time, u32 session lifetime in seconds, u32 feature bits, u16 chosen
// protocol, 2 zero bytes. All integers are little endian.
//
// AEAD(k, n, ad, p) is XChaCha20-Poly1305 with the 24-byte nonce n = the u64 counter little endian followed by 16
// zero bytes. The handshake uses counter 0 and ad = h; a DATA datagram uses its header counter 20-byte ad.
#include "keyschedule.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>

namespace ds::handshake {
using keyschedule::HashSize;
using keyschedule::KeySize;
using keyschedule::Key;

constexpr size_t NonceSize = 24, TagSize = 16;
constexpr size_t P1Size = 128, P2Size = 24;
constexpr size_t InitCipherSize = P1Size + TagSize;    // 144
constexpr size_t ReplyCipherSize = P2Size + TagSize;   // 40
constexpr size_t HeaderSize = seal::HeaderSize;        // the DATA datagram's associated data
constexpr size_t MaxInner = seal::MaxInner;
static_assert(InitCipherSize == keyschedule::InitCipherSize, "P1 must be the key schedule's INIT plaintext");
static_assert(ReplyCipherSize == keyschedule::ReplyCipherSize, "P2 must be the key schedule's REPLY plaintext");

enum class Role : uint8_t { Mod = 1, LauncherVoice = 2, ServerLink = 3, HttpClient = 4 };
constexpr bool validRole(uint8_t role) { return role >= uint8_t(Role::Mod) && role <= uint8_t(Role::HttpClient); }

struct P1 {
    uint64_t time = 0;
    uint64_t playerId = 0;
    std::array<uint8_t, 32> token{};
    uint32_t gameBuild = 0;
    std::array<uint8_t, 16> modBuild{};
    uint16_t protoLow = 0;
    uint16_t protoHigh = 0;
    Role role = Role::Mod;
};

struct P2 {
    uint32_t serverIndex = 0;
    uint64_t serverTime = 0;
    uint32_t lifetime = 0;
    uint32_t features = 0;
    uint16_t protocol = 0;
};

enum class Error : uint8_t {
    None,
    Phase,      // a step was called out of order
    Size,       // a ciphertext or plaintext of the wrong length
    Auth,       // the tag did not verify
    Plaintext,  // authenticated, but P1 or P2 is not a valid encoding
};

namespace detail {
inline void put(uint8_t* p, uint64_t v, unsigned n) { for (unsigned i = 0; i < n; ++i) p[i] = uint8_t(v >> (8 * i)); }
inline uint64_t get(const uint8_t* p, unsigned n) {
    uint64_t v = 0;
    for (unsigned i = 0; i < n; ++i) v |= uint64_t(p[i]) << (8 * i);
    return v;
}
inline bool zero(const uint8_t* p, size_t n) {
    uint8_t any = 0;
    for (size_t i = 0; i < n; ++i) any |= p[i];
    return any == 0;
}
}  // namespace detail

// P1 and P2 are fixed-size and fully determined: the encoder zeroes the padding, so two callers with the same
// fields produce the same bytes. An invalid role cannot be encoded.
inline void encodeP1(const P1& p, uint8_t out[P1Size]) {
    if (!validRole(uint8_t(p.role))) throw std::invalid_argument("handshake: role");
    std::memset(out, 0, P1Size);
    detail::put(out, p.time, 8);
    detail::put(out + 8, p.playerId, 8);
    std::memcpy(out + 16, p.token.data(), p.token.size());
    detail::put(out + 48, p.gameBuild, 4);
    std::memcpy(out + 52, p.modBuild.data(), p.modBuild.size());
    detail::put(out + 68, p.protoLow, 2);
    detail::put(out + 70, p.protoHigh, 2);
    out[72] = uint8_t(p.role);
}
inline void encodeP2(const P2& p, uint8_t out[P2Size]) {
    std::memset(out, 0, P2Size);
    detail::put(out, p.serverIndex, 4);
    detail::put(out + 4, p.serverTime, 8);
    detail::put(out + 12, p.lifetime, 4);
    detail::put(out + 16, p.features, 4);
    detail::put(out + 20, p.protocol, 2);
}

// Decoders are all-or-nothing: `out` is written only when the whole fixed-size encoding is valid. A wrong length,
// a nonzero padding byte or an unknown role is refused. `size` must be exactly 128 (P1) or 24 (P2), so a caller
// cannot read a prefix or a prefix plus trailing bytes. Protocol ordering, build and token values are not policy
// here and are left to the caller.
inline Error decodeP1(const uint8_t* in, size_t size, P1& out) {
    if (!in) return Error::Size;
    if (size != P1Size) {
#ifdef MUTANT_HS_P1_SIZE
        if (size < P1Size) return Error::Size;   // keep the read in bounds even in the mutant
#else
        return Error::Size;
#endif
    }
#ifndef MUTANT_HS_P1_PADDING
    if (!detail::zero(in + 73, P1Size - 73)) return Error::Plaintext;
#endif
#ifndef MUTANT_HS_P1_ROLE
    if (!validRole(in[72])) return Error::Plaintext;
#endif
    P1 parsed;
    parsed.time = detail::get(in, 8);
    parsed.playerId = detail::get(in + 8, 8);
    std::memcpy(parsed.token.data(), in + 16, parsed.token.size());
    parsed.gameBuild = uint32_t(detail::get(in + 48, 4));
    std::memcpy(parsed.modBuild.data(), in + 52, parsed.modBuild.size());
    parsed.protoLow = uint16_t(detail::get(in + 68, 2));
    parsed.protoHigh = uint16_t(detail::get(in + 70, 2));
    parsed.role = Role(in[72]);
    out = parsed;
    return Error::None;
}
inline Error decodeP2(const uint8_t* in, size_t size, P2& out) {
    if (!in) return Error::Size;
    if (size != P2Size) {
#ifdef MUTANT_HS_P2_SIZE
        if (size < P2Size) return Error::Size;
#else
        return Error::Size;
#endif
    }
#ifndef MUTANT_HS_P2_PADDING
    if (!detail::zero(in + 22, P2Size - 22)) return Error::Plaintext;
#endif
    P2 parsed;
    parsed.serverIndex = uint32_t(detail::get(in, 4));
    parsed.serverTime = detail::get(in + 4, 8);
    parsed.lifetime = uint32_t(detail::get(in + 12, 4));
    parsed.features = uint32_t(detail::get(in + 16, 4));
    parsed.protocol = uint16_t(detail::get(in + 20, 2));
    out = parsed;
    return Error::None;
}

// The AEAD nonce: the 64-bit counter little endian, then 16 zero bytes. Counter 0 is the handshake's.
inline void nonceFor(uint64_t counter, uint8_t out[NonceSize]) {
    std::memset(out, 0, NonceSize);
#ifndef MUTANT_HS_NONCE_COUNTER
    detail::put(out, counter, 8);
#else
    (void)counter;
#endif
}

// Seal `size` plaintext bytes into `out` (size + 16 bytes: ciphertext then tag). `aad` is the associated data.
inline void seal(uint8_t* out, const uint8_t key[KeySize], uint64_t counter, const uint8_t* aad, size_t aadSize,
                 const uint8_t* plain, size_t size) {
    if (!out || (size && !plain)) throw std::invalid_argument("handshake: seal buffer");
    uint8_t nonce[NonceSize];
    nonceFor(counter, nonce);
#ifdef MUTANT_HS_AAD_NONE
    crypto_aead_lock(out, out + size, key, nonce, nullptr, 0, plain, size);
#else
    crypto_aead_lock(out, out + size, key, nonce, aad, aadSize, plain, size);
#endif
    crypto_wipe(nonce, sizeof nonce);
}

// Open `size` ciphertext bytes (the 16-byte tag follows them) into `out`. Returns false when the tag does not
// verify, and then wipes `out` so no stale or partial plaintext can be interpreted. `out` must have room for
// `size` bytes. Authentication is over `aad`.
inline bool open(uint8_t* out, const uint8_t key[KeySize], uint64_t counter, const uint8_t* aad, size_t aadSize,
                 const uint8_t* sealed, size_t size) {
    if (!sealed) {
        if (size && out) crypto_wipe(out, size);
        return false;
    }
    if (size && !out) return false;
    uint8_t nonce[NonceSize];
    nonceFor(counter, nonce);
    int mismatch;
#ifdef MUTANT_HS_AAD_NONE
#ifdef MUTANT_HS_AUTH_SKIP
    (void)crypto_aead_unlock(out, sealed + size, key, nonce, nullptr, 0, sealed, size);
    mismatch = 0;
#else
    mismatch = crypto_aead_unlock(out, sealed + size, key, nonce, nullptr, 0, sealed, size);
#endif
#else
#ifdef MUTANT_HS_AUTH_SKIP
    (void)crypto_aead_unlock(out, sealed + size, key, nonce, aad, aadSize, sealed, size);
    mismatch = 0;
#else
    mismatch = crypto_aead_unlock(out, sealed + size, key, nonce, aad, aadSize, sealed, size);
#endif
#endif
    crypto_wipe(nonce, sizeof nonce);
    if (mismatch) {
#ifndef MUTANT_HS_NO_WIPE_ON_FAIL
        if (size) crypto_wipe(out, size);
#endif
        return false;
    }
    return true;
}

// Wipe a decoded P1, whose token is the client's pass (relay token or group key). P2 holds no secret but is
// wiped the same way for uniformity.
inline void wipe(P1& p) {
#ifndef MUTANT_HS_NO_P1_WIPE
    crypto_wipe(&p, sizeof p);
#else
    (void)p;
#endif
}
inline void wipe(P2& p) { crypto_wipe(&p, sizeof p); }

// The INIT plaintext, sealed by the client with k1 and ad = h, then mixed into the transcript. It must run in the
// Init phase. `out` receives 144 bytes (c1 || tag). The temporary plaintext (it holds the token) is wiped.
inline Error sealInit(keyschedule::Handshake& hs, const P1& p1, uint8_t out[InitCipherSize]) {
    if (hs.phase != keyschedule::Phase::Init) return Error::Phase;
    uint8_t plain[P1Size];
    encodeP1(p1, plain);
    seal(out, hs.handshakeKey.bytes, 0, hs.transcript.data(), HashSize,
         plain, P1Size);
    crypto_wipe(plain, sizeof plain);
    return keyschedule::mixInitCiphertext(hs, out, InitCipherSize) == keyschedule::Error::None ? Error::None
                                                                                               : Error::Phase;
}

// Open a client's INIT ciphertext (144 bytes) in the Init phase. The tag is checked before P1 is decoded, and a
// refusal (bad size, bad tag or invalid P1) changes neither the handshake nor `out`. On success the transcript
// advances.
inline Error openInit(keyschedule::Handshake& hs, const uint8_t* c1, size_t size, P1& out) {
    if (hs.phase != keyschedule::Phase::Init) return Error::Phase;
    if (!c1) return Error::Size;
    if (size != InitCipherSize) {
#ifdef MUTANT_HS_CIPHER_SIZE
        if (size < InitCipherSize) return Error::Size;   // keep the read in bounds even in the mutant
#else
        return Error::Size;
#endif
    }
    uint8_t plain[P1Size] = {};
    const bool ok = open(plain, hs.handshakeKey.bytes, 0, hs.transcript.data(),
                         HashSize, c1, P1Size);
    if (!ok) {
        crypto_wipe(plain, sizeof plain);
#ifdef MUTANT_HS_OPEN_ADVANCE_ON_FAIL
        keyschedule::mixInitCiphertext(hs, c1, InitCipherSize);
#endif
        return Error::Auth;
    }
    P1 parsed{};
    const Error decoded = decodeP1(plain, P1Size, parsed);
    crypto_wipe(plain, sizeof plain);
    if (decoded != Error::None) {
        wipe(parsed);
        return Error::Plaintext;
    }
    if (keyschedule::mixInitCiphertext(hs, c1, InitCipherSize) != keyschedule::Error::None) return Error::Phase;
    out = parsed;
    return Error::None;
}

// The REPLY plaintext, sealed by the server with k2 and ad = h, then mixed into the transcript. Reply phase.
inline Error sealReply(keyschedule::Handshake& hs, const P2& p2, uint8_t out[ReplyCipherSize]) {
    if (hs.phase != keyschedule::Phase::Reply) return Error::Phase;
    uint8_t plain[P2Size];
    encodeP2(p2, plain);
    seal(out, hs.handshakeKey.bytes, 0, hs.transcript.data(), HashSize,
         plain, P2Size);
    crypto_wipe(plain, sizeof plain);
    return keyschedule::mixReplyCiphertext(hs, out, ReplyCipherSize) == keyschedule::Error::None ? Error::None
                                                                                                : Error::Phase;
}

// Open the server's REPLY ciphertext (40 bytes) in the Reply phase; same order and refusal behaviour as openInit.
inline Error openReply(keyschedule::Handshake& hs, const uint8_t* c2, size_t size, P2& out) {
    if (hs.phase != keyschedule::Phase::Reply) return Error::Phase;
    if (!c2) return Error::Size;
    if (size != ReplyCipherSize) {
#ifdef MUTANT_HS_CIPHER_SIZE
        if (size < ReplyCipherSize) return Error::Size;
#else
        return Error::Size;
#endif
    }
    uint8_t plain[P2Size] = {};
    const bool ok = open(plain, hs.handshakeKey.bytes, 0, hs.transcript.data(),
                         HashSize, c2, P2Size);
    if (!ok) {
        crypto_wipe(plain, sizeof plain);
#ifdef MUTANT_HS_OPEN_ADVANCE_ON_FAIL
        keyschedule::mixReplyCiphertext(hs, c2, ReplyCipherSize);
#endif
        return Error::Auth;
    }
    P2 parsed{};
    const Error decoded = decodeP2(plain, P2Size, parsed);
    crypto_wipe(plain, sizeof plain);
    if (decoded != Error::None) {
        wipe(parsed);
        return Error::Plaintext;
    }
    if (keyschedule::mixReplyCiphertext(hs, c2, ReplyCipherSize) != keyschedule::Error::None) return Error::Phase;
    out = parsed;
    return Error::None;
}
}  // namespace ds::handshake
