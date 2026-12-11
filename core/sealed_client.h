#pragma once
// The client side of the version 4 sealed transport, without sockets: one datagram in, sealed datagrams out through
// `send`, authenticated inner datagrams out through `deliver`, and clock, randomness, key source and P2 validation
// injected. It is the reusable client-side counterpart to core/dispatch.h (and world/sealed.h), built over the
// integrated core layers -- seal.h framing, keyschedule.h (the NK schedule), handshake.h (P1/P2 and authenticated
// c1/c2), session.h (the DATA session and its replay window) and broadcast.h (the version 2 broadcast envelope).
//
// Exact boundary of this layer (no policy, no socket, no game):
//   - No policy or defaults. The server static public key and client pass come from the injected `keySource` hook on
//     each handshake attempt, and every authenticated P2 is accepted only when the injected `validateP2` hook approves
//     it. This header chooses no key distribution, invite format, trust/pinning rule, migration policy, roaming rule
//     or gameplay/release flag, and opens no socket.
//   - No plaintext fallback. `sendInner` seals mode-owned inner datagrams (version 2 broadcast envelopes when
//     `requireBroadcastInner` is set, the default) with the live session's c2s key and next counter; when the client is
//     not live, expired, closing, given non-v2/oversize/empty bytes, or unable to seal (including counter exhaustion),
//     it drops and returns false without ever calling `send` in plaintext. Inbound plaintext version 2 datagrams are
//     refused and never delivered.
//   - Bounded pending retries. `start()` sends the first INIT and `tick()` retries with a fresh client index and fresh
//     ephemeral secret at `retryMs` intervals, bounded by both `maxInitRetries` and `pendingTimeoutMs`, after which it
//     clears pending secrets and returns to Idle.
//   - Replay and stale-address refusal. Every inbound datagram must come from `config.peer` (wrong/stale IP or port is
//     dropped before parsing); stale REPLY/REFUSE/DATA indexes are refused; forged REPLYs never corrupt the pending
//     handshake or reach `validateP2`; unauthenticated REFUSEs are accepted only while Pending for the active index and
//     never tear down a Live or Pending handshake; inbound DATA checks index, replay window and AEAD tag in the
//     design's order before moving the window or delivering.
// Everything here is game-free and header-only.
#include "broadcast.h"
#include "handshake.h"
#include "keyschedule.h"
#include "seal.h"
#include "session.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ds::sealed_client {
constexpr uint32_t MaxInitRetriesCap = 64;

// A transport endpoint: host-order IPv4 and port.
struct Address {
    uint32_t ip = 0;
    uint16_t port = 0;
    bool operator==(const Address& o) const { return ip == o.ip && port == o.port; }
    bool operator!=(const Address& o) const { return !(*this == o); }
};

// Server REFUSE reasons on the wire (matching core/dispatch.h Refusal values 1..5).
enum class Refusal : uint8_t { None = 0, Full = 1, InUse = 2, Build = 3, Clock = 4, EncryptionRequired = 5 };

enum class State : uint8_t {
    Idle,     // not started, closed, expired, refused by P2 validator, or pending retries exhausted
    Pending,  // INIT sent, awaiting authenticated REPLY within bounded retries and pendingTimeoutMs
    Live,     // REPLY authenticated and P2 validated; DATA session established
};

// Handshake credentials supplied on demand by the caller's injected keySource hook; `token` is wiped after sealing P1.
struct KeyMaterial {
    keyschedule::Key serverStaticPublic{};   // S: the server's 32-byte static X25519 public key
    std::array<uint8_t, 32> token{};         // P1 authentication pass (relay token or group key)
};

