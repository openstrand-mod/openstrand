#pragma once
// The server side of the version 4 sealed transport, without sockets: one datagram in, sealed datagrams out through
// `send`, authenticated inner datagrams out through `deliver`, and time and randomness injected. It owns the
// INIT -> REPLY -> DATA lifecycle over the integrated core layers -- seal.h framing, keyschedule.h (the NK schedule),
// handshake.h (P1/P2 and the authenticated c1/c2) and session.h (the DATA session and its replay window) -- and is the
// piece a relay selects when the envelope's version is 4 (docs/design/transport-security.md on the
// design/st-transport branch, "Handshake", "Sealed datagrams", "Counters and the replay window" and "Sessions,
// roaming and rekeying").
//
// This is an adapter, not a policy: the static key pair, the clock, the random source, the credential validator and
// the P2 parameters are supplied by the caller. It makes no trust, invite, HTTP, build/protocol pinning or roaming
// decision, changes no relay default and never opens a socket. A session is found by the header index alone; the
// source address is reported with every delivered datagram, and whether a newer authenticated datagram may move a
// session (roaming) is left to the caller. Rekeying, server links, voice and REFUSE rate limits are later stages.
//
// What the lifecycle checks, in this order:
//   - INIT: the seal.h frame is parsed first (length, magic, version, kind, flags, zero counter); the client's index is
//     nonzero; responderInit rejects an all-zero or low-order E; openInit authenticates c1 before P1 is read. Only
//     after that is the time window checked (a stale or future INIT gets REFUSE clock carrying the server's time),
//     the client key cache consulted and filled, the credential validator asked, one session per player id enforced,
//     and the bounded session table consulted. The REPLY is always smaller than the INIT.
//   - DATA: the session is looked up by index, session.h checks the receiver's index, the replay window and the tag in
//     the design's order, and only an authenticated datagram is marked and delivered. A pending session becomes live
//     at its first authenticated DATA.
//   - tick: pending sessions past pendingMs and live sessions silent for sessionTimeoutMs are dropped; so are expired
//     cache entries. Both tables and the cache are bounded.
//   - sendData: a caller's response is sealed with the session's s2c key and next counter and sent only to the
//     address of that session's first authenticated DATA. A missing/expired session, another address or a payload that
//     cannot be sealed returns false and sends nothing; the dispatcher has no plaintext fallback.
// Failures are counted and dropped unless the design answers a REFUSE (clock, in use, full). Everything here is
// game-free and header-only.
#include "handshake.h"
#include "keyschedule.h"
#include "seal.h"
#include "session.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ds::dispatch {
// A transport endpoint: host-order IPv4 and port. Only the caller and `send`/`deliver` see it; the dispatcher does not
// compare it with a session (roaming is the caller's decision).
struct Address {
    uint32_t ip = 0;
    uint16_t port = 0;
    bool operator==(const Address& o) const { return ip == o.ip && port == o.port; }
};

struct Config {
    keyschedule::Key staticSecret{};   // s, the server's static X25519 secret
    keyschedule::Key staticPublic{};   // S = public(s); the constructor refuses a mismatched pair
    size_t maxSessions = 256;          // pending + live, the bounded session table
    size_t maxReplayCache = 1024;      // client ephemeral keys remembered
    uint32_t pendingMs = 5000;         // a handshake not confirmed by DATA
    uint32_t sessionTimeoutMs = 10000; // silence after the last authenticated DATA
    uint32_t replayCacheMs = 120000;   // an E seen in this window may not INIT again
    uint32_t clockWindowMs = 60000;    // P1's time must be this close to the injected clock
    // P2, the REPLY the server sends. These are supplied by the caller; the header chooses no value for policy.
    uint32_t lifetimeSeconds = 3600;
    uint32_t features = 0;
    uint16_t protocol = 1;
};

