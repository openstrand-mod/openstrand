// The real loopback UDP fixture for the opt-in version 4 sealed transport: two paired SealedBroadcast clients (the
// integrated core client and its broadcast adapter) and a plaintext version 2 client reach one in-process relay over
// actual loopback sockets, through the same Relay + SealedRelay wiring a server owner would select (no production
// config flag exists). The server key pair, P1 token and every client index/ephemeral key are generated fresh for this
// run; the credential validator and P2 trust are injected explicitly by the test and accept only these synthetic test
// values. The assertions cover the handshake, sealed presence relayed both ways, diagnostics, bounded wall-clock
// timeouts, and the legacy plaintext V2 listener on the same relay and socket.
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include "sealed.h"
#include "sealed_test_util.h"
#include "../core/core.h"
#include "../core/sealed_broadcast.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#define TEST_LABEL "sealed-socket"
#include "../common/test_support.h"

namespace dp = ds::dispatch;
namespace sl = ds::seal;
namespace ks = ds::keyschedule;
namespace hs = ds::handshake;
namespace bc = ds::broadcast;
namespace sc = ds::sealed_client;
using ds::relay::Buffer;
using sealedtest::Key;
using sealedtest::KeySize;
using world::Relay;
using world::RelayAddress;
using world::RelayConfig;

#ifdef _WIN32
using Socket = SOCKET;
using SocketLength = int;
constexpr Socket InvalidSocket = INVALID_SOCKET;

class SocketRuntime {
public:
    SocketRuntime() {
        WSADATA data{};
        const int error = WSAStartup(MAKEWORD(2, 2), &data);
        if (error) throw std::runtime_error("WSAStartup failed: " + std::to_string(error));
    }
    ~SocketRuntime() { WSACleanup(); }
    SocketRuntime(const SocketRuntime&) = delete;
    SocketRuntime& operator=(const SocketRuntime&) = delete;
};
static int socketError() { return WSAGetLastError(); }
static bool wouldBlock(int error) { return error == WSAEWOULDBLOCK; }
static bool interrupted(int error) { return error == WSAEINTR; }
static void closeSocket(Socket socket) { ::closesocket(socket); }
static bool nonblocking(Socket socket) {
    unsigned long mode = 1;
    return ::ioctlsocket(socket, FIONBIO, &mode) == 0;
}
#else
using Socket = int;
using SocketLength = socklen_t;
constexpr Socket InvalidSocket = -1;

class SocketRuntime {};
static int socketError() { return errno; }
static bool wouldBlock(int error) { return error == EAGAIN || error == EWOULDBLOCK; }
static bool interrupted(int error) { return error == EINTR; }
static void closeSocket(Socket socket) { ::close(socket); }
static bool nonblocking(Socket socket) {
    const int flags = ::fcntl(socket, F_GETFL, 0);
    return flags >= 0 && ::fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
}
#endif

static std::runtime_error socketFailure(const char* operation) {
    return std::runtime_error(std::string("sealed-socket oracle: ") + operation +
                              " (socket error " + std::to_string(socketError()) + ")");
}

// One nonblocking UDP socket on the loopback interface. A zero `connectPort` binds a server socket to an ephemeral
// port; otherwise the socket is connected to 127.0.0.1:`connectPort` and its own ephemeral port is read back.
struct UdpSocket {
    Socket fd = InvalidSocket;
    uint16_t port = 0;

    explicit UdpSocket(uint16_t connectPort) : UdpSocket() {
        fd = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (fd == InvalidSocket) throw socketFailure("socket");
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(connectPort);
        if (connectPort == 0) {
            if (::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0)
                throw socketFailure("bind");
        } else if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0) {
            throw socketFailure("connect");
        }
        SocketLength length = sizeof address;
        if (::getsockname(fd, reinterpret_cast<sockaddr*>(&address), &length) != 0)
            throw socketFailure("getsockname");
        port = ntohs(address.sin_port);
        if (!nonblocking(fd)) throw socketFailure("nonblocking");
    }
    ~UdpSocket() {
        if (fd != InvalidSocket) closeSocket(fd);
    }
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    UdpSocket(UdpSocket&& other) noexcept : fd(other.fd), port(other.port) {
        other.fd = InvalidSocket;
        other.port = 0;
    }
    UdpSocket& operator=(UdpSocket&&) = delete;

    bool sendBytes(const uint8_t* data, size_t size) {
        return ::send(fd, reinterpret_cast<const char*>(data), int(size), 0) == int(size);
    }