struct Config {
    Address peer{};                               // target relay address (ip != 0 && port != 0)
    uint64_t playerId = 0;                        // P1 player id (nonzero)
    uint32_t gameBuild = 0;                       // P1 game build
    std::array<uint8_t, 16> modBuild{};           // P1 mod build
    uint16_t protoLow = 1;                        // P1 lowest supported protocol (1 <= protoLow <= protoHigh)
    uint16_t protoHigh = 1;                       // P1 highest supported protocol
    handshake::Role role = handshake::Role::Mod;  // P1 role (must be a defined Role)
    uint32_t retryMs = 1000;                      // interval between pending INIT attempts (>= 1)
    uint32_t maxInitRetries = 5;                  // total bounded INIT attempts per start() (1..MaxInitRetriesCap)
    uint32_t pendingTimeoutMs = 6000;             // maximum total time in Pending (>= retryMs)
    uint32_t sessionTimeoutMs = 10000;            // silence without authenticated server DATA before expiry (>= 1)
    bool requireBroadcastInner = true;            // wrap and deliver only version 2 broadcast envelopes
};

// Injected environment: clock (Unix ms), randomness, on-demand key source and authenticated P2 validator.
struct Hooks {
    std::function<uint64_t()> now;
    std::function<void(uint8_t*, size_t)> random;
    std::function<bool(KeyMaterial&)> keySource;
    std::function<bool(const handshake::P2&)> validateP2;
};

struct Stats {
    uint64_t initSent = 0, initExhausted = 0, pendingExpired = 0;
    uint64_t keySourceFailed = 0, indexFailed = 0, initFailed = 0;
    uint64_t received = 0, wrongAddress = 0, plaintextRefused = 0, malformed = 0, wrongKind = 0;
    uint64_t reply = 0, unexpectedReply = 0, wrongIndex = 0, badReply = 0, badTag = 0, badPlaintext = 0;
    uint64_t badP2 = 0, p2Refused = 0, established = 0;
    uint64_t refuse = 0, unexpectedRefuse = 0, refuseAccepted = 0;
    uint64_t data = 0, unexpectedData = 0, authFailed = 0, replay = 0, badData = 0, badInner = 0;
    uint64_t delivered = 0, deliveredBytes = 0;
    uint64_t outbound = 0, outboundBytes = 0;
    uint64_t outboundNotLive = 0, outboundBadInner = 0, outboundFailed = 0;
    uint64_t sessionExpired = 0, lifetimeExpired = 0, counterExhausted = 0;
};

// Reusable socket-free version 4 client transport. Non-copyable and non-movable because innerSender() binds `this`.
class Client {
public:
    using Send = std::function<void(const Address&, const uint8_t*, size_t)>;
    using Deliver = std::function<void(const Address&, const uint8_t*, size_t)>;

    Client(Config config, Hooks hooks, Send send, Deliver deliver = {})
        : config_(std::move(config)), hooks_(std::move(hooks)), send_(std::move(send)), deliver_(std::move(deliver)) {
        if (!hooks_.now || !hooks_.random || !hooks_.keySource || !hooks_.validateP2)
            throw std::invalid_argument("sealed_client: injected hooks");
        if (!send_) throw std::invalid_argument("sealed_client: send");
        if (config_.peer.ip == 0 || config_.peer.port == 0) throw std::invalid_argument("sealed_client: peer address");
        if (config_.playerId == 0) throw std::invalid_argument("sealed_client: player id 0");
        if (!handshake::validRole(uint8_t(config_.role))) throw std::invalid_argument("sealed_client: role");
        if (config_.protoLow == 0 || config_.protoLow > config_.protoHigh)
            throw std::invalid_argument("sealed_client: protocol range");
        if (config_.retryMs < 1 || config_.maxInitRetries < 1 || config_.maxInitRetries > MaxInitRetriesCap)
            throw std::invalid_argument("sealed_client: retry bounds");
        if (config_.pendingTimeoutMs < config_.retryMs || config_.sessionTimeoutMs < 1)
            throw std::invalid_argument("sealed_client: timer bounds");
    }

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;
    Client(Client&&) = delete;
    Client& operator=(Client&&) = delete;
    ~Client() { clearAll(); }

