// Game-free tests for the outbound network policy (network_policy.h). Each MUTANT_NET_* build must fail.
#include "network_policy.h"
#include <cstdio>
#include <cstring>
#include "../common/test_support.h"

using namespace redirect;

static Endpoint v4(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
    Endpoint e; e.family = kAfInet; e.addr[0] = a; e.addr[1] = b; e.addr[2] = c; e.addr[3] = d; return e;
}
static Endpoint v6(const uint8_t (&bytes)[16]) { Endpoint e; e.family = kAfInet6; std::memcpy(e.addr, bytes, 16); return e; }

int main() {
    NetPolicy p;
    CHECK(p.mode == NetMode::enforce); // the default refuses
    CHECK(parse_net_peers(L"192.168.1.20|100.64.0.7", p.peers));
    CHECK(p.peers.size() == 2 && p.peers[0] == 0xc0a80114u);

    // Endpoints: loopback, listed peers, everything else.
    CHECK(classify_endpoint(p, v4(127, 0, 0, 1)) == NetVerdict::local);
    CHECK(classify_endpoint(p, v4(127, 4, 5, 6)) == NetVerdict::local);
    CHECK(classify_endpoint(p, v4(192, 168, 1, 20)) == NetVerdict::peer);
    CHECK(classify_endpoint(p, v4(100, 64, 0, 7)) == NetVerdict::peer);
    CHECK(classify_endpoint(p, v4(192, 168, 1, 21)) == NetVerdict::deny);  // a neighbour on the LAN is not a peer
    CHECK(classify_endpoint(p, v4(192, 0, 2, 1)) == NetVerdict::deny);     // TEST-NET-1, stands for any server
    CHECK(classify_endpoint(p, v4(0, 0, 0, 0)) == NetVerdict::deny);
    CHECK(classify_endpoint(p, v4(255, 255, 255, 255)) == NetVerdict::deny);
    const uint8_t one[16] = {0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,1};
    const uint8_t mapped_public[16] = {0,0,0,0, 0,0,0,0, 0,0,0xff,0xff, 192,0,2,1};
    const uint8_t mapped_loop[16] = {0,0,0,0, 0,0,0,0, 0,0,0xff,0xff, 127,0,0,1};
    const uint8_t mapped_peer[16] = {0,0,0,0, 0,0,0,0, 0,0,0xff,0xff, 192,168,1,20};
    const uint8_t global6[16] = {0x20,0x01,0x0d,0xb8, 0,0,0,0, 0,0,0,0, 0,0,0,1};
    const uint8_t any6[16] = {};
    CHECK(classify_endpoint(p, v6(one)) == NetVerdict::local);
    CHECK(classify_endpoint(p, v6(mapped_loop)) == NetVerdict::local);
    CHECK(classify_endpoint(p, v6(mapped_peer)) == NetVerdict::peer);
    CHECK(classify_endpoint(p, v6(mapped_public)) == NetVerdict::deny);
    CHECK(classify_endpoint(p, v6(global6)) == NetVerdict::deny);
    CHECK(classify_endpoint(p, v6(any6)) == NetVerdict::deny);
    Endpoint other; other.family = 32; // AF_HYPERV
    CHECK(classify_endpoint(p, other) == NetVerdict::deny);

    // Host names.
    CHECK(classify_host(p, L"") == NetVerdict::passive);
    CHECK(classify_host(p, L"localhost") == NetVerdict::local);
    CHECK(classify_host(p, L"LocalHost.") == NetVerdict::local);
    CHECK(classify_host(p, L"127.0.0.1") == NetVerdict::local);
    CHECK(classify_host(p, L"::1") == NetVerdict::local);
    CHECK(classify_host(p, L"[::1]") == NetVerdict::local);
    CHECK(classify_host(p, L"192.168.1.20") == NetVerdict::peer);
    CHECK(classify_host(p, L"localhost.example.com") == NetVerdict::deny);
    CHECK(classify_host(p, L"localhostx") == NetVerdict::deny);
    CHECK(classify_host(p, L"api.example.com") == NetVerdict::deny);
    CHECK(classify_host(p, L"127.1") == NetVerdict::deny);        // shorthand: not understood, so refused
    CHECK(classify_host(p, L"0x7f000001") == NetVerdict::deny);
    CHECK(classify_host(p, L"2130706433") == NetVerdict::deny);
    CHECK(classify_host(p, L"192.168.1.020") == NetVerdict::deny); // leading zero (octal in some parsers)
    CHECK(classify_host(p, L"2001:db8::1") == NetVerdict::deny);

    // Parsing.
    uint32_t a = 0;
    CHECK(parse_ipv4(L"10.0.0.255", a) && a == 0x0a0000ffu);
    for(auto bad : {L"", L"1.2.3", L"1.2.3.4.5", L"1.2.3.256", L"1.2.3.4 ", L" 1.2.3.4", L"1..3.4", L"1.2.3.-4", L"1.2.3.04", L"1234.1.1.1"})
        CHECK(!parse_ipv4(bad, a));
    std::vector<uint32_t> peers;
    CHECK(parse_net_peers(L"", peers) && peers.empty());
    CHECK(parse_net_peers(L"|10.0.0.2||", peers) && peers.size() == 1);
    // A loopback peer is accepted and never listed (it is local without an entry); the rest of the list still counts.
    CHECK(parse_net_peers(L"127.0.0.1", peers) && peers.empty());
    CHECK(parse_net_peers(L"127.0.0.2|10.0.0.2|127.9.9.9", peers) && peers.size() == 1 && peers[0] == 0x0a000002u);
    CHECK(!parse_net_peers(L"127.0.0.1|example.com", peers));
    for(auto bad : {L"0.0.0.0", L"255.255.255.255", L"224.0.0.1", L"239.1.1.1", L"example.com", L"10.0.0.1|x"})
        CHECK(!parse_net_peers(bad, peers));
    std::wstring many;
    for(int i = 1; i <= 17; ++i) many += L"10.0.0." + std::to_wstring(i) + L"|";
    CHECK(!parse_net_peers(many, peers));
    NetMode m;
    CHECK(parse_net_mode(L"enforce", m) && m == NetMode::enforce);
    CHECK(parse_net_mode(L"log-only", m) && m == NetMode::log_only);
    CHECK(!parse_net_mode(L"off", m) && !parse_net_mode(L"Enforce", m) && !parse_net_mode(L"", m));

    // Refusal: only a deny under enforce. Log-only never refuses (discovery), loopback/peers never.
    CHECK(net_refuses(p, NetVerdict::deny));
    CHECK(!net_refuses(p, NetVerdict::local) && !net_refuses(p, NetVerdict::peer) && !net_refuses(p, NetVerdict::passive));
    NetPolicy observe; observe.mode = NetMode::log_only;
    CHECK(!net_refuses(observe, NetVerdict::deny));

    // The mod config's `server` must be an address the policy reaches: loopback or a listed peer, nothing else.
    CHECK(net_reaches(p, 0x7f000001u) && net_reaches(p, 0xc0a80114u) && net_reaches(p, 0x64400007u));
    CHECK(!net_reaches(p, 0xc0a80115u) && !net_reaches(p, 0x08080808u));
    CHECK(!net_reaches(NetPolicy{}, 0x0a000002u));
    CHECK(net_reaches(observe, 0x08080808u));   // log-only refuses nothing (and the proxy refuses a game-thread mod under it)

    {   // The game's own online service (docs/design/online-coop.md): closed unless the player turned it on, then by name through WinHTTP, never by address (no socket of the game's own reaches it).
        NetPolicy off, on; on.service = true;
        CHECK(classify_host(off, L"prod-pc-15.wws-gs2.com") == NetVerdict::deny);
        CHECK(classify_host(on, L"prod-pc-15.wws-gs2.com") == NetVerdict::service && !net_refuses(on, NetVerdict::service));
        CHECK(classify_host(on, L"clientconfig.api.wwsga.me") == NetVerdict::deny && classify_host(on, L"example.com") == NetVerdict::deny);
        CHECK(classify_endpoint(on, v4(203, 0, 113, 10)) == NetVerdict::deny);
    }
    {   // Store sign-in (docs/design/epic.md): the Epic executable's own Epic Online Services sign-in, nothing else.
        CHECK(store_of(0x65b64487u, 0x81b8000u) == Store::epic);    // the Epic Games Store DeathStranding.exe
        CHECK(store_of(0x65b642b2u, 0x81b6000u) == Store::none);    // the Steam ds.exe
        CHECK(store_of(0x65b64487u, 0x81b6000u) == Store::none);    // both fields must match
        CHECK(store_of(0, 0) == Store::none);
        NetPolicy steam, epic; epic.store = Store::epic;
        CHECK(store_signin_hosts(Store::none).empty());
        CHECK(!store_signin_hosts(Store::epic).empty());
        // An Epic host is refused on a Steam copy.
        CHECK(classify_host(steam, L"api.epicgames.dev") == NetVerdict::deny);
        CHECK(net_refuses(steam, classify_host(steam, L"api.epicgames.dev")));
        // The Epic copy reaches its sign-in host, by its exact name (any case, with or without the final dot).
        CHECK(classify_host(epic, L"api.epicgames.dev") == NetVerdict::store);
        CHECK(classify_host(epic, L"API.EpicGames.dev.") == NetVerdict::store);
        CHECK(!net_refuses(epic, NetVerdict::store));
        // A non-Epic host is refused on an Epic copy: the game's own online service above all.
        CHECK(classify_host(epic, L"clientconfig.api.wwsga.me") == NetVerdict::deny);
        CHECK(classify_host(epic, L"prod-pc-15.wws-gs2.com") == NetVerdict::deny);
        CHECK(classify_host(epic, L"example.com") == NetVerdict::deny);
        // No wildcard: a name that only ends or starts like a listed one is another host.
        CHECK(classify_host(epic, L"evil-api.epicgames.dev") == NetVerdict::deny);
        CHECK(classify_host(epic, L"x.api.epicgames.dev") == NetVerdict::deny);
        CHECK(classify_host(epic, L"api.epicgames.dev.example.com") == NetVerdict::deny);
        CHECK(classify_host(epic, L"epicgames.dev") == NetVerdict::deny);
        // The Xbox app's copy reaches Xbox Live by name (any host under xboxlive.com), and nothing else; no other copy does.
        CHECK(store_of(0x698aa5dbu, 0x86e0000u) == Store::xbox);
        CHECK(store_of(0x698aa5dbu, 0x86f0000u) == Store::none);
        NetPolicy xbox; xbox.store = Store::xbox;
        CHECK(classify_host(xbox, L"achievements.xboxlive.com") == NetVerdict::store);
        CHECK(classify_host(xbox, L"user.auth.XboxLive.com.") == NetVerdict::store);
        CHECK(classify_host(xbox, L"xboxlive.com") == NetVerdict::deny);
        CHECK(classify_host(xbox, L"evilxboxlive.com") == NetVerdict::deny);
        CHECK(classify_host(xbox, L"achievements.xboxlive.com.example.com") == NetVerdict::deny);
        CHECK(classify_host(xbox, L"clientconfig.api.wwsga.me") == NetVerdict::deny);
        CHECK(classify_host(xbox, L"api.epicgames.dev") == NetVerdict::deny);
        CHECK(classify_host(steam, L"achievements.xboxlive.com") == NetVerdict::deny);
        CHECK(classify_host(epic, L"achievements.xboxlive.com") == NetVerdict::deny);
        // The list is not extended by configuration: a host name in the peer list is invalid, and stays refused.
        std::vector<uint32_t> peers;
        CHECK(!parse_net_peers(L"example.com", peers));
        CHECK(!parse_net_peers(L"10.0.0.2|clientconfig.api.wwsga.me", peers));
        CHECK(classify_host(epic, L"example.com") == NetVerdict::deny);
        CHECK(classify_host(epic, L"clientconfig.api.wwsga.me") == NetVerdict::deny);
        // Addresses: only what the resolver answered for a listed host, and only on the store's executable.
        const Endpoint server = v4(203, 0, 113, 10), other = v4(203, 0, 113, 11), game = v4(198, 51, 100, 7);
        const uint8_t six[16] = {0x20,0x01,0x0d,0xb8, 0,0,0,0, 0,0,0,0, 0,0,0,0x42};
        CHECK(classify_endpoint(epic, server) == NetVerdict::deny);           // nothing learned yet
        learn_store_addresses(epic, L"api.epicgames.dev", {server, v6(six)});
        CHECK(classify_endpoint(epic, server) == NetVerdict::store);
        CHECK(classify_endpoint(epic, v6(six)) == NetVerdict::store);
        CHECK(classify_endpoint(epic, other) == NetVerdict::deny);
        learn_store_addresses(epic, L"clientconfig.api.wwsga.me", {game});  // not a store host: learns nothing
        CHECK(classify_endpoint(epic, game) == NetVerdict::deny);
        learn_store_addresses(steam, L"api.epicgames.dev", {server});       // a Steam copy learns nothing
        CHECK(classify_endpoint(steam, server) == NetVerdict::deny);
        CHECK(steam.store_endpoints.empty());
        steam.store_endpoints.push_back(server);                            // even with a stray entry
        CHECK(classify_endpoint(steam, server) == NetVerdict::deny);
        CHECK(std::wstring(verdict_name(NetVerdict::store)) == L"store");
        NetPolicy many; many.store = Store::epic;
        for(int i = 0; i < 100; ++i) learn_store_addresses(many, L"api.epicgames.dev", {v4(203, 0, 113, uint8_t(i))});
        CHECK(many.store_endpoints.size() == 64);
    }

    if(failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("network policy: all checks passed\n");
    return 0;
}