private:
    UdpSocket() = default;
};

struct Harness;

// One real client end: its own connected loopback socket, the client object driven over it, and the counters the
// diagnostics print. A sealed end must receive only version 4; a legacy end must receive only version 2 plaintext.
struct Endpoint {
    UdpSocket socket;
    sc::Address server;
    sc::SealedBroadcast* sealed = nullptr;
    bc::Client* legacy = nullptr;
    std::string name;
    std::array<double, 3> position{};
    uint64_t sent = 0, received = 0, sealedDatagrams = 0, plaintextDatagrams = 0;
    uint64_t sendErrors = 0, receiveErrors = 0, wrongSource = 0, unexpectedSealed = 0;

    Endpoint(uint16_t serverPort, sc::Address serverAddress, std::string label)
        : socket(serverPort), server(serverAddress), name(std::move(label)) {}
};

struct Harness {
    UdpSocket serverSocket;
    const uint64_t clockBase = 1700000000000ULL;
    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
    uint64_t rng = 0;
    Key serverSecret{}, serverPublic{}, credentialToken{};
    std::string relayToken = "sealed-socket-group";
    uint64_t serverReceived = 0, serverSent = 0, serverSendErrors = 0, serverReceiveErrors = 0;
    std::set<uint16_t> sealedPorts;   // the sealed clients' sockets: everything they send must be version 4
    uint64_t sealedClientDatagrams = 0, sealedClientPlaintext = 0;
    unsigned validateCalls = 0, acceptedCredentials = 0, refusedCredentials = 0, tokenMatches = 0, tokenMismatches = 0;
    uint64_t lastValidatedPlayer = 0;
    Relay relay;
    world::SealedRelay sealed;

    Harness()
        : serverSocket(0),
          rng(seed()),
          serverSecret(sealedtest::randomKey(rng)),
          serverPublic(ks::publicKey(serverSecret)),
          credentialToken(sealedtest::randomKey(rng)),
          relay(relayConfig(), [this](const RelayAddress& to, const uint8_t* data, size_t size) {
              sendTo(to, data, size);
          }),
          sealed(sealedConfig(), relay, [this](const RelayAddress& to, const uint8_t* data, size_t size) {
              sendTo(to, data, size);
          }) {
        relay.setSealedReceiver([this](const RelayAddress& from, const uint8_t* data, size_t size, uint64_t nowMs) {
            sealed.receive(from, data, size, nowMs);
        });
        relay.setSealedSender([this](uint64_t player, const RelayAddress& to, const uint8_t* data, size_t size) {
            return sealed.send(player, to, data, size);
        });
    }

    static uint64_t seed() {
        std::random_device device;
        uint64_t value = (uint64_t(device()) << 32) ^ device();
        value ^= uint64_t(std::chrono::high_resolution_clock::now().time_since_epoch().count());
        value ^= uint64_t(::getpid()) << 17;
        return value ? value : 0x9e3779b97f4a7c15ULL;
    }