// Injected environment. `now` is Unix milliseconds; `random` fills exactly the requested bytes; `validate` decides
// whether the pass in an authenticated P1 may speak for that player id (the relay token or group key policy).
struct Hooks {
    std::function<uint64_t()> now;
    std::function<void(uint8_t*, size_t)> random;
    std::function<bool(uint64_t playerId, const std::array<uint8_t, 32>& token)> validate;
};

enum class Refusal : uint8_t { Full = 1, InUse = 2, Build = 3, Clock = 4, EncryptionRequired = 5 };

struct Stats {
    uint64_t received = 0, malformed = 0;
    uint64_t init = 0, data = 0, wrongKind = 0;
    uint64_t badTag = 0, badPlaintext = 0, missingPlayer = 0;
    uint64_t clockRefused = 0, replayedInit = 0, badToken = 0;
    uint64_t inUseRefused = 0, fullRefused = 0, cacheFull = 0, indexFailed = 0;
    uint64_t pending = 0, established = 0;
    uint64_t unknownIndex = 0, authFailed = 0, replay = 0, badData = 0;
    uint64_t delivered = 0, deliveredBytes = 0, expired = 0;
    uint64_t replySent = 0, refuseSent = 0;
    uint64_t outbound = 0, outboundBytes = 0;   // DATA responses sealed to a session
    uint64_t outboundNoSession = 0, outboundWrongSource = 0, outboundFailed = 0;
};

class Dispatcher {
public:
    using Send = std::function<void(const Address&, const uint8_t*, size_t)>;
    using Deliver = std::function<void(uint64_t playerId, const Address&, const uint8_t*, size_t)>;

    Dispatcher(Config config, Hooks hooks, Send send, Deliver deliver = {})
        : config_(std::move(config)), hooks_(std::move(hooks)), send_(std::move(send)), deliver_(std::move(deliver)) {
        if (!hooks_.now || !hooks_.random || !hooks_.validate) throw std::invalid_argument("dispatch: injected hooks");
        if (!send_) throw std::invalid_argument("dispatch: send");
        if (config_.maxSessions < 1 || config_.maxReplayCache < 1) throw std::invalid_argument("dispatch: table bounds");
        if (config_.pendingMs < 1 || config_.sessionTimeoutMs < 1 || config_.replayCacheMs < 1 ||
            config_.clockWindowMs < 1) throw std::invalid_argument("dispatch: timer bounds");
        const keyschedule::Key derived = keyschedule::publicKey(config_.staticSecret);
        if (crypto_verify32(derived.data(), config_.staticPublic.data()) != 0)
            throw std::invalid_argument("dispatch: static key pair");
    }

    // One datagram from the transport. Uses the injected clock. A reply, if any, goes through `send` before return.
    void receive(const Address& from, const uint8_t* data, size_t size) {
        const uint64_t now = hooks_.now();
        ++stats_.received;
        seal::Frame frame;
        const seal::Error parsed = seal::parse(data, size, frame);
#ifndef MUTANT_DISPATCH_PARSE
        if (parsed != seal::Error::None) { ++stats_.malformed; return; }
#else
        (void)parsed;
#endif
        switch (frame.header.kind) {
        case seal::Kind::Init: onInit(from, data, size, frame, now); return;
        case seal::Kind::Data: onData(from, data, size, frame, now); return;
        case seal::Kind::Reply:
        case seal::Kind::Refuse:
        default:
#ifndef MUTANT_DISPATCH_KIND
            ++stats_.wrongKind;
            return;
#else
            onData(from, data, size, frame, now);
            return;
#endif
        }
    }

