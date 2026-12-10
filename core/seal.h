#pragma once
// Sealed envelope framing and replay-window bookkeeping for the transport-security design
// (docs/design/transport-security.md on the design/st-transport branch, "Sealed datagrams" and "Counters and the replay window"). Game-free and
// header-only, for the server, the mod and the test tools.
//
// This file frames, bounds and replays. It does not encrypt, authenticate, derive keys, distribute keys, pin a server
// or choose a trust model: the caller supplies the sealed body and its 16-byte tag, and decides whether the layer
// encrypts or only authenticates. Those are owner decisions; the wire header below is the same either way.
//
// The header is the relay's 8-byte header (relay.h) with version 4; the receiver's session index and a counter follow:
//
//   0  4  magic "DSR1" | 4  2  version (4) | 6  1  kind | 7  1  flags (0)
//   8  4  index: the receiver's session index (in INIT, the client's own index)
//  12  8  counter, little endian; 0 in the handshake messages, 1..2^63-1 in DATA
//  20  n  sealed body
//  20+n 16 tag
//
// Kind 1 INIT (196 bytes), 2 REPLY (92), 3 DATA (36..1236), 4 REFUSE (24 or 32, unauthenticated, no tag). Integers
// are little endian and reserved bytes are zero. A DATA body is the whole inner datagram, at most 1200 bytes; the
// sealed datagram is at most 1236 bytes, which fits a 1280-byte IPv4 path.
//
// Replay order is fixed: (1) the cheap window check, (2) the caller's authentication, (3) only then mark. accept()
// runs exactly that order, so a forged datagram with a huge counter cannot move the window and lock a sender out.
// The window is 1024 counters wide over a u64, with 0 and counters at or above 2^63 refused.
#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace ds::seal {
constexpr uint32_t Magic = 0x31525344;   // "DSR1"
constexpr uint16_t Version = 4;
constexpr size_t HeaderSize = 20, TagBytes = 16;
constexpr size_t MaxInner = 1200, MaxDatagram = HeaderSize + MaxInner + TagBytes;   // 1236
constexpr size_t InitSize = 196, ReplySize = 92, RefuseSize = 24, RefuseTimeSize = 32;
constexpr uint64_t CounterLimit = uint64_t(1) << 63;   // the first refused counter
constexpr size_t ReplayWindowBits = 1024;
enum class Kind : uint8_t { Init = 1, Reply = 2, Data = 3, Refuse = 4 };
enum class Error : uint8_t { None, Length, Oversize, Magic, Version, Kind, Flags, Counter };
enum class Freshness : uint8_t { Fresh, Zero, Limit, Old, Duplicate };
struct Header {
    Kind kind = Kind::Data;
    uint8_t flags = 0;
    uint32_t index = 0;
    uint64_t counter = 0;
};
// A parsed frame: payload and tag point into the caller's buffer. For INIT and REPLY the payload starts with the
// ephemeral public key; for REFUSE there is no tag. What the bytes mean is the handshake's business, not the frame's.
struct Frame {
    Header header;
    const uint8_t* payload = nullptr;
    size_t payloadSize = 0;
    const uint8_t* tag = nullptr;
    size_t tagSize = 0;
};
using Buffer = std::vector<uint8_t>;
namespace detail {
inline void put(Buffer& b, uint64_t v, unsigned n) { for (unsigned i = 0; i < n; ++i) b.push_back(uint8_t(v >> (8 * i))); }
inline uint64_t get(const uint8_t* p, unsigned n) { uint64_t v = 0; for (unsigned i = 0; i < n; ++i) v |= uint64_t(p[i]) << (8 * i); return v; }
inline bool knownKind(uint8_t k) { return k >= uint8_t(Kind::Init) && k <= uint8_t(Kind::Refuse); }
inline void need(bool ok, const char* what) { if (!ok) throw std::invalid_argument(what); }
}
// Encoders throw invalid_argument for a frame the wire cannot carry. `body` is the sealed body (for DATA, the inner
// datagram; for INIT and REPLY, the ephemeral key followed by the sealed plaintext), `tag` its 16-byte tag. A REFUSE
// has a body and no tag. Bounds are checked here so a caller cannot create a frame the parser must reject.
inline Buffer encode(const Header& h, const uint8_t* body, size_t bodySize, const uint8_t* tag = nullptr) {
    using namespace detail;
    need(knownKind(uint8_t(h.kind)), "seal: kind");
    need(h.flags == 0, "seal: flags");
    need(bodySize == 0 || body != nullptr, "seal: body");
    switch (h.kind) {
    case Kind::Data:
        need(h.counter != 0 && h.counter < CounterLimit, "seal: counter");
        need(bodySize >= 1 && bodySize <= MaxInner, "seal: inner size");
        need(tag != nullptr, "seal: tag");
        break;
    case Kind::Init:
        need(h.counter == 0, "seal: handshake counter");
        need(tag != nullptr && bodySize == InitSize - HeaderSize - TagBytes, "seal: INIT size");
        break;
    case Kind::Reply:
        need(h.counter == 0, "seal: handshake counter");
        need(tag != nullptr && bodySize == ReplySize - HeaderSize - TagBytes, "seal: REPLY size");
        break;
    case Kind::Refuse:
        need(h.counter == 0, "seal: handshake counter");
        need(tag == nullptr, "seal: REFUSE has no tag");
        need(bodySize == RefuseSize - HeaderSize || bodySize == RefuseTimeSize - HeaderSize, "seal: REFUSE size");
        break;
    }
    Buffer b;
    b.reserve(HeaderSize + bodySize + (tag ? TagBytes : 0));
    put(b, Magic, 4); put(b, Version, 2); b.push_back(uint8_t(h.kind)); b.push_back(h.flags);
    put(b, h.index, 4); put(b, h.counter, 8);
    b.insert(b.end(), body, body + bodySize);
    if (tag) b.insert(b.end(), tag, tag + TagBytes);
    return b;
}
// Parses a frame without reading outside [b,b+n). A malformed frame is refused whole; a changed payload or tag is
// still a well-formed frame (the tag check is the caller's). The returned spans always lie inside the input.
inline Error parse(const uint8_t* b, size_t n, Frame& f) {
    using namespace detail;
    if (!b || n < HeaderSize) return Error::Length;
#ifndef MUTANT_SEAL_MAGIC
    if (get(b, 4) != Magic) return Error::Magic;
#endif
#ifndef MUTANT_SEAL_VERSION
    if (get(b + 4, 2) != Version) return Error::Version;
#endif
    Header h;
    h.flags = b[7];
    h.index = uint32_t(get(b + 8, 4));
    h.counter = get(b + 12, 8);
    if (!knownKind(b[6])) {
#ifndef MUTANT_SEAL_KIND
        return Error::Kind;
#endif
    }
    h.kind = Kind(b[6]);
    if (h.flags) {
#ifndef MUTANT_SEAL_FLAGS
        return Error::Flags;
#endif
    }
    switch (h.kind) {
    case Kind::Data: {
        if (h.counter == 0) {
#ifndef MUTANT_SEAL_COUNTER_ZERO
            return Error::Counter;
#endif
        }
        if (h.counter >= CounterLimit) {
#ifndef MUTANT_SEAL_COUNTER_LIMIT
            return Error::Counter;
#endif
        }
        // At least one inner byte, and at most the inner limit plus the header and tag.
        if (n < HeaderSize + TagBytes + 1) {
#ifndef MUTANT_SEAL_TRUNCATE
            return Error::Length;
#endif
        }
        if (n > MaxDatagram) {
#ifndef MUTANT_SEAL_OVERSIZE
            return Error::Oversize;
#endif
        }
        const size_t body = n - HeaderSize;
        const size_t tag = body < TagBytes ? body : TagBytes;
        f.header = h;
        f.payload = b + HeaderSize;
        f.payloadSize = body - tag;
        f.tag = body >= TagBytes ? b + n - TagBytes : nullptr;
        f.tagSize = tag;
        return Error::None;
    }
    case Kind::Init:
    case Kind::Reply: {
        if (h.counter != 0) {
#ifndef MUTANT_SEAL_HANDSHAKE_COUNTER
            return Error::Counter;
#endif
        }
        const size_t expect = h.kind == Kind::Init ? InitSize : ReplySize;
        if (n < expect) {
#ifndef MUTANT_SEAL_TRUNCATE
            return Error::Length;
#endif
        }
        if (n > expect) {
#ifndef MUTANT_SEAL_OVERSIZE
            return Error::Oversize;
#endif
        }
        const size_t body = n - HeaderSize;
        const size_t tag = body < TagBytes ? body : TagBytes;
        f.header = h;
        f.payload = b + HeaderSize;
        f.payloadSize = body - tag;
        f.tag = body >= TagBytes ? b + n - TagBytes : nullptr;
        f.tagSize = tag;
        return Error::None;
    }
    case Kind::Refuse: {
        if (h.counter != 0) {
#ifndef MUTANT_SEAL_HANDSHAKE_COUNTER
            return Error::Counter;
#endif
        }
        if (n != RefuseSize && n != RefuseTimeSize) {
            if (n < RefuseTimeSize) {
#ifndef MUTANT_SEAL_TRUNCATE
                return Error::Length;
#endif
            } else {
#ifndef MUTANT_SEAL_OVERSIZE
                return Error::Oversize;
#endif
            }
        }
        f.header = h;
        f.payload = b + HeaderSize;
        f.payloadSize = n - HeaderSize;
        f.tag = nullptr;
        f.tagSize = 0;
        return Error::None;
    }
    }
#ifndef MUTANT_SEAL_KIND
    return Error::Kind;   // unreachable after the range check
#else
    // The mutant accepts a kind outside 1..4 as an opaque body, so its test can see the missing check.
    f.header = h;
    f.payload = b + HeaderSize;
    f.payloadSize = n - HeaderSize;
    f.tag = nullptr;
    f.tagSize = 0;
    return Error::None;
#endif
}
// The 1024-bit replay window. check() is cheap and reads only; mark() moves it. accept() enforces the design's order.
struct ReplayWindow {
    // Fresh, Zero, Limit, Old or Duplicate; only Fresh may be authenticated and marked.
    Freshness check(uint64_t counter) const {
#ifdef MUTANT_SEAL_WINDOW_NONE
        (void)counter;
        return Freshness::Fresh;
#else
#ifndef MUTANT_SEAL_COUNTER_ZERO
        if (counter == 0) return Freshness::Zero;
#endif
#ifndef MUTANT_SEAL_COUNTER_LIMIT
        if (counter >= CounterLimit) return Freshness::Limit;
#endif
        if (counter > highest_) return Freshness::Fresh;
#ifndef MUTANT_SEAL_WINDOW_EDGE
        if (highest_ - counter >= ReplayWindowBits) return Freshness::Old;
#else
        if (highest_ - counter > ReplayWindowBits) return Freshness::Old;
#endif
#ifndef MUTANT_SEAL_WINDOW_DUPLICATE
        if (seen(counter)) return Freshness::Duplicate;
#endif
        return Freshness::Fresh;
#endif
    }
    // Marks a counter that check() called Fresh. A jump of 1024 or more clears the window first.
    void mark(uint64_t counter) {
        if (counter > highest_) {
            const uint64_t delta = counter - highest_;
#ifndef MUTANT_SEAL_WINDOW_CLEAR
            if (delta >= ReplayWindowBits) {
                bits_.fill(0);
            } else {
                for (uint64_t i = 1; i <= delta; ++i) clear(counter - delta + i);
            }
#endif
            highest_ = counter;
        }
        set(counter);
    }
    // The design's order: check, authenticate, then mark. A failed authentication changes nothing.
    template <class Authenticate>
    bool accept(uint64_t counter, Authenticate&& authenticate) {
        if (check(counter) != Freshness::Fresh) return false;
#ifdef MUTANT_SEAL_WINDOW_MARK_FIRST
        mark(counter);
        if (!authenticate()) return false;
        return true;
#else
        if (!authenticate()) return false;
        mark(counter);
        return true;
#endif
    }
    uint64_t highest() const { return highest_; }
    bool seen(uint64_t counter) const { return (bits_[(counter >> 6) % (ReplayWindowBits / 64)] >> (counter & 63)) & 1; }
    void reset() { highest_ = 0; bits_.fill(0); }
private:
    void set(uint64_t counter) { bits_[(counter >> 6) % (ReplayWindowBits / 64)] |= uint64_t(1) << (counter & 63); }
    void clear(uint64_t counter) { bits_[(counter >> 6) % (ReplayWindowBits / 64)] &= ~(uint64_t(1) << (counter & 63)); }
    uint64_t highest_ = 0;
    std::array<uint64_t, ReplayWindowBits / 64> bits_{};
};
}