    // Begin a new handshake. Clears any prior pending or live state and sends the first INIT via the injected send
    // hook. Returns false (staying Idle, sending nothing) when the key source refuses or index/key setup fails.
    bool start() {
        const uint64_t now = hooks_.now();
        clearAll();
        lastRefusal_ = Refusal::None;
        refuseServerTime_ = 0;
        initAttempts_ = 0;
        pendingSince_ = now;
        state_ = State::Pending;
        if (!trySendInit(now)) {
            clearPending();
            state_ = State::Idle;
            return false;
        }
        return true;
    }

    // End any pending handshake or live session, wiping keys and ephemeral state. Further sendInner() calls drop.
    void close() {
#ifndef MUTANT_CLIENT_CLOSE
        clearAll();
        state_ = State::Idle;
#endif
    }

    // Drive bounded pending retries and session silence/lifetime expiry on the injected clock.
    void tick() {
        const uint64_t now = hooks_.now();
        if (state_ == State::Pending) {
#ifndef MUTANT_CLIENT_PENDING_TIMEOUT
            if (now >= pendingSince_ && now - pendingSince_ >= config_.pendingTimeoutMs) {
                clearPending();
                state_ = State::Idle;
                ++stats_.pendingExpired;
                return;
            }
#endif
            if (now >= lastInitAt_ && now - lastInitAt_ >= config_.retryMs) {
#ifndef MUTANT_CLIENT_RETRY_CAP
                if (initAttempts_ >= config_.maxInitRetries) {
                    clearPending();
                    state_ = State::Idle;
                    ++stats_.initExhausted;
                    return;
                }
#endif
                if (!trySendInit(now)) {
                    clearPending();
                    state_ = State::Idle;
                    return;
                }
            }
            return;
        }
        if (state_ == State::Live) {
            (void)expireLiveIfNeeded(now);
        }
    }

    // One inbound datagram from the transport. Enforces peer address, version 4 framing, state/index checks, replay
    // protection and authentication before delivering inner traffic. Never delivers plaintext.
    void receive(const Address& from, const uint8_t* data, size_t size) {
        const uint64_t now = hooks_.now();
        ++stats_.received;
#ifndef MUTANT_CLIENT_ADDRESS
        if (from != config_.peer) {
            ++stats_.wrongAddress;
            return;
        }
#endif
#ifdef MUTANT_CLIENT_PLAINTEXT_IN
        // The mutant accepts plaintext version 2 broadcast datagrams directly.
        if (data != nullptr && broadcast::versionOf(data, size) == broadcast::Version) {
            ++stats_.delivered;
            stats_.deliveredBytes += size;
            if (deliver_) deliver_(from, data, size);
            return;
        }
#endif
        seal::Frame frame;
        const seal::Error parsed = seal::parse(data, size, frame);
#ifndef MUTANT_CLIENT_PARSE
        if (parsed != seal::Error::None) {
            if (data != nullptr && broadcast::versionOf(data, size) == broadcast::Version) ++stats_.plaintextRefused;
            else ++stats_.malformed;
            return;
        }
#else
        (void)parsed;
#endif
        switch (frame.header.kind) {
        case seal::Kind::Reply: onReply(from, data, size, frame, now); return;
        case seal::Kind::Data: onData(from, data, size, frame, now); return;
        case seal::Kind::Refuse: onRefuse(frame); return;
        case seal::Kind::Init:
        default:
#ifndef MUTANT_CLIENT_KIND
            ++stats_.wrongKind;
            return;
#else
            onData(from, data, size, frame, now);
            return;
#endif
        }
    }