    // Seal one relay response to the session that `playerId` owns, with that session's s2c key and its next counter,
    // in the version 4 DATA envelope. `to` must be the address of the session's first authenticated DATA. Returns
    // false and writes nothing when the session is missing (never established or expired), the address is another
    // one, or the inner datagram cannot be sealed (empty or over the inner limit). It never sends plaintext, so a
    // caller that gets false must drop the response rather than fall back.
    bool sendData(uint64_t playerId, const Address& to, const uint8_t* inner, size_t size) {
        const auto player = playerIndex_.find(playerId);
#ifndef MUTANT_DISPATCH_SEND_NO_SESSION
        if (player == playerIndex_.end()) {
            ++stats_.outboundNoSession;
            return false;
        }
#else
        // The mutant falls back to plaintext when no session exists.
        if (player == playerIndex_.end()) {
            send_(to, inner, size);
            ++stats_.outbound;
            stats_.outboundBytes += size;
            return true;
        }
#endif
        const auto found = sessions_.find(player->second);
        if (found == sessions_.end()) {
            ++stats_.outboundNoSession;
            return false;
        }
        Entry& entry = found->second;
#ifndef MUTANT_DISPATCH_SEND_ADDRESS
        if (!entry.haveSource || !(entry.source == to)) {
            ++stats_.outboundWrongSource;
            return false;
        }
#endif
#ifdef MUTANT_DISPATCH_SEND_PLAINTEXT
        // The mutant sends the inner datagram in plaintext instead of sealing it.
        send_(to, inner, size);
        ++stats_.outbound;
        stats_.outboundBytes += size;
        return true;
#else
        seal::Buffer frame;
        if (session::seal(entry.session, inner, size, frame) != session::Error::None) {
#ifdef MUTANT_DISPATCH_SEND_FAIL_PLAINTEXT
            // The mutant falls back to plaintext when sealing fails.
            send_(to, inner, size);
            ++stats_.outbound;
            stats_.outboundBytes += size;
            return true;
#else
            ++stats_.outboundFailed;
            return false;
#endif
        }
        send_(to, frame.data(), frame.size());
        ++stats_.outbound;
        stats_.outboundBytes += frame.size();
        return true;
#endif
    }

    // Drops timed-out pending/live sessions and expired client keys. Call it a few times a second.
    void tick() {
        const uint64_t now = hooks_.now();
        for (auto it = sessions_.begin(); it != sessions_.end();) {
            Entry& entry = it->second;
            uint32_t ttl = entry.live ? config_.sessionTimeoutMs : config_.pendingMs;
#ifdef MUTANT_DISPATCH_PENDING_TTL
            if (!entry.live) ttl = config_.sessionTimeoutMs;
#endif
#ifdef MUTANT_DISPATCH_LIVE_TTL
            if (entry.live) ttl = config_.pendingMs;
#endif
            if (now >= entry.lastSeen && now - entry.lastSeen >= ttl) {
                playerIndex_.erase(entry.player);
                it = sessions_.erase(it);
                ++stats_.expired;
            } else {
                ++it;
            }
        }
#ifndef MUTANT_DISPATCH_CACHE_EXPIRY
        for (auto it = cache_.begin(); it != cache_.end();)
            if (now >= it->second) it = cache_.erase(it);
            else ++it;
#endif
    }

    const Stats& stats() const { return stats_; }
    size_t sessions() const { return sessions_.size(); }
    size_t pending() const {
        size_t n = 0;
        for (const auto& entry : sessions_) if (!entry.second.live) ++n;
        return n;
    }
    size_t live() const { return sessions_.size() - pending(); }
    size_t replayCache() const { return cache_.size(); }
    bool known(uint32_t index) const { return sessions_.count(index) != 0; }
    bool isLive(uint32_t index) const {
        const auto it = sessions_.find(index);
        return it != sessions_.end() && it->second.live;
    }
    uint64_t playerOf(uint32_t index) const {
        const auto it = sessions_.find(index);
        return it == sessions_.end() ? 0 : it->second.player;
    }

private:
    struct Entry {
        session::Session session;
        uint64_t player = 0;
        uint64_t lastSeen = 0;
        bool live = false;
        // The source address of this session's first authenticated DATA. It is kept only so a response can be sealed
        // back to the address the session proved itself from; it is not a roaming decision, and a later datagram from
        // another address is still delivered or refused by the caller.
        Address source{};
        bool haveSource = false;
    };

