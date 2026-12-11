#pragma once
// Opt-in broadcast adapter over core/sealed_client.h and core/broadcast_client.h, without sockets or game code.
// Wraps one mode-owned ds::broadcast::Client so every outbound broadcast datagram (HELLO, PUBLISH, STATE, FETCH,
// FIGHT, SIGNAL, STEER, ACT, SHOT, SOUND, DRIVE, BYE, ...) goes strictly through ds::sealed_client::Client::sendInner
// and every inbound version 4 DATA payload authenticated by the client transport is delivered to
// ds::broadcast::Client::receive.
//
// Exact boundary of this adapter:
//   - No plaintext fallback on either side: outbound mode traffic emitted before the session is Live or after it
//     expires/closes is dropped by sealed_client::Client::sendInner, and inbound plaintext version 2 broadcast
//     datagrams are refused by sealed_client::Client::receive and never reach ds::broadcast::Client.
//   - Player id binding: broadcastConfig.id must match transportConfig.playerId, so the inner broadcast client can
//     never emit a HELLO/PUBLISH/BYE naming another player id than the handshake authenticated.
//   - No policy, no release flag and no default wiring: callers opt in explicitly with injected clock, random, key
//     source, P2 validator and wire send hook.
#include "broadcast_client.h"
#include "sealed_client.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <utility>

namespace ds::sealed_client {
class SealedBroadcast {
public:
    SealedBroadcast(Config transportConfig,
                    Hooks hooks,
                    Client::Send send,
                    broadcast::ClientConfig broadcastConfig)
        : clock_(hooks.now),
#ifdef MUTANT_SBCAST_PLAINTEXT_FALLBACK
          rawSend_(send),
#endif
          transport_(validateIds(transportConfig, broadcastConfig),
                     std::move(hooks),
                     std::move(send),
                     [this](const Address&, const uint8_t* data, size_t size) {
                         broadcast_.receive(data, size, clock_());
                     }),
          broadcast_(std::move(broadcastConfig), makeInnerSender()) {}

    SealedBroadcast(const SealedBroadcast&) = delete;
    SealedBroadcast& operator=(const SealedBroadcast&) = delete;
    SealedBroadcast(SealedBroadcast&&) = delete;
    SealedBroadcast& operator=(SealedBroadcast&&) = delete;

    // Start the version 4 handshake. Mode-owned broadcast traffic is held until the session is Live.
    bool start() { return transport_.start(); }

    // Drive handshake retries, session expiry and (once established) the mode-owned broadcast client on the injected
    // clock. Once ever live, ticking continues after transport expiry so broadcast::Client observes silence cleanly
    // while any outbound datagrams are dropped without plaintext fallback.
    void tick() {
        const uint64_t now = clock_();
        transport_.tick();
        if (transport_.isLive()) {
            everLive_ = true;
            broadcast_.tick(now);
        } else if (everLive_) {
            broadcast_.tick(now);
        }
    }

    // Feed one inbound wire datagram. Enforces peer address, version 4 framing, replay and authentication.
    void receive(const Address& from, const uint8_t* data, size_t size) {
#ifdef MUTANT_SBCAST_PLAINTEXT_RECV
        // The mutant passes plaintext version 2 broadcast datagrams directly to broadcast_.receive().
        if (from == transport_.peer() && data != nullptr && broadcast::versionOf(data, size) == broadcast::Version) {
            broadcast_.receive(data, size, clock_());
            return;
        }
#endif
        transport_.receive(from, data, size);
    }

    // Gracefully send a sealed BYE when live, then close and wipe the sealed session.
    void close() {
        if (transport_.isLive() && broadcast_.online()) broadcast_.bye();
        transport_.close();
    }

    Client& transport() { return transport_; }
    const Client& transport() const { return transport_; }
    broadcast::Client& broadcast() { return broadcast_; }
    const broadcast::Client& broadcast() const { return broadcast_; }
    bool isLive() const { return transport_.isLive(); }
    bool online() const { return transport_.isLive() && broadcast_.online(); }
    State state() const { return transport_.state(); }
    const Stats& stats() const { return transport_.stats(); }

private:
    static Config validateIds(Config transportConfig, const broadcast::ClientConfig& broadcastConfig) {
#ifndef MUTANT_SBCAST_ID_MISMATCH
        if (broadcastConfig.id != transportConfig.playerId)
            throw std::invalid_argument("sealed_broadcast: player id mismatch");
#else
        (void)broadcastConfig;
#endif
        transportConfig.requireBroadcastInner = true;
        return transportConfig;
    }

    broadcast::Client::Send makeInnerSender() {
#ifdef MUTANT_SBCAST_PLAINTEXT_FALLBACK
        // The mutant falls back to the raw wire sink in plaintext when the sealed transport is not live.
        return [this](const uint8_t* data, size_t size) {
            if (!transport_.sendInner(data, size) && data && size) rawSend_(transport_.peer(), data, size);
        };
#else
        return transport_.innerSender();
#endif
    }

    std::function<uint64_t()> clock_;
#ifdef MUTANT_SBCAST_PLAINTEXT_FALLBACK
    Client::Send rawSend_;
#endif
    Client transport_;
    broadcast::Client broadcast_;
    bool everLive_ = false;
};
}  // namespace ds::sealed_client
