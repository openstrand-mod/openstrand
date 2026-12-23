#pragma once
// Outbound network policy for a modded instance: the legal and fairness gate.
//
// Death Stranding's online features (the Social Strand System) put one player's structures, signs and likes into
// other players' worlds through the publisher's servers. A modded client, especially one whose memory the co-op mod
// writes (puppets, shared cargo), must never talk to that service: it could upload state the unmodified game could
// not produce, into worlds of people who did not opt in. So an instance under the proxy may reach only loopback and
// the co-op peers its owner listed; every other destination, host name lookup and WinHTTP connection is refused, as
// if the PC had no internet. `log_only` records the same verdicts without refusing, for discovery runs only.
//
// One exception, by the owner's decision (docs/design/epic.md): the Epic Games Store executable signs in to Epic
// Online Services inside the game process (the Steam copy's sign-in runs in the Steam client, outside it), and does not
// start without that sign-in. On that executable only, the host names of store_signin_hosts() pass, and so do the
// addresses the resolver returned for them. The list is compiled in: no environment variable or config extends it.
// The Xbox app's executable likewise reaches Xbox Live by name (the owner's decision, 2026-12-17): any host name under
// xboxlive.com (store_signin_suffix), on that executable only.
// The game's own online service stays refused on every copy, unless the player asked for it for himself (`service`, the launcher's ticket;
// docs/design/online-coop.md): then its hosts pass by name, and every request to them is read first (game_service.h).
//
// Pure code (no Windows headers): redirect.cpp converts sockaddr/host arguments and calls these.
#include <cstdint>
#include <string>
#include <vector>

namespace redirect {
enum class NetMode { enforce, log_only };
// The store whose sign-in the running executable makes itself: none (the Steam ds.exe, or anything unknown), Epic or
// the Xbox app.
enum class Store { none, epic, xbox };
// Windows address family values (AF_INET, AF_INET6), so the classifier tests run on Linux.
constexpr int kAfInet = 2, kAfInet6 = 23;
struct Endpoint {
    int family = 0;
    uint8_t addr[16] = {}; // network byte order as in sockaddr: 4 bytes for IPv4, 16 for IPv6
};
struct NetPolicy {
    NetMode mode = NetMode::enforce;
    std::vector<uint32_t> peers; // IPv4 unicast addresses, host byte order (a.b.c.d == a<<24|b<<16|c<<8|d)
    Store store = Store::none;   // set from the executable's PE header (store_of), never from the environment
    std::vector<Endpoint> store_endpoints; // learned: what the resolver returned for a store sign-in host
    bool service = false;        // the game's own online service is on for this player (game_service.h Access::open)
};
// The executable's store from its PE header (TimeDateStamp, SizeOfImage; mod/build_stamps.h).
Store store_of(uint32_t stamp, uint32_t imageSize);
// The one list of host names a store's executable may reach for its sign-in and ownership check: exact names, no
// wildcards. Empty for Store::none.
const std::vector<std::wstring>& store_signin_hosts(Store);
// The one domain a store's executable may reach any host of, with its leading dot (".xboxlive.com" for the Xbox app);
// empty for the others.
const std::wstring& store_signin_suffix(Store);
// A resolver answered `host`: when the host is on the store's list, its addresses are kept (at most 64) and a
// connection to them is then a store verdict. Anything else learns nothing.
void learn_store_addresses(NetPolicy&, const std::wstring& host, const std::vector<Endpoint>& answer);
// local: loopback (127.0.0.0/8, ::1, ::ffff:127.x.y.z). peer: an owner-listed co-op peer.
// passive: no destination at all (a resolver asked for the wildcard address to bind). store: the executable's own
// store sign-in (above). service: the game's own online service, when the player turned it on. deny: everything else.
enum class NetVerdict { local, peer, passive, store, service, deny };
NetVerdict classify_endpoint(const NetPolicy&, const Endpoint&);
// A host name given to a resolver, a connect-by-name call or WinHTTP. Only "localhost", numeric loopback or peer
// addresses and, on a store's executable, the names of its list pass. Anything not understood (other names, shorthand or hex IPv4, other IPv6) is denied: the safe side.
NetVerdict classify_host(const NetPolicy&, const std::wstring& host);
// Strict dotted quad: four decimal parts 0..255, no leading zeros, nothing else.
bool parse_ipv4(const std::wstring&, uint32_t& out);
// "a.b.c.d|e.f.g.h"; empty items dropped. False for a malformed address, loopback (always allowed anyway),
// the unspecified, broadcast or a multicast address, or more than 16 peers.
bool parse_net_peers(const std::wstring& text, std::vector<uint32_t>& out);
// "enforce" or "log-only".
bool parse_net_mode(const std::wstring&, NetMode& out);
// True when the call must fail: a deny verdict under enforce.
bool net_refuses(const NetPolicy&, NetVerdict);
// The mod's config names the players' own server (`server`, host byte order). Under enforce the policy must reach it:
// loopback, or an address the owner listed as a peer. False means the config and the peer list disagree, and the copy
// must not start as if it could reach that server (the mod config never widens the list).
bool net_reaches(const NetPolicy&, uint32_t address);
const wchar_t* verdict_name(NetVerdict);
}