    static void writeHeader(uint8_t* p, seal::Kind kind, uint32_t index, uint64_t counter) {
        for (unsigned i = 0; i < 4; ++i) p[i] = uint8_t(seal::Magic >> (8 * i));
        for (unsigned i = 0; i < 2; ++i) p[4 + i] = uint8_t(seal::Version >> (8 * i));
        p[6] = uint8_t(kind);
        p[7] = 0;
        for (unsigned i = 0; i < 4; ++i) p[8 + i] = uint8_t(index >> (8 * i));
        for (unsigned i = 0; i < 8; ++i) p[12 + i] = uint8_t(counter >> (8 * i));
    }

    // A fresh, nonzero, unused server index. The RNG is injected; a failure to find one after 64 draws is dropped.
    uint32_t allocateIndex() {
        for (unsigned attempt = 0; attempt < 64; ++attempt) {
            uint8_t b[4] = {};
            hooks_.random(b, sizeof b);
            const uint32_t index = uint32_t(b[0]) | (uint32_t(b[1]) << 8) | (uint32_t(b[2]) << 16) |
                                   (uint32_t(b[3]) << 24);
#ifdef MUTANT_DISPATCH_INDEX_ZERO
            (void)attempt;
            return 0;
#else
            if (index != 0 && sessions_.count(index) == 0) return index;
#endif
        }
        return 0;
    }

    // True while E was seen inside replayCacheMs. An expired entry is removed; nothing is inserted here.
    bool cacheContains(const keyschedule::Key& E, uint64_t now) {
        const auto it = cache_.find(E);
        if (it == cache_.end()) return false;
        if (it->second > now) return true;
        cache_.erase(it);
        return false;
    }

    // Inserts E after authentication. False when the bounded cache is full of live entries (the INIT is then dropped).
    bool cacheInsert(const keyschedule::Key& E, uint64_t now) {
#ifndef MUTANT_DISPATCH_CACHE_EXPIRY
        for (auto it = cache_.begin(); it != cache_.end();)
            if (now >= it->second) it = cache_.erase(it);
            else ++it;
#endif
        if (cache_.size() >= config_.maxReplayCache) return false;
#ifdef MUTANT_DISPATCH_CACHE_EXPIRY
        cache_[E] = UINT64_MAX;
#else
        cache_[E] = now + config_.replayCacheMs;
#endif
        return true;
    }

    // A REFUSE: 24 bytes, or 32 with the server's time (the clock reason). reason 1..5 as the design lists them.
    void sendRefuse(const Address& to, uint32_t index, Refusal reason, uint64_t now, bool withTime) {
        uint8_t body[12] = {};
        body[0] = uint8_t(reason);
        size_t bodySize = 4;
        if (withTime) {
#ifndef MUTANT_DISPATCH_REFUSE_TIME
            bodySize = 12;
            for (unsigned i = 0; i < 8; ++i) body[4 + i] = uint8_t(now >> (8 * i));
#else
            (void)now;
#endif
        }
        const seal::Buffer frame = seal::encode({seal::Kind::Refuse, 0, index, 0}, body, bodySize, nullptr);
        send_(to, frame.data(), frame.size());
        ++stats_.refuseSent;
    }