    uint64_t now() const {
        return clockBase + uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                                        std::chrono::steady_clock::now() - started)
                                        .count());
    }

    RelayConfig relayConfig() const {
        RelayConfig c;
        c.token = relayToken;
        c.seed = 1;
        c.maxPlayers = 8;
        c.enterMetres = 150;
        c.leaveMetres = 200;
        c.fullMetres = 30;
        c.intervalMs = 200;
        c.animationMetres = 50;
        c.budget = 1200;
        c.flushMs = 0;   // a FRAME is sent as soon as it is filled; the fixture needs no extra clock step
        c.broadcastRate = 100;
        c.timeoutMs = 10000;
        return c;
    }

    world::SealedConfig sealedConfig() {
        world::SealedConfig c;
        c.dispatch.staticSecret = serverSecret;
        c.dispatch.staticPublic = serverPublic;
        c.dispatch.maxSessions = 8;
        c.dispatch.maxReplayCache = 32;
        c.dispatch.pendingMs = 5000;
        c.dispatch.sessionTimeoutMs = 10000;
        c.dispatch.replayCacheMs = 120000;
        c.dispatch.clockWindowMs = 60000;
        c.dispatch.lifetimeSeconds = 3600;
        c.dispatch.features = 0;
        c.dispatch.protocol = 1;
        c.random = [this](uint8_t* p, size_t n) { sealedtest::fillRandom(rng, p, n); };
        // The explicit injected trust: only these synthetic ids with this run's synthetic 32-byte token may pass P1.
        c.validate = [this](uint64_t id, const std::array<uint8_t, 32>& token) {
            ++validateCalls;
            lastValidatedPlayer = id;
            const bool tokenOk = std::memcmp(token.data(), credentialToken.data(), token.size()) == 0;
            if (tokenOk) ++tokenMatches;
            else ++tokenMismatches;
            const bool allowedId = id == 4100 || id == 4101;
            if (allowedId && tokenOk) {
                ++acceptedCredentials;
                return true;
            }
            ++refusedCredentials;
            return false;
        };
        return c;
    }

    bool sendTo(const RelayAddress& to, const uint8_t* data, size_t size) {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(to.ip);
        address.sin_port = htons(to.port);
        const auto sent = ::sendto(serverSocket.fd, reinterpret_cast<const char*>(data), int(size), 0,
                                   reinterpret_cast<const sockaddr*>(&address), sizeof address);
        if (sent != int(size)) {
            ++serverSendErrors;
            return false;
        }
        ++serverSent;
        return true;
    }

    // All datagrams waiting on the relay socket, routed through Relay::receive, which sends version 4 to the adapter
    // through the opt-in seam and leaves version 2/3 on the legacy paths.
    void pumpServer() {
        std::vector<uint8_t> buffer(std::max(ds::relay::MaxDatagram, sl::MaxDatagram) + 1, 0);
        for (unsigned i = 0; i < 256; ++i) {
            sockaddr_in from{};
            SocketLength length = sizeof from;
            const auto size = ::recvfrom(serverSocket.fd, reinterpret_cast<char*>(buffer.data()), int(buffer.size()), 0,
                                            reinterpret_cast<sockaddr*>(&from), &length);
            if (size < 0) {
                const int error = socketError();
                if (wouldBlock(error)) return;
                if (interrupted(error)) continue;
                ++serverReceiveErrors;
                return;
            }
            if (from.sin_family != AF_INET) continue;
            ++serverReceived;
            const uint16_t sourcePort = ntohs(from.sin_port);
            if (sealedPorts.count(sourcePort)) {
                ++sealedClientDatagrams;
                if (!world::isSealed(buffer.data(), size_t(size))) ++sealedClientPlaintext;
            }
            relay.receive(RelayAddress{ntohl(from.sin_addr.s_addr), sourcePort}, buffer.data(), size_t(size), now());
        }
    }
};

// Client sockets hold only the datagrams the relay addressed to them. A sealed end gets only version 4; a plaintext
// leak is counted (and the client still gets it, so its own plaintextRefused counter diagnoses it), and vice versa for
// the legacy end.
static void pumpEndpoint(Harness& h, Endpoint& endpoint) {
    std::vector<uint8_t> buffer(std::max(ds::relay::MaxDatagram, sl::MaxDatagram) + 1, 0);
    for (unsigned i = 0; i < 256; ++i) {
        sockaddr_in from{};
        SocketLength length = sizeof from;
        const auto size = ::recvfrom(endpoint.socket.fd, reinterpret_cast<char*>(buffer.data()), int(buffer.size()), 0,
                                        reinterpret_cast<sockaddr*>(&from), &length);
        if (size < 0) {
            const int error = socketError();
            if (wouldBlock(error)) return;
            if (interrupted(error)) continue;
            ++endpoint.receiveErrors;
            return;
        }
        if (from.sin_family != AF_INET) continue;
        ++endpoint.received;
        const sc::Address source{ntohl(from.sin_addr.s_addr), ntohs(from.sin_port)};
        if (!(source == endpoint.server)) {
            ++endpoint.wrongSource;
            continue;
        }
        const bool isSealed = world::isSealed(buffer.data(), size_t(size));
        if (isSealed) ++endpoint.sealedDatagrams;
        else ++endpoint.plaintextDatagrams;
        if (endpoint.sealed) {
            endpoint.sealed->receive(source, buffer.data(), size_t(size));
        } else if (isSealed) {
            ++endpoint.unexpectedSealed;   // never hand a version 4 datagram to the legacy client
        } else {
            endpoint.legacy->receive(buffer.data(), size_t(size), h.now());
        }
    }
}