    // Seal one mode-owned inner datagram with the live session's c2s key and next counter, and emit it to `peer`.
    // Returns false and sends nothing when not live, expired, given invalid/non-v2 inner bytes, or when sealing fails.
    // Never falls back to plaintext.
    bool sendInner(const uint8_t* inner, size_t size) {
#ifndef MUTANT_CLIENT_SEND_NOT_LIVE
        if (state_ != State::Live) {
            ++stats_.outboundNotLive;
            return false;
        }
#else
        // The mutant falls back to plaintext when no live session exists.
        if (state_ != State::Live) {
            if (inner && size) send_(config_.peer, inner, size);
            ++stats_.outbound;
            stats_.outboundBytes += size;
            return true;
        }
#endif
        const uint64_t now = hooks_.now();
        if (expireLiveIfNeeded(now)) {
            ++stats_.outboundNotLive;
            return false;
        }
        if (!inner || size == 0 || size > seal::MaxInner) {
#ifdef MUTANT_CLIENT_SEND_FAIL_PLAINTEXT
            if (inner && size) send_(config_.peer, inner, size);
            ++stats_.outbound;
            stats_.outboundBytes += size;
            return true;
#else
            ++stats_.outboundFailed;
            return false;
#endif
        }
#ifndef MUTANT_CLIENT_INNER_ENVELOPE
        if (config_.requireBroadcastInner && broadcast::versionOf(inner, size) != broadcast::Version) {
            ++stats_.outboundBadInner;
            return false;
        }
#endif
#ifdef MUTANT_CLIENT_SEND_PLAINTEXT
        // The mutant sends the inner datagram in plaintext instead of sealing it.
        send_(config_.peer, inner, size);
        ++stats_.outbound;
        stats_.outboundBytes += size;
        return true;
#else
        seal::Buffer frame;
        const session::Error sealed = session::seal(session_, inner, size, frame);
        if (sealed != session::Error::None) {
#ifdef MUTANT_CLIENT_SEND_FAIL_PLAINTEXT
            send_(config_.peer, inner, size);
            ++stats_.outbound;
            stats_.outboundBytes += size;
            return true;
#else
            ++stats_.outboundFailed;
            if (sealed == session::Error::Counter) {
                clearSession();
                state_ = State::Idle;
                ++stats_.counterExhausted;
            }
            return false;
#endif
        }
        send_(config_.peer, frame.data(), frame.size());
        ++stats_.outbound;
        stats_.outboundBytes += frame.size();
        return true;
#endif
    }

    // A ds::broadcast::Client::Send-compatible callback that wraps mode-owned inner traffic strictly through
    // sendInner(). Valid only for the lifetime of this Client.
    std::function<void(const uint8_t*, size_t)> innerSender() {
        return [this](const uint8_t* data, size_t size) { (void)sendInner(data, size); };
    }

    State state() const { return state_; }
    bool isLive() const { return state_ == State::Live; }
    bool isPending() const { return state_ == State::Pending; }
    uint32_t pendingIndex() const { return state_ == State::Pending ? pendingIndex_ : 0; }
    uint32_t localIndex() const { return state_ == State::Live ? session_.localIndex : 0; }
    uint32_t serverIndex() const { return state_ == State::Live ? session_.remoteIndex : 0; }
    uint32_t initAttempts() const { return initAttempts_; }
    Refusal lastRefusal() const { return lastRefusal_; }
    uint64_t refuseServerTime() const { return refuseServerTime_; }
    bool haveP2() const { return haveP2_; }
    const handshake::P2& serverP2() const { return serverP2_; }
    const Address& peer() const { return config_.peer; }
    uint64_t playerId() const { return config_.playerId; }
    const Stats& stats() const { return stats_; }

    // Test/inspection helper: highest DATA counter sealed so far on the live session (0 if none or not live).
    uint64_t sentCounter() const { return state_ == State::Live ? session_.sent : 0; }

private:
    struct WipeGuard {
        uint8_t* ptr;
        size_t len;
        ~WipeGuard() { if (ptr && len) crypto_wipe(ptr, len); }
    };

