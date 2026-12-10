#pragma once
// The opt-in server-side adapter between the version 4 sealed transport (core/dispatch.h) and the relay core
// (relay.h). It is the one wiring step between the socket-free dispatcher and the relay's player slots: a version 4
// INIT is answered by the dispatcher's REPLY/REFUSE, and a version 4 DATA that the dispatcher authenticates is handed to
// Relay::receiveSealed with the player id the handshake proved and the source address reported with the delivery.
//
// Exact boundary of this step (not a secure relay yet):
//   - Inbound and, when the caller wires the relay's outbound seam, outbound. Relay::setSealedSender asks this adapter
//     to seal every response to a slot bound by an authenticated session; send() uses that session's s2c key and next
//     counter through the dispatcher, and returns false without sending when the session is missing/expired, the
//     target is not the address its first authenticated DATA came from, or the payload cannot be sealed. A false must
//     be dropped: the relay never falls back to plaintext for a sealed slot (WELCOME, FRAME, ROSTER, SHARE, a relay
//     refusal, ...). The dispatcher's own handshake REPLY/REFUSE frames are not relay responses and keep their
//     envelope. No server default constructs this adapter, no command line selects it and no key is distributed, so
//     nothing in the shipped server advertises secure relay traffic.
//   - No policy. The static key pair, credential validator, clock and randomness are supplied by the caller, as are the
//     dispatcher's table bounds and timers. It selects no owner trust, invite, encryption policy, build/protocol pinning
//     or roaming rule; a session's first authenticated DATA must be its inner HELLO and any later datagram from another
//     source address is refused by Relay::receiveSealed. The adapter keeps no table of its own: the dispatcher remembers
//     the source address for the outbound check.
//   - Limits are those already present: ds::dispatch::Config's bounded session table and replay cache, one session per
//     player id, the pending/live timers, the envelope's 1..1200-byte inner datagram, and the relay's maxPlayers and
//     broadcastRate. One session maps to one relay player slot by its authenticated id.
// It opens no socket: the caller passes datagrams to receive() and gets the dispatcher's REPLY/REFUSE through `send`.
// A relay owner opts in with Relay::setSealedReceiver([&](...) { sealed.receive(...); }), after which the relay's own
// socket loop routes every version 4 datagram here; serveRelay sets no receiver in this step, because no server default
// selects the adapter.
#include "relay.h"
#include "../core/dispatch.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <utility>
namespace world {
struct SealedConfig {
    ds::dispatch::Config dispatch;                                   // the caller's static keys, table bounds and timers
    std::function<void(uint8_t*, size_t)> random;                    // the server's randomness
    std::function<bool(uint64_t, const std::array<uint8_t, 32>&)> validate;   // the caller's credential policy
};
struct SealedStats {
    uint64_t received = 0;   // datagrams the adapter recognised as version 4
    uint64_t delivered = 0;  // authenticated inner datagrams handed to the relay
    uint64_t noPlayer = 0;   // a delivery without a player id (a dispatcher invariant was broken)
};
// A cheap version 4 check that allocates nothing and reads only the fixed header: true for a sealed datagram and false
// for the version 1 (pairs), 2 (broadcast) and 3 (linked presence) envelopes on the same port. A truncated version 4
// datagram is routed too, so the dispatcher counts it as malformed rather than the relay's older paths.
inline bool isSealed(const uint8_t* data, size_t size) {
    return data != nullptr && size >= 6 && data[0] == 'D' && data[1] == 'S' && data[2] == 'R' && data[3] == '1' &&
           data[4] == uint8_t(ds::seal::Version) && data[5] == uint8_t(ds::seal::Version >> 8);
}
// Owns the version 4 lifecycle over injected hooks and routes its authenticated deliveries to one Relay. Construct it
// only when the caller has keys and a credential validator; no server default does.
class SealedRelay {
public:
    using Send = std::function<void(const RelayAddress&, const uint8_t*, size_t)>;
    SealedRelay(SealedConfig config, Relay& relay, Send send)
        : relay_(relay),
          send_(std::move(send)),
          now_(0),
          dispatch_(std::move(config.dispatch),
                    ds::dispatch::Hooks{[this] { return now_; },
                                        std::move(config.random),
                                        std::move(config.validate)},
                    [this](const ds::dispatch::Address& to, const uint8_t* data, size_t size) {
                        send_(RelayAddress{to.ip, to.port}, data, size);
                    },
                    [this](uint64_t player, const ds::dispatch::Address& from, const uint8_t* data, size_t size) {
                        deliver(player, from, data, size);
                    }) {
        if (!send_) throw std::invalid_argument("sealed: send");
    }
    // The callbacks below capture `this` and the class holds a Relay&; a copy or move would leave those callbacks
    // pointing at the old object. The adapter is constructed in place and never copied or moved.
    SealedRelay(const SealedRelay&) = delete;
    SealedRelay& operator=(const SealedRelay&) = delete;
    SealedRelay(SealedRelay&&) = delete;
    SealedRelay& operator=(SealedRelay&&) = delete;
    // Seal one relay response for the session bound to `playerId` (the dispatcher's s2c key and next counter) and
    // send it through the same transport as the handshake replies. `to` must be the address its first authenticated
    // DATA came from. False means nothing was sent: missing/expired session, another address, or a payload that does
    // not seal. The caller (Relay::setSealedSender) must then drop the response, never send it in plaintext.
    bool send(uint64_t playerId, const RelayAddress& to, const uint8_t* data, size_t size) {
        return dispatch_.sendData(playerId, ds::dispatch::Address{to.ip, to.port}, data, size);
    }
    // True when the datagram is version 4 and was consumed here (even if the dispatcher refused it); false when the
    // caller should continue to the version 3/2 paths. With Relay::setSealedReceiver the relay calls this first, so a
    // version 4 datagram is never parsed as version 3 or 2.
    bool receive(const RelayAddress& from, const uint8_t* data, size_t size, uint64_t nowMs) {
#ifndef MUTANT_SEALED_ADAPTER_ALL
#ifdef MUTANT_SEALED_ADAPTER_VERSION
        // The mutant: any DSR1 header (the version 3 presence envelope too) is taken as sealed.
        if (!(data != nullptr && size >= ds::seal::HeaderSize && data[0] == 'D' && data[1] == 'S' && data[2] == 'R' &&
              data[3] == '1'))
            return false;
#else
        if (!isSealed(data, size)) return false;
#endif
#else
        (void)data;
        (void)size;
#endif
        ++stats_.received;
        now_ = nowMs;
        dispatch_.receive(ds::dispatch::Address{from.ip, from.port}, data, size);
        return true;
    }
    // Expire the dispatcher's pending/live sessions and client keys. Call it a few times a second, like Relay::tick.
    void tick(uint64_t nowMs) {
        now_ = nowMs;
        dispatch_.tick();
    }
    const ds::dispatch::Stats& dispatchStats() const { return dispatch_.stats(); }
    size_t sessions() const { return dispatch_.sessions(); }
    size_t live() const { return dispatch_.live(); }
    const SealedStats& stats() const { return stats_; }

private:
    void deliver(uint64_t player, const ds::dispatch::Address& from, const uint8_t* data, size_t size) {
        ++stats_.delivered;
        if (player == 0) {
            ++stats_.noPlayer;
            return;
        }
        relay_.receiveSealed(player, RelayAddress{from.ip, from.port}, data, size, now_);
    }
    Relay& relay_;
    Send send_;
    uint64_t now_;
    ds::dispatch::Dispatcher dispatch_;
    SealedStats stats_;
};
}  // namespace world