// Drives every client and the relay over bounded wall-clock time, delivering on the real sockets. Returns true once
// `done` holds (checked after each round), and false at the deadline so a missing datagram cannot hang the suite.
static bool pumpUntil(Harness& h, const std::vector<Endpoint*>& endpoints, uint32_t timeoutMs,
                      const std::function<bool()>& done) {
    const uint64_t deadline = h.now() + timeoutMs;
    uint64_t nextServerTick = h.now();
    while (true) {
        const uint64_t time = h.now();
        for (Endpoint* endpoint : endpoints) {
            if (endpoint->sealed) {
                endpoint->sealed->broadcast().setLocal(sealedtest::standing(endpoint->position), true, false, time,
                                                       false);
                endpoint->sealed->tick();
            } else if (endpoint->legacy) {
                endpoint->legacy->setPosition(endpoint->position, 1);
                endpoint->legacy->setLocal(sealedtest::standing(endpoint->position), true, false, time, false);
                endpoint->legacy->tick(time);
            }
        }
        h.pumpServer();
        for (Endpoint* endpoint : endpoints) pumpEndpoint(h, *endpoint);
        h.relay.flush(h.now());
        if (time >= nextServerTick) {
            h.relay.tick(time);
            h.sealed.tick(time);
            nextServerTick = time + 50;
        }
        if (done()) return true;
        if (time >= deadline) return done();

        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(h.serverSocket.fd, &readable);
        int descriptorCount = 0;
#ifndef _WIN32
        descriptorCount = h.serverSocket.fd + 1;
#endif
        for (Endpoint* endpoint : endpoints) {
            FD_SET(endpoint->socket.fd, &readable);
#ifndef _WIN32
            descriptorCount = std::max(descriptorCount, endpoint->socket.fd + 1);
#endif
        }
        timeval wait{0, 5000};   // 5 ms: bounded wake-up, not a spin
        const int ready = ::select(descriptorCount, &readable, nullptr, nullptr, &wait);
        if (ready < 0 && !interrupted(socketError())) return done();
    }
}