    static void writeHeader(uint8_t* p, seal::Kind kind, uint32_t index, uint64_t counter) {
        for (unsigned i = 0; i < 4; ++i) p[i] = uint8_t(seal::Magic >> (8 * i));
        for (unsigned i = 0; i < 2; ++i) p[4 + i] = uint8_t(seal::Version >> (8 * i));
        p[6] = uint8_t(kind);
        p[7] = 0;
        for (unsigned i = 0; i < 4; ++i) p[8 + i] = uint8_t(index >> (8 * i));
        for (unsigned i = 0; i < 8; ++i) p[12 + i] = uint8_t(counter >> (8 * i));
    }

    static uint64_t readLE(const uint8_t* p, unsigned n) {
        uint64_t v = 0;
        for (unsigned i = 0; i < n; ++i) v |= uint64_t(p[i]) << (8 * i);
        return v;
    }

    // Copies the pending handshake into a stack trial object so a forged REPLY cannot corrupt pendingHandshake_.
    static void cloneHandshake(const keyschedule::Handshake& src, keyschedule::Handshake& dst) {
        std::memcpy(dst.chain.bytes, src.chain.bytes, keyschedule::KeySize);
        std::memcpy(dst.handshakeKey.bytes, src.handshakeKey.bytes, keyschedule::KeySize);
        dst.transcript = src.transcript;
        dst.serverStatic = src.serverStatic;
        dst.clientEphemeral = src.clientEphemeral;
        dst.serverEphemeral = src.serverEphemeral;
        dst.phase = src.phase;
    }

    // Fresh nonzero client index distinct from any active pending index or recently closed session index.
    uint32_t allocateIndex(uint32_t avoidA, uint32_t avoidB) {
        for (unsigned attempt = 0; attempt < 64; ++attempt) {
            uint8_t b[4] = {};
            hooks_.random(b, sizeof b);
            const uint32_t index = uint32_t(b[0]) | (uint32_t(b[1]) << 8) | (uint32_t(b[2]) << 16) |
                                   (uint32_t(b[3]) << 24);
#ifdef MUTANT_CLIENT_INDEX_ZERO
            (void)attempt;
            (void)avoidA;
            (void)avoidB;
            return 0;
#else
            if (index != 0 && index != avoidA && index != avoidB) return index;
#endif
        }
        return 0;
    }

    bool expireLiveIfNeeded(uint64_t now) {
#ifndef MUTANT_CLIENT_SESSION_TIMEOUT
        if (now >= lastReceivedAt_ && now - lastReceivedAt_ >= config_.sessionTimeoutMs) {
            clearSession();
            state_ = State::Idle;
            ++stats_.sessionExpired;
            return true;
        }
#endif
#ifndef MUTANT_CLIENT_LIFETIME
        if (haveLifetime_ && now >= sessionExpiryAt_) {
            clearSession();
            state_ = State::Idle;
            ++stats_.lifetimeExpired;
            return true;
        }
#endif
        return false;
    }