    void onInit(const Address& from, const uint8_t* data, size_t size, const seal::Frame& frame, uint64_t now) {
        ++stats_.init;
        constexpr size_t InitPayload = seal::InitSize - seal::HeaderSize - seal::TagBytes;   // E (32) + c1 ciphertext (128)
        if (size != seal::InitSize || !frame.payload || frame.payloadSize != InitPayload ||
            frame.tagSize != seal::TagBytes) {
            ++stats_.malformed;
            return;
        }
#ifndef MUTANT_DISPATCH_INIT_INDEX_ZERO
        if (frame.header.index == 0) {
            ++stats_.malformed;
            return;
        }
#endif
        keyschedule::Key E{};
        std::memcpy(E.data(), frame.payload, keyschedule::KeySize);
        const uint8_t* c1 = frame.payload + keyschedule::KeySize;   // 128 ciphertext + the 16-byte tag that follows
        if (c1 + handshake::InitCipherSize != data + size) {
            ++stats_.malformed;
            return;
        }
        keyschedule::Handshake hs;
        if (keyschedule::begin(hs, config_.staticPublic) != keyschedule::Error::None ||
            keyschedule::responderInit(hs, config_.staticSecret, E, data) != keyschedule::Error::None) {
            ++stats_.malformed;
            return;
        }
        handshake::P1 p1{};
        const handshake::Error opened = handshake::openInit(hs, c1, handshake::InitCipherSize, p1);
        if (opened != handshake::Error::None) {
#ifdef MUTANT_DISPATCH_CACHE_FIRST
            (void)cacheInsert(E, now);
#endif
#ifdef MUTANT_DISPATCH_VALIDATE_BEFORE_AUTH
            (void)hooks_.validate(p1.playerId, p1.token);
#endif
            if (opened == handshake::Error::Auth) ++stats_.badTag;
            else ++stats_.badPlaintext;
            return;
        }
        // c1 is authenticated: P1 is now the only source of the peer's identity.
#ifndef MUTANT_DISPATCH_PLAYER_ZERO
        if (p1.playerId == 0) {
            ++stats_.missingPlayer;
            handshake::wipe(p1);
            return;
        }
#endif
        const uint64_t skew = now >= p1.time ? now - p1.time : p1.time - now;
#ifndef MUTANT_DISPATCH_CLOCK
#ifdef MUTANT_DISPATCH_CLOCK_FUTURE
        const bool stale = now > p1.time && now - p1.time > config_.clockWindowMs;
#else
        const bool stale = skew > config_.clockWindowMs;
#endif
#else
        (void)skew;
        const bool stale = false;
#endif
        if (stale) {
            ++stats_.clockRefused;
            sendRefuse(from, frame.header.index, Refusal::Clock, now, true);
            handshake::wipe(p1);
            return;
        }
#ifndef MUTANT_DISPATCH_CACHE
        if (cacheContains(E, now)) {
            ++stats_.replayedInit;
            handshake::wipe(p1);
            return;
        }
#endif
        if (!cacheInsert(E, now)) {
            ++stats_.cacheFull;
            handshake::wipe(p1);
            return;
        }
        bool admitted = true;
#ifndef MUTANT_DISPATCH_TOKEN
        admitted = hooks_.validate(p1.playerId, p1.token);
#endif
        if (!admitted) {
            ++stats_.badToken;
            handshake::wipe(p1);
            return;
        }
#ifndef MUTANT_DISPATCH_DUPLICATE
        if (playerIndex_.count(p1.playerId) != 0) {
            ++stats_.inUseRefused;
            sendRefuse(from, frame.header.index, Refusal::InUse, now, false);
            handshake::wipe(p1);
            return;
        }
#endif
#ifndef MUTANT_DISPATCH_SESSION_CAP
        if (sessions_.size() >= config_.maxSessions) {
            ++stats_.fullRefused;
            sendRefuse(from, frame.header.index, Refusal::Full, now, false);
            handshake::wipe(p1);
            return;
        }
#endif
        const uint32_t index = allocateIndex();
        if (index == 0) {
            ++stats_.indexFailed;
            handshake::wipe(p1);
            return;
        }
        keyschedule::Key f{};
        hooks_.random(f.data(), keyschedule::KeySize);
        uint32_t replyIndex = frame.header.index;
#ifdef MUTANT_DISPATCH_REPLY_INDEX
        replyIndex = index;
#endif
        std::array<uint8_t, seal::HeaderSize> replyHeader{};
        writeHeader(replyHeader.data(), seal::Kind::Reply, replyIndex, 0);
        keyschedule::Key F{};
        const keyschedule::Error replied = keyschedule::responderReply(hs, f, E, replyHeader.data(), F);
        crypto_wipe(f.data(), keyschedule::KeySize);
        if (replied != keyschedule::Error::None) {
            ++stats_.malformed;
            handshake::wipe(p1);
            return;
        }
        handshake::P2 p2{};
        p2.serverIndex = index;
        p2.serverTime = now;
        p2.lifetime = config_.lifetimeSeconds;
        p2.features = config_.features;
        p2.protocol = config_.protocol;
        uint8_t c2[handshake::ReplyCipherSize] = {};
        if (handshake::sealReply(hs, p2, c2) != handshake::Error::None) {
            ++stats_.malformed;
            handshake::wipe(p1);
            handshake::wipe(p2);
            return;
        }
        handshake::wipe(p2);
        session::Session established;
        if (session::establish(hs, session::Side::Server, index, frame.header.index, established) !=
            session::Error::None) {
            ++stats_.malformed;
            handshake::wipe(p1);
            return;
        }
        uint8_t body[seal::ReplySize - seal::HeaderSize - seal::TagBytes] = {};   // F (32) + c2 ciphertext (24)
        std::memcpy(body, F.data(), keyschedule::KeySize);
        std::memcpy(body + keyschedule::KeySize, c2, handshake::ReplyCipherSize - handshake::TagSize);
        const seal::Buffer reply = seal::encode(
            {seal::Kind::Reply, 0, replyIndex, 0}, body, sizeof body, c2 + handshake::ReplyCipherSize - handshake::TagSize);
        Entry entry;
        entry.session = std::move(established);
        entry.player = p1.playerId;
        entry.lastSeen = now;
        entry.live = false;
        sessions_.emplace(index, std::move(entry));
        playerIndex_[p1.playerId] = index;
        ++stats_.pending;
        handshake::wipe(p1);
        send_(from, reply.data(), reply.size());
        ++stats_.replySent;
    }

