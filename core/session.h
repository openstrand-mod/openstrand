#pragma once
// The authenticated DATA datagram of the transport-security design (docs/design/transport-security.md on the
// design/st-transport branch, "Sealed datagrams" and "Counters and the replay window"). Game-free and header-only,
// built on the vendored Monocypher 4.0.3 through the NK handshake's AEAD (handshake.h), its session keys
// (keyschedule.h) and the version 4 envelope's framing and replay window (seal.h).
//
// This file is the DATA half of stage 1: one direction, one session, one counter at a time. The key is the
// direction's session key (c2s from client to server, s2c from server to client), the nonce is the header counter,
// the associated data is the whole 20-byte header, the index names the receiver's session, and the receiver
// authenticates before it moves the replay window. It deliberately contains no policy: no clock, trust model,
// session limits, roaming, rekeying or send path. A caller that keeps a session also owns when to send, retry, end
// or rekey it.
//
// Wire: the seal.h DATA frame, a 20-byte header (magic, version 4, kind DATA, zero flags, the receiver's index and
// the counter), then 1..1200 inner bytes and the 16-byte tag. The largest datagram is 1236 bytes. Counters are
// 1..2^63-1: 0 and 2^63 and above are refused, and a sender that has used 2^63-1 ends the session and handshakes
// again rather than reuse a nonce. A counter is recorded when its datagram is sealed, so a second seal never reuses
// it, and sealing the same counter again is refused.
//
// Receive order is fixed: (1) parse and the cheap session and counter checks, (2) the AEAD tag, (3) only then mark
// the counter in the replay window. A forged datagram with a large counter therefore cannot move the window and
// lock the sender out. A frame naming another session index is refused before the tag check, as the design's
// session lookup does.
#include "handshake.h"
#include "keyschedule.h"
#include "seal.h"
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace ds::session {
constexpr size_t HeaderSize = seal::HeaderSize;
constexpr size_t TagBytes = seal::TagBytes;
constexpr size_t MaxInner = seal::MaxInner;
constexpr size_t MaxDatagram = seal::MaxDatagram;

// Which end of the handshake a Session is. The client seals c2s and opens s2c; the server seals s2c and opens c2s.
enum class Side : uint8_t { Client = 0, Server = 1 };

enum class Error : uint8_t {
    None,
    Phase,      // the session was not established, or the handshake was not Done
    Length,     // a frame of the wrong length, or an output buffer too small
    Oversize,   // an inner datagram over 1200 bytes or a frame over 1236
    Kind,       // a well-formed frame that is not DATA
    Malformed,  // bad magic, version, kind or flags
    Index,      // the frame names another session's index
    Counter,    // a counter that may not be used, was reused, or is exhausted
    Replay,     // a counter outside the replay window or already seen
    Auth,       // the tag did not verify
};

// One end's DATA state: its session keys, which side it is, the index it expects in datagrams addressed to it, the
// index it puts in datagrams it sends, the last counter it sealed and its receive window. Move-only; the keys
// wipe on destruction and when moved from. A default-constructed session is not ready: establish() it, or use the
// constructor with real keys and indexes.
struct Session {
    keyschedule::SessionKeys keys;
    Side side = Side::Client;
    uint32_t localIndex = 0;   // the receiver's index: what a datagram addressed to this side must carry
    uint32_t remoteIndex = 0;  // the peer's index: what this side puts in a datagram it sends
    uint64_t sent = 0;         // the highest counter this side has sealed (0 = none)
    seal::ReplayWindow replay;
    bool ready = false;

    Session() = default;
    Session(keyschedule::SessionKeys keys_, Side side_, uint32_t localIndex_, uint32_t remoteIndex_)
        : keys(std::move(keys_)), side(side_), localIndex(localIndex_), remoteIndex(remoteIndex_), ready(true) {}
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    // A moved-from session is not ready: its keys have been wiped, so it cannot seal or open by accident.
    Session(Session&& other) noexcept
        : keys(std::move(other.keys)), side(other.side), localIndex(other.localIndex),
          remoteIndex(other.remoteIndex), sent(other.sent), replay(other.replay), ready(other.ready) {
        other.ready = false;
    }
    Session& operator=(Session&& other) noexcept {
        if (this != &other) {
            keys = std::move(other.keys);
            side = other.side;
            localIndex = other.localIndex;
            remoteIndex = other.remoteIndex;
            sent = other.sent;
            replay = other.replay;
            ready = other.ready;
            other.ready = false;
        }
        return *this;
    }
};

// Finish a handshake into one side's DATA session. The client passes (Side::Client, ci, si); the server passes
// (Side::Server, si, ci), where ci is the INIT header index and si is P2's server index. Both ends derive the same
// c2s and s2c keys. Refuses a handshake that is not Done.
inline Error establish(const keyschedule::Handshake& hs, Side side, uint32_t localIndex, uint32_t remoteIndex,
                       Session& out) {
    keyschedule::SessionKeys keys;
    if (keyschedule::sessionKeys(hs, keys) != keyschedule::Error::None) return Error::Phase;
    out = Session(std::move(keys), side, localIndex, remoteIndex);
    return Error::None;
}

namespace detail {
inline void put(uint8_t* p, uint64_t v, unsigned n) {
    for (unsigned i = 0; i < n; ++i) p[i] = uint8_t(v >> (8 * i));
}
inline void writeDataHeader(uint8_t* p, uint32_t index, uint64_t counter) {
    put(p, seal::Magic, 4);
    put(p + 4, seal::Version, 2);
    p[6] = uint8_t(seal::Kind::Data);
    p[7] = 0;
    put(p + 8, index, 4);
    put(p + 12, counter, 8);
}
// One key per direction: the client seals with c2s and receives with s2c, the server the reverse. A datagram sealed
// by one side therefore never opens at that same side.
inline const uint8_t* sendingKey(const keyschedule::SessionKeys& k, Side side) {
#ifdef MUTANT_SEALED_DIRECTION
    (void)side;
    return k.c2s.bytes;   // one key for both directions, so a reflected datagram opens
#else
    return side == Side::Client ? k.c2s.bytes : k.s2c.bytes;
#endif
}
inline const uint8_t* receivingKey(const keyschedule::SessionKeys& k, Side side) {
#ifdef MUTANT_SEALED_DIRECTION
    (void)side;
    return k.c2s.bytes;
#else
    return side == Side::Client ? k.s2c.bytes : k.c2s.bytes;
#endif
}
inline bool authenticateOpen(uint8_t* inner, const uint8_t* key, const seal::Frame& f, const uint8_t* datagram) {
#ifdef MUTANT_SEALED_AAD_NONE
    return handshake::open(inner, key, f.header.counter, nullptr, 0, f.payload, f.payloadSize);
#else
    return handshake::open(inner, key, f.header.counter, datagram, HeaderSize, f.payload, f.payloadSize);
#endif
}
}  // namespace detail

// Seal one DATA datagram with an explicit counter into `out` (header, ciphertext, tag; 37..1236 bytes). The counter
// must be 1..2^63-1 and greater than the last one this session sealed; it is recorded here, so a reused counter is
// refused even if the caller retries. `inner` is the whole inner datagram (1..1200 bytes).
inline Error sealAt(Session& s, uint64_t counter, const uint8_t* inner, size_t innerSize, seal::Buffer& out) {
    out.clear();
#ifndef MUTANT_SEALED_READY
    if (!s.ready) return Error::Phase;
#endif
    if (innerSize > MaxInner) {
#ifndef MUTANT_SEALED_LENGTH
        return Error::Oversize;
#endif
    }
    if (innerSize == 0) {
#ifndef MUTANT_SEALED_LENGTH
        return Error::Length;
#endif
    }
    if (innerSize && !inner) return Error::Length;
    if (counter == 0 || counter >= seal::CounterLimit) {
#ifndef MUTANT_SEALED_COUNTER
        return Error::Counter;
#endif
    }
#ifndef MUTANT_SEALED_NONCE_REUSE
    if (counter <= s.sent) return Error::Counter;
    s.sent = counter;
#endif
    out.resize(HeaderSize + innerSize + TagBytes);
    detail::writeDataHeader(out.data(), s.remoteIndex, counter);
#ifdef MUTANT_SEALED_AAD_NONE
    handshake::seal(out.data() + HeaderSize, detail::sendingKey(s.keys, s.side), counter,
                    nullptr, 0, inner, innerSize);
#else
    handshake::seal(out.data() + HeaderSize, detail::sendingKey(s.keys, s.side), counter,
                    out.data(), HeaderSize, inner, innerSize);
#endif
    return Error::None;
}

// Seal the next DATA datagram: the counter after the last one this session sealed. A session that reaches the
// largest counter refuses to seal again; it ends and handshakes anew (the caller's policy).
inline Error seal(Session& s, const uint8_t* inner, size_t innerSize, seal::Buffer& out) {
    return sealAt(s, s.sent + 1, inner, innerSize, out);
}

// Open one DATA datagram for this session into `inner` (capacity bytes). On Error::None `innerSize` is the inner
// length; on Auth the output is wiped by handshake::open; on every refusal the replay window is unchanged.
inline Error open(Session& s, const uint8_t* datagram, size_t size, uint8_t* inner, size_t capacity,
                  size_t& innerSize) {
    innerSize = 0;
#ifndef MUTANT_SEALED_READY
    if (!s.ready) return Error::Phase;
#endif
    if (!datagram) return Error::Length;
    seal::Frame f;
    switch (seal::parse(datagram, size, f)) {
    case seal::Error::None: break;
    case seal::Error::Length: return Error::Length;
    case seal::Error::Oversize: return Error::Oversize;
    case seal::Error::Counter: return Error::Counter;
    default: return Error::Malformed;
    }
#ifndef MUTANT_SEALED_KIND
    if (f.header.kind != seal::Kind::Data) return Error::Kind;
#endif
#ifndef MUTANT_SEALED_LENGTH
    if (f.payloadSize == 0 || f.payloadSize > MaxInner) return Error::Length;
    if (size != HeaderSize + f.payloadSize + TagBytes) return Error::Length;
#endif
#ifndef MUTANT_SEALED_INDEX
    if (f.header.index != s.localIndex) return Error::Index;
#endif
    if (f.payloadSize > capacity) return Error::Length;
#ifndef MUTANT_SEALED_LENGTH
    if (f.payloadSize && !inner) return Error::Length;
#endif
    const uint8_t* key = detail::receivingKey(s.keys, s.side);
#ifdef MUTANT_SEALED_REPLAY_NONE
    if (!detail::authenticateOpen(inner, key, f, datagram)) return Error::Auth;
#elif defined(MUTANT_SEALED_REPLAY_MARK_FIRST)
    s.replay.mark(f.header.counter);
    if (!detail::authenticateOpen(inner, key, f, datagram)) return Error::Auth;
#else
    if (!s.replay.accept(f.header.counter, [&] { return detail::authenticateOpen(inner, key, f, datagram); }))
        return s.replay.check(f.header.counter) == seal::Freshness::Fresh ? Error::Auth : Error::Replay;
#endif
    innerSize = f.payloadSize;
    return Error::None;
}

// The vector form of open(): no capacity at the call site. On refusal `inner` is empty.
inline Error open(Session& s, const uint8_t* datagram, size_t size, seal::Buffer& inner) {
    inner.assign(MaxInner, 0);
    size_t innerSize = 0;
    const Error e = open(s, datagram, size, inner.data(), inner.size(), innerSize);
    if (e == Error::None) inner.resize(innerSize);
    else inner.clear();
    return e;
}

static_assert(HeaderSize == 20 && TagBytes == 16, "the version 4 DATA header and the AEAD tag");
static_assert(MaxDatagram == HeaderSize + MaxInner + TagBytes, "the 1236-byte DATA maximum");
}  // namespace ds::session