    bool trySendInit(uint64_t now) {
#ifdef MUTANT_CLIENT_RETRY_FRESH
        // The mutant resends the first attempt's INIT bytes (same ci and E) on retry.
        if (initAttempts_ > 0 && !lastInitFrame_.empty()) {
            lastInitAt_ = now;
            ++initAttempts_;
            send_(config_.peer, lastInitFrame_.data(), lastInitFrame_.size());
            ++stats_.initSent;
            return true;
        }
#endif
        KeyMaterial material{};
        WipeGuard tokenGuard{material.token.data(), material.token.size()};
#ifndef MUTANT_CLIENT_KEY_SOURCE
        if (!hooks_.keySource(material)) {
            ++stats_.keySourceFailed;
            return false;
        }
#else
        if (!hooks_.keySource(material)) {
            // The mutant proceeds with a non-zero dummy static key even when keySource refused.
            material.serverStaticPublic.fill(0x42);
        }
#endif
        const uint32_t ci = allocateIndex(pendingIndex_, lastIndex_);
        if (ci == 0) {
#ifndef MUTANT_CLIENT_INDEX_ZERO
            ++stats_.indexFailed;
            return false;
#endif
        }
        keyschedule::Key e{};
        WipeGuard ephemeralGuard{e.data(), e.size()};
        hooks_.random(e.data(), keyschedule::KeySize);

        std::array<uint8_t, seal::HeaderSize> initHeader{};
        writeHeader(initHeader.data(), seal::Kind::Init, ci, 0);

        keyschedule::Handshake hs;
        if (keyschedule::begin(hs, material.serverStaticPublic) != keyschedule::Error::None) {
            ++stats_.keySourceFailed;
            return false;
        }
        keyschedule::Key E{};
        if (keyschedule::initiatorInit(hs, e, initHeader.data(), E) != keyschedule::Error::None) {
            ++stats_.initFailed;
            return false;
        }

        handshake::P1 p1{};
        p1.time = now;
        p1.playerId = config_.playerId;
        p1.token = material.token;
        p1.gameBuild = config_.gameBuild;
        p1.modBuild = config_.modBuild;
        p1.protoLow = config_.protoLow;
        p1.protoHigh = config_.protoHigh;
        p1.role = config_.role;
        crypto_wipe(material.token.data(), material.token.size());

        uint8_t c1[handshake::InitCipherSize] = {};
        const handshake::Error sealed = handshake::sealInit(hs, p1, c1);
        handshake::wipe(p1);
        if (sealed != handshake::Error::None) {
            ++stats_.initFailed;
            return false;
        }

        uint8_t body[seal::InitSize - seal::HeaderSize - seal::TagBytes] = {};   // E (32) + c1 ciphertext (128)
        std::memcpy(body, E.data(), keyschedule::KeySize);
        std::memcpy(body + keyschedule::KeySize, c1, handshake::InitCipherSize - handshake::TagSize);
        const seal::Buffer initFrame = seal::encode(
            {seal::Kind::Init, 0, ci, 0}, body, sizeof body, c1 + handshake::InitCipherSize - handshake::TagSize);

        pendingHandshake_ = std::move(hs);
        pendingEphemeral_ = keyschedule::Secret(std::move(e));   // moves & wipes e
        pendingIndex_ = ci;
        lastInitAt_ = now;
        ++initAttempts_;
#ifdef MUTANT_CLIENT_RETRY_FRESH
        lastInitFrame_ = initFrame;
#endif
        send_(config_.peer, initFrame.data(), initFrame.size());
        ++stats_.initSent;
        return true;
    }