static void printEndpoint(const Endpoint& endpoint, uint64_t nowMs) {
    if (endpoint.sealed) {
        const sc::Stats& s = endpoint.sealed->stats();
        const bc::Counters& b = endpoint.sealed->broadcast().counters();
        std::fprintf(stderr,
                     "  %s (sealed id %llu): state=%u live=%d online=%d nearby=%zu | wire in=%llu sealed=%llu "
                     "plaintext=%llu sent=%llu send_errors=%llu | transport established=%llu delivered=%llu "
                     "data=%llu plaintext_refused=%llu replay=%llu auth_failed=%llu session_expired=%llu | "
                     "broadcast published=%llu entries=%llu accepted=%llu live_peers=%zu\n",
                     endpoint.name.c_str(), (unsigned long long)endpoint.sealed->transport().playerId(),
                     unsigned(endpoint.sealed->state()), int(endpoint.sealed->isLive()),
                     int(endpoint.sealed->online()), endpoint.sealed->broadcast().nearby().size(),
                     (unsigned long long)endpoint.received, (unsigned long long)endpoint.sealedDatagrams,
                     (unsigned long long)endpoint.plaintextDatagrams, (unsigned long long)endpoint.sent,
                     (unsigned long long)endpoint.sendErrors, (unsigned long long)s.established,
                     (unsigned long long)s.delivered, (unsigned long long)s.data,
                     (unsigned long long)s.plaintextRefused, (unsigned long long)s.replay,
                     (unsigned long long)s.authFailed, (unsigned long long)s.sessionExpired,
                     (unsigned long long)b.published, (unsigned long long)b.entries, (unsigned long long)b.accepted,
                     (size_t)std::count_if(endpoint.sealed->broadcast().nearby().begin(),
                                           endpoint.sealed->broadcast().nearby().end(),
                                           [&](const auto& entry) {
                                               return endpoint.sealed->broadcast().live(entry.first, nowMs);
                                           }));
    } else {
        const bc::Counters& b = endpoint.legacy->counters();
        std::fprintf(stderr,
                     "  %s (plaintext id %llu): online=%d nearby=%zu | wire in=%llu sealed=%llu plaintext=%llu "
                     "sent=%llu send_errors=%llu | counters sent=%llu received=%llu published=%llu entries=%llu "
                     "accepted=%llu malformed=%llu\n",
                     endpoint.name.c_str(), (unsigned long long)endpoint.legacy->id(),
                     int(endpoint.legacy->online()), endpoint.legacy->nearby().size(),
                     (unsigned long long)endpoint.received, (unsigned long long)endpoint.sealedDatagrams,
                     (unsigned long long)endpoint.plaintextDatagrams, (unsigned long long)endpoint.sent,
                     (unsigned long long)endpoint.sendErrors, (unsigned long long)b.sent,
                     (unsigned long long)b.received, (unsigned long long)b.published,
                     (unsigned long long)b.entries, (unsigned long long)b.accepted,
                     (unsigned long long)b.malformed);
    }
}

static void printDiagnostics(const Harness& h, const std::vector<Endpoint*>& endpoints) {
    const auto& r = h.relay.stats();
    const auto& d = h.sealed.dispatchStats();
    std::fprintf(stderr,
                 "sealed-socket diagnostics: server=127.0.0.1:%u datagrams in=%llu out=%llu send_errors=%llu "
                 "receive_errors=%llu sealed_client_datagrams=%llu sealed_client_plaintext=%llu | credentials "
                 "validate=%u accepted=%u refused=%u token_matches=%u token_mismatches=%u last_player=%llu\n",
                 unsigned(h.serverSocket.port), (unsigned long long)h.serverReceived,
                 (unsigned long long)h.serverSent, (unsigned long long)h.serverSendErrors,
                 (unsigned long long)h.serverReceiveErrors, (unsigned long long)h.sealedClientDatagrams,
                 (unsigned long long)h.sealedClientPlaintext, h.validateCalls, h.acceptedCredentials,
                 h.refusedCredentials, h.tokenMatches, h.tokenMismatches,
                 (unsigned long long)h.lastValidatedPlayer);
    std::fprintf(stderr,
                 "  relay: players=%zu received=%llu sealed_received=%llu sealed_spoofed=%llu sealed_dropped=%llu "
                 "sealed_plaintext=%llu published=%llu entries=%llu frames=%llu malformed=%llu bad_token=%llu "
                 "refused=%llu\n",
                 h.relay.players(), (unsigned long long)r.received, (unsigned long long)r.sealedReceived,
                 (unsigned long long)r.sealedSpoofed, (unsigned long long)r.sealedDropped,
                 (unsigned long long)r.sealedPlaintext, (unsigned long long)r.published,
                 (unsigned long long)r.entries, (unsigned long long)r.frames, (unsigned long long)r.malformed,
                 (unsigned long long)r.badToken, (unsigned long long)r.refused);
    std::fprintf(stderr,
                 "  adapter: sessions=%zu live=%zu delivered=%llu | dispatch init=%llu data=%llu bad_token=%llu "
                 "pending=%llu established=%llu delivered=%llu outbound=%llu\n",
                 h.sealed.sessions(), h.sealed.live(), (unsigned long long)h.sealed.stats().delivered,
                 (unsigned long long)d.init, (unsigned long long)d.data, (unsigned long long)d.badToken,
                 (unsigned long long)d.pending, (unsigned long long)d.established, (unsigned long long)d.delivered,
                 (unsigned long long)d.outbound);
    for (const Endpoint* endpoint : endpoints) printEndpoint(*endpoint, h.now());
}