    void onData(const Address& from, const uint8_t* data, size_t size, const seal::Frame& frame, uint64_t now) {
        ++stats_.data;
        const auto it = sessions_.find(frame.header.index);
        if (it == sessions_.end()) {
            ++stats_.unknownIndex;
            return;
        }
        Entry& entry = it->second;
        seal::Buffer inner;
        const session::Error opened = session::open(entry.session, data, size, inner);
#ifdef MUTANT_DISPATCH_DATA_AUTH
        if (opened != session::Error::None) {
            ++stats_.authFailed;
            if (frame.payload && frame.payloadSize) {
                ++stats_.delivered;
                stats_.deliveredBytes += frame.payloadSize;
                if (deliver_) deliver_(entry.player, from, frame.payload, frame.payloadSize);
            }
            return;
        }
#else
        if (opened != session::Error::None) {
            switch (opened) {
            case session::Error::Auth: ++stats_.authFailed; break;
            case session::Error::Replay: ++stats_.replay; break;
            default: ++stats_.badData; break;
            }
            return;
        }
#endif
        if (!entry.live) {
#ifndef MUTANT_DISPATCH_LIVE_ON_DATA
            entry.live = true;
            ++stats_.established;
#endif
        }
        if (!entry.haveSource) {
            entry.source = from;
            entry.haveSource = true;
        }
        entry.lastSeen = now;
        ++stats_.delivered;
        stats_.deliveredBytes += inner.size();
        if (deliver_) deliver_(entry.player, from, inner.data(), inner.size());
    }

    Config config_;
    Hooks hooks_;
    Send send_;
    Deliver deliver_;
    std::map<uint32_t, Entry> sessions_;           // server index -> the session
    std::map<uint64_t, uint32_t> playerIndex_;     // one live or pending session per player id
    std::map<keyschedule::Key, uint64_t> cache_;   // client ephemeral public key -> expiry
    Stats stats_;
};
}  // namespace ds::dispatch