    void onReply(const Address&, const uint8_t* data, size_t size, const seal::Frame& frame, uint64_t now) {
        ++stats_.reply;
#ifndef MUTANT_CLIENT_REPLY_STATE
        if (state_ != State::Pending) {
            ++stats_.unexpectedReply;
            return;
        }
#endif
        constexpr size_t ReplyPayload = seal::ReplySize - seal::HeaderSize - seal::TagBytes;   // F (32) + c2 ct (24)
        if (size != seal::ReplySize || !frame.payload || frame.payloadSize != ReplyPayload ||
            frame.tagSize != seal::TagBytes) {
            ++stats_.malformed;
            return;
        }
#ifndef MUTANT_CLIENT_REPLY_INDEX
        if (frame.header.index != pendingIndex_) {
            ++stats_.wrongIndex;
            return;
        }
#endif
        keyschedule::Key F{};
        std::memcpy(F.data(), frame.payload, keyschedule::KeySize);
        const uint8_t* c2 = frame.payload + keyschedule::KeySize;
        if (c2 + handshake::ReplyCipherSize != data + size) {
            ++stats_.malformed;
            return;
        }

        keyschedule::Key e{};
        WipeGuard ephemeralGuard{e.data(), e.size()};
        std::memcpy(e.data(), pendingEphemeral_.bytes, keyschedule::KeySize);

#ifdef MUTANT_CLIENT_REPLY_CORRUPT_PENDING
        // The mutant advances pendingHandshake_ in place before verifying the REPLY tag.
        keyschedule::Handshake& trial = pendingHandshake_;
#else
        keyschedule::Handshake trial;
        cloneHandshake(pendingHandshake_, trial);
#endif
        const keyschedule::Error stepped = keyschedule::initiatorReply(trial, e, F, data);
        crypto_wipe(e.data(), e.size());
        if (stepped != keyschedule::Error::None) {
            ++stats_.badReply;
            return;
        }

        handshake::P2 p2{};
        const handshake::Error opened = handshake::openReply(trial, c2, handshake::ReplyCipherSize, p2);
        if (opened != handshake::Error::None) {
#ifdef MUTANT_CLIENT_VALIDATE_BEFORE_AUTH
            (void)hooks_.validateP2(p2);
#endif
            if (opened == handshake::Error::Auth) ++stats_.badTag;
            else ++stats_.badPlaintext;
            handshake::wipe(p2);
            return;
        }

        // c2 is authenticated: only now check P2 invariants and run the caller's P2 validator.
#ifndef MUTANT_CLIENT_SERVER_INDEX_ZERO
        if (p2.serverIndex == 0) {
            ++stats_.badP2;
            handshake::wipe(p2);
            clearPending();
            state_ = State::Idle;
            return;
        }
#endif
#ifndef MUTANT_CLIENT_VALIDATE_P2
        if (!hooks_.validateP2(p2)) {
            ++stats_.p2Refused;
            handshake::wipe(p2);
            clearPending();
            state_ = State::Idle;
            return;
        }
#else
        (void)hooks_.validateP2(p2);
#endif
        session::Session established;
        if (session::establish(trial, session::Side::Client, pendingIndex_, p2.serverIndex, established) !=
            session::Error::None) {
            ++stats_.badReply;
            handshake::wipe(p2);
            return;
        }

        lastIndex_ = pendingIndex_;
        session_ = std::move(established);
        serverP2_ = p2;
        haveP2_ = true;
        lastRefusal_ = Refusal::None;
        refuseServerTime_ = 0;
        establishedAt_ = now;
        lastReceivedAt_ = now;
        haveLifetime_ = p2.lifetime > 0;
        if (haveLifetime_) {
            const uint64_t lifeMs = uint64_t(p2.lifetime) * 1000ULL;
            sessionExpiryAt_ = lifeMs > UINT64_MAX - now ? UINT64_MAX : now + lifeMs;
        } else {
            sessionExpiryAt_ = 0;
        }
        clearPending();
        state_ = State::Live;
        ++stats_.established;
    }

    void onRefuse(const seal::Frame& frame) {
        ++stats_.refuse;
#ifndef MUTANT_CLIENT_REFUSE_STATE
        if (state_ != State::Pending) {
            ++stats_.unexpectedRefuse;
            return;
        }
#endif
#ifndef MUTANT_CLIENT_REFUSE_INDEX
        if (frame.header.index != pendingIndex_) {
            ++stats_.wrongIndex;
            return;
        }
#endif
        if (!frame.payload || (frame.payloadSize != 4 && frame.payloadSize != 12)) {
            ++stats_.malformed;
            return;
        }
        if ((frame.payload[1] | frame.payload[2] | frame.payload[3]) != 0) {
            ++stats_.malformed;
            return;
        }
        const uint8_t reason = frame.payload[0];
        if (reason < uint8_t(Refusal::Full) || reason > uint8_t(Refusal::EncryptionRequired)) {
            ++stats_.malformed;
            return;
        }
        uint64_t serverTime = 0;
        if (reason == uint8_t(Refusal::Clock)) {
            if (frame.payloadSize != 12) {
                ++stats_.malformed;
                return;
            }
            serverTime = readLE(frame.payload + 4, 8);
        } else {
            if (frame.payloadSize != 4) {
                ++stats_.malformed;
                return;
            }
        }
        lastRefusal_ = Refusal(reason);
        refuseServerTime_ = serverTime;
        ++stats_.refuseAccepted;
    }