static bool carries(const std::map<uint64_t, std::string>& nearby, uint64_t id) {
    return nearby.find(id) != nearby.end();
}

int main() {
    try {
        [[maybe_unused]] SocketRuntime sockets;
        Harness h;
        const sc::Address serverAddress{0x7f000001u, h.serverSocket.port};
        const bc::BuildId build = sealedtest::buildFrom(0x5a);

        const uint64_t aliceId = 4100, bobId = 4101, legacyId = 5200;
        Endpoint alice(h.serverSocket.port, serverAddress, "alice");
        Endpoint bob(h.serverSocket.port, serverAddress, "bob");
        Endpoint legacy(h.serverSocket.port, serverAddress, "legacy");
        alice.position = {10, 0, 10};
        bob.position = {12, 0, 10};
        legacy.position = {11, 0, 10};
        h.sealedPorts.insert(alice.socket.port);
        h.sealedPorts.insert(bob.socket.port);

        uint64_t aliceRng = Harness::seed() ^ 0x1111111111111111ULL;
        uint64_t bobRng = Harness::seed() ^ 0x2222222222222222ULL;
        unsigned aliceP2 = 0, bobP2 = 0;
        bool aliceP2Ok = true, bobP2Ok = true;

        auto hooks = [&h](uint64_t& randomState, unsigned& p2Calls, bool& p2Ok) {
            sc::Hooks injected{
                [&h] { return h.now(); },
                [&randomState](uint8_t* p, size_t n) { sealedtest::fillRandom(randomState, p, n); },
                [&h](sc::KeyMaterial& material) {
                    material.serverStaticPublic = h.serverPublic;
                    std::memcpy(material.token.data(), h.credentialToken.data(), material.token.size());
                    return true;
                },
                [&p2Calls, &p2Ok](const hs::P2& p2) {
                    ++p2Calls;
                    return p2Ok && p2.protocol == 1 && p2.serverIndex != 0;
                }};
            return injected;
        };

        sealedtest::PairedConfig aliceConfig;
        aliceConfig.peer = serverAddress;
        aliceConfig.playerId = aliceId;
        aliceConfig.nickname = "Alice";
        aliceConfig.gameBuild = 13300582;
        aliceConfig.build = build;
        aliceConfig.retryMs = 150;
        aliceConfig.maxInitRetries = 8;
        aliceConfig.pendingTimeoutMs = 2000;
        aliceConfig.sessionTimeoutMs = 7000;
        aliceConfig.helloMs = 100;
        aliceConfig.silentMs = 3000;
        aliceConfig.delayMs = 50;
        sealedtest::PairedConfig bobConfig = aliceConfig;
        bobConfig.playerId = bobId;
        bobConfig.nickname = "Bob";

        auto aliceClient = sealedtest::makePeer(
            aliceConfig, hooks(aliceRng, aliceP2, aliceP2Ok),
            [&alice, &serverAddress](const sc::Address& to, const uint8_t* data, size_t size) {
                if (!(to == serverAddress)) return;
                ++alice.sent;
                if (!alice.socket.sendBytes(data, size)) ++alice.sendErrors;
            });
        auto bobClient = sealedtest::makePeer(
            bobConfig, hooks(bobRng, bobP2, bobP2Ok),
            [&bob, &serverAddress](const sc::Address& to, const uint8_t* data, size_t size) {
                if (!(to == serverAddress)) return;
                ++bob.sent;
                if (!bob.socket.sendBytes(data, size)) ++bob.sendErrors;
            });
        alice.sealed = aliceClient.get();
        bob.sealed = bobClient.get();
        alice.sealed->broadcast().setPosition(alice.position, 1);
        bob.sealed->broadcast().setPosition(bob.position, 1);
        // Mode-owned traffic before the sealed session is live must be held (never sent plaintext): tick the inner
        // broadcast client once now, before start(). With the real adapter this emits nothing.
        alice.sealed->broadcast().tick(h.now());
        bob.sealed->broadcast().tick(h.now());
        CHECK(alice.sent == 0 && bob.sent == 0);

        bc::ClientConfig legacyConfig;
        legacyConfig.id = legacyId;
        legacyConfig.token = h.relayToken;
        legacyConfig.nickname = "Legacy";
        legacyConfig.game = 13300582;
        legacyConfig.build = build;
        legacyConfig.helloMs = 100;
        legacyConfig.silentMs = 3000;
        legacyConfig.delayMs = 50;
        auto legacyClient = std::make_unique<bc::Client>(legacyConfig, [&legacy](const uint8_t* data, size_t size) {
            ++legacy.sent;
            if (!legacy.socket.sendBytes(data, size)) ++legacy.sendErrors;
        });
        legacy.legacy = legacyClient.get();
        legacy.legacy->setPosition(legacy.position, 1);

        REQUIRE(aliceClient->start());
        REQUIRE(bobClient->start());
        std::vector<Endpoint*> endpoints{&alice, &bob, &legacy};

        const bool up = pumpUntil(h, endpoints, 6000, [&] {
            if (!(aliceClient->isLive() && bobClient->isLive())) return false;
            if (!(aliceClient->online() && bobClient->online() && legacyClient->online())) return false;
            if (!carries(aliceClient->broadcast().nearby(), bobId) ||
                !carries(bobClient->broadcast().nearby(), aliceId))
                return false;
            if (!(aliceClient->broadcast().live(bobId, h.now()) && bobClient->broadcast().live(aliceId, h.now())))
                return false;
            // The legacy listener still sees both sealed players (presence relayed out as plaintext version 2), and
            // both sealed players see the legacy player (presence relayed in as sealed version 4).
            if (!carries(legacyClient->nearby(), aliceId) || !carries(legacyClient->nearby(), bobId)) return false;
            if (!carries(aliceClient->broadcast().nearby(), legacyId) ||
                !carries(bobClient->broadcast().nearby(), legacyId))
                return false;
            if (!(aliceClient->broadcast().live(legacyId, h.now()) &&
                  bobClient->broadcast().live(legacyId, h.now())))
                return false;
            return true;
        });
        if (!up) {
            std::fprintf(stderr, "sealed-socket: the bounded 6000 ms fixture deadline passed\n");
            printDiagnostics(h, endpoints);
        }
        REQUIRE(up);

        // Every client wire datagram the sealed ends received is version 4, every legacy one plaintext, and every
        // server-to-client datagram came from the relay's address.
        for (Endpoint* endpoint : endpoints) {
            CHECK(endpoint->wrongSource == 0);
            CHECK(endpoint->sendErrors == 0);
            CHECK(endpoint->receiveErrors == 0);
        }
        CHECK(alice.plaintextDatagrams == 0 && bob.plaintextDatagrams == 0);
        CHECK(legacy.sealedDatagrams == 0 && legacy.unexpectedSealed == 0);
        CHECK(h.sealedClientPlaintext == 0 && h.sealedClientDatagrams > 0);
        CHECK(alice.sealedDatagrams > 0 && bob.sealedDatagrams > 0 && legacy.plaintextDatagrams > 0);
        CHECK(alice.sendErrors == 0 && bob.sendErrors == 0 && legacy.sendErrors == 0);
        CHECK(!alice.sealed->transport().stats().plaintextRefused);
        CHECK(!bob.sealed->transport().stats().plaintextRefused);
        CHECK(alice.sealed->transport().stats().established >= 1);
        CHECK(bob.sealed->transport().stats().established >= 1);
        CHECK(alice.sealed->transport().stats().delivered > 0);
        CHECK(bob.sealed->transport().stats().delivered > 0);
        CHECK(aliceP2 >= 1 && bobP2 >= 1);
        CHECK(h.acceptedCredentials >= 2);
        CHECK(h.tokenMatches >= 2 && h.tokenMismatches == 0);
        CHECK(h.sealed.sessions() >= 2);
        CHECK(h.sealed.live() >= 2);
        CHECK(h.relay.players() >= 3);
        CHECK(h.relay.stats().sealedReceived > 0);
        CHECK(h.relay.stats().sealedPlaintext == 0);
        CHECK(h.relay.stats().published > 0);
        CHECK(h.serverSendErrors == 0 && h.serverReceiveErrors == 0);
        CHECK(h.relay.stats().sealedDropped == 0);

        // The injected trust also refuses: a third sealed peer with a different synthetic id and a mismatched P1 token
        // never gets past Pending, while the two accepted peers stay live.
        uint64_t rejectedRng = Harness::seed() ^ 0x3333333333333333ULL;
        unsigned rejectedP2 = 0;
        bool rejectedP2Ok = true;
        sealedtest::PairedConfig rejectedConfig = aliceConfig;
        rejectedConfig.playerId = 4102;
        rejectedConfig.nickname = "Rejected";
        rejectedConfig.pendingTimeoutMs = 1200;
        sc::Hooks rejectedHooks{
            [&h] { return h.now(); },
            [&rejectedRng](uint8_t* p, size_t n) { sealedtest::fillRandom(rejectedRng, p, n); },
            [&h](sc::KeyMaterial& material) {
                material.serverStaticPublic = h.serverPublic;
                std::memcpy(material.token.data(), h.credentialToken.data(), material.token.size());
                material.token[0] ^= 0xff;   // deliberately not this run's credential
                return true;
            },
            [&rejectedP2, &rejectedP2Ok](const hs::P2& p2) {
                ++rejectedP2;
                return rejectedP2Ok && p2.protocol == 1;
            }};
        Endpoint rejected(h.serverSocket.port, serverAddress, "rejected");
        rejected.position = {10, 0, 10};
        h.sealedPorts.insert(rejected.socket.port);
        auto rejectedClient = sealedtest::makePeer(
            rejectedConfig, std::move(rejectedHooks),
            [&rejected, &serverAddress](const sc::Address& to, const uint8_t* data, size_t size) {
                if (!(to == serverAddress)) return;
                ++rejected.sent;
                if (!rejected.socket.sendBytes(data, size)) ++rejected.sendErrors;
            });
        rejected.sealed = rejectedClient.get();
        rejected.sealed->broadcast().setPosition(rejected.position, 1);
        REQUIRE(rejectedClient->start());
        const unsigned refusedBefore = h.refusedCredentials;
        const unsigned mismatchesBefore = h.tokenMismatches;
        std::vector<Endpoint*> refusedEndpoints{&alice, &bob, &legacy, &rejected};
        const bool stayedOut = !pumpUntil(h, refusedEndpoints, 900, [&] {
            return rejectedClient->isLive() || rejectedClient->online();
        });
        CHECK(stayedOut);
        CHECK(!rejectedClient->isLive() && !rejectedClient->online());
        CHECK(h.refusedCredentials > refusedBefore);
        CHECK(h.tokenMismatches > mismatchesBefore);
        CHECK(h.sealedClientPlaintext == 0);   // the refused peer never fell back to plaintext either
        CHECK(aliceClient->isLive() && bobClient->isLive());   // the refused attempt did not disturb accepted peers
        rejectedClient->close();

        // Close the two accepted peers cleanly over the real sockets: a sealed BYE removes them and the legacy listener
        // hears their LEAVE. This is a bounded best-effort drain; the transport close() itself is already checked by the
        // in-memory client suite.
        aliceClient->close();
        bobClient->close();
        pumpUntil(h, endpoints, 1000, [] { return false; });
        CHECK(!h.relay.known(aliceId) && !h.relay.known(bobId));
        CHECK(!legacyClient->nearby().count(aliceId) && !legacyClient->nearby().count(bobId));

        printDiagnostics(h, endpoints);
        if (failures) {
            std::fprintf(stderr, "sealed socket fixture failed: %u\n", failures);
            return 1;
        }
        std::puts("sealed socket fixture passed: two sealed peers established and relayed presence over loopback UDP; "
                  "the legacy plaintext listener still served a third peer on the same relay and socket");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "sealed socket fixture failed: %s\n", e.what());
        return 1;
    }
}