    void onData(const Address& from, const uint8_t* data, size_t size, const seal::Frame& frame, uint64_t now) {
        ++stats_.data;
        if (state_ != State::Live) {
            ++stats_.unexpectedData;
            return;
        }
        if (expireLiveIfNeeded(now)) {
            ++stats_.unexpectedData;
            return;
        }
#ifdef MUTANT_CLIENT_DATA_REPLAY
        // The mutant clears the replay window before opening, accepting replayed DATA.
        session_.replay.reset();
#endif
        seal::Buffer inner;
        const session::Error opened = session::open(session_, data, size, inner);
#ifdef MUTANT_CLIENT_DATA_AUTH
        if (opened != session::Error::None) {
            ++stats_.authFailed;
            if (frame.payload && frame.payloadSize) {
                ++stats_.delivered;
                stats_.deliveredBytes += frame.payloadSize;
                if (deliver_) deliver_(from, frame.payload, frame.payloadSize);
            }
            return;
        }
#else
        (void)frame;
        if (opened != session::Error::None) {
            switch (opened) {
            case session::Error::Index: ++stats_.wrongIndex; break;
            case session::Error::Replay: ++stats_.replay; break;
            case session::Error::Auth: ++stats_.authFailed; break;
            default: ++stats_.badData; break;
            }
            return;
        }
#endif
#ifndef MUTANT_CLIENT_INNER_ENVELOPE
        if (config_.requireBroadcastInner &&
            broadcast::versionOf(inner.data(), inner.size()) != broadcast::Version) {
            ++stats_.badInner;
            return;
        }
#endif
        lastReceivedAt_ = now;
        ++stats_.delivered;
        stats_.deliveredBytes += inner.size();
        if (deliver_) deliver_(from, inner.data(), inner.size());
    }

    void clearPending() {
        pendingHandshake_ = keyschedule::Handshake{};
        pendingEphemeral_ = keyschedule::Secret{};
        pendingIndex_ = 0;
        lastInitAt_ = 0;
        pendingSince_ = 0;
#ifdef MUTANT_CLIENT_RETRY_FRESH
        lastInitFrame_.clear();
#endif
    }

    void clearSession() {
        if (session_.ready && session_.localIndex != 0) lastIndex_ = session_.localIndex;
        session_ = session::Session{};
        handshake::wipe(serverP2_);
        haveP2_ = false;
        establishedAt_ = 0;
        lastReceivedAt_ = 0;
        sessionExpiryAt_ = 0;
        haveLifetime_ = false;
    }

    void clearAll() {
        clearPending();
        clearSession();
    }

    Config config_;
    Hooks hooks_;
    Send send_;
    Deliver deliver_;
    State state_ = State::Idle;
    keyschedule::Handshake pendingHandshake_;
    keyschedule::Secret pendingEphemeral_;
    uint32_t pendingIndex_ = 0;
    uint32_t lastIndex_ = 0;
    uint32_t initAttempts_ = 0;
    uint64_t pendingSince_ = 0;
    uint64_t lastInitAt_ = 0;
#ifdef MUTANT_CLIENT_RETRY_FRESH
    seal::Buffer lastInitFrame_;
#endif
    session::Session session_;
    handshake::P2 serverP2_{};
    bool haveP2_ = false;
    uint64_t establishedAt_ = 0;
    uint64_t lastReceivedAt_ = 0;
    uint64_t sessionExpiryAt_ = 0;
    bool haveLifetime_ = false;
    Refusal lastRefusal_ = Refusal::None;
    uint64_t refuseServerTime_ = 0;
    Stats stats_;
};
}  // namespace ds::sealed_client
