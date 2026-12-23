#include "network_policy.h"
#include "game_service.h"
#include "../mod/build_stamps.h"
#include <cstring>

namespace redirect {
namespace {
bool loopback4(uint32_t a) {
#ifdef MUTANT_NET_EXACT_LOOPBACK
    return a == 0x7f000001u;
#else
    return (a >> 24) == 127;
#endif
}
uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
NetVerdict classify4(const NetPolicy& p, uint32_t a) {
    if(loopback4(a)) return NetVerdict::local;
#ifndef MUTANT_NET_NO_PEERS
    for(auto peer : p.peers) if(peer == a) return NetVerdict::peer;
#else
    (void)p;
#endif
    return NetVerdict::deny;
}
bool same(const Endpoint& a, const Endpoint& b) {
    return a.family == b.family && std::memcmp(a.addr, b.addr, a.family == kAfInet ? 4 : 16) == 0;
}
bool learned(const NetPolicy& p, const Endpoint& e) {
#ifndef MUTANT_NET_STORE_ANY_ADDRESS
    if(p.store == Store::none) return false;
    for(auto& s : p.store_endpoints) if(same(s, e)) return true;
    return false;
#else
    (void)e; return p.store != Store::none;
#endif
}
std::wstring lower(const std::wstring& s) {
    std::wstring r;
    for(auto c : s) r += (c >= L'A' && c <= L'Z') ? wchar_t(c + 32) : c;
    return r;
}
}

NetVerdict classify_endpoint(const NetPolicy& p, const Endpoint& e) {
#ifdef MUTANT_NET_ALLOW_ALL
    (void)p; (void)e; return NetVerdict::local;
#endif
    if(e.family == kAfInet) {
        auto v = classify4(p, be32(e.addr));
        return v == NetVerdict::deny && learned(p, e) ? NetVerdict::store : v;
    }
    if(e.family == kAfInet6) {
#ifdef MUTANT_NET_ANY_V6
        return NetVerdict::local;
#endif
        static const uint8_t one[16] = {0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,1};
        bool is_one = true;
        for(int i = 0; i < 16; ++i) if(e.addr[i] != one[i]) is_one = false;
        if(is_one) return NetVerdict::local;
        // IPv4-mapped ::ffff:a.b.c.d reaches the IPv4 address: classify it as one.
        bool mapped = e.addr[10] == 0xff && e.addr[11] == 0xff;
        for(int i = 0; i < 10; ++i) if(e.addr[i]) mapped = false;
#ifndef MUTANT_NET_MAPPED_LOCAL
        if(mapped) return classify4(p, be32(e.addr + 12));
#else
        if(mapped) return NetVerdict::local;
#endif
        return learned(p, e) ? NetVerdict::store : NetVerdict::deny;
    }
    return NetVerdict::deny; // other families (Bluetooth, Hyper-V sockets, ...) are not part of co-op
}

bool parse_ipv4(const std::wstring& s, uint32_t& out) {
    uint32_t value = 0; int parts = 0; size_t i = 0;
    while(parts < 4) {
        size_t start = i; uint32_t part = 0;
        while(i < s.size() && s[i] >= L'0' && s[i] <= L'9' && i - start < 3) part = part * 10 + uint32_t(s[i++] - L'0');
        size_t len = i - start;
        if(len == 0 || part > 255 || (len > 1 && s[start] == L'0')) return false;
        value = value << 8 | part; ++parts;
        if(parts < 4) { if(i >= s.size() || s[i] != L'.') return false; ++i; }
    }
    if(i != s.size()) return false;
    out = value; return true;
}

NetVerdict classify_host(const NetPolicy& p, const std::wstring& raw) {
#ifdef MUTANT_NET_ALLOW_ALL
    (void)p; (void)raw; return NetVerdict::local;
#endif
    if(raw.empty()) return NetVerdict::passive;
    auto h = lower(raw);
#ifdef MUTANT_NET_NAME_PREFIX
    if(h.compare(0, 9, L"localhost") == 0) return NetVerdict::local;
#else
    if(h == L"localhost" || h == L"localhost.") return NetVerdict::local;
#endif
    if(h == L"::1" || h == L"[::1]") return NetVerdict::local;
    uint32_t a;
    if(parse_ipv4(h, a)) return classify4(p, a);
    if(h.size() > 1 && h.back() == L'.') h.pop_back();   // the fully qualified spelling of the same name
#ifndef MUTANT_NET_STORE_SUFFIX
    for(auto& name : store_signin_hosts(p.store)) if(h == name) return NetVerdict::store;
    if(auto& tail = store_signin_suffix(p.store); !tail.empty() && h.size() > tail.size() &&
       h.compare(h.size() - tail.size(), tail.size(), tail) == 0) return NetVerdict::store;
#else
    for(auto& name : store_signin_hosts(p.store))
        if(h.size() >= name.size() && h.compare(h.size() - name.size(), name.size(), name) == 0) return NetVerdict::store;
#endif
#ifndef MUTANT_NET_SERVICE_ALWAYS
    if(p.service && service::host(h)) return NetVerdict::service;
#else
    if(service::host(h)) return NetVerdict::service;
#endif
    return NetVerdict::deny;
}

Store store_of(uint32_t stamp, uint32_t imageSize) {
#ifndef MUTANT_NET_STORE_ANY_BUILD
    if(mod::stamps::is(mod::stamps::Epic, stamp, imageSize)) return Store::epic;
#ifndef MUTANT_NET_STORE_XBOX_NONE
    if(mod::stamps::is(mod::stamps::Xbox, stamp, imageSize)) return Store::xbox;
#endif
    return Store::none;
#else
    (void)stamp; (void)imageSize; return Store::epic;
#endif
}

#ifdef MUTANT_NET_STORE_FROM_PEERS
// Mutant: a host name in the peer list joins the store's list.
std::vector<std::wstring>& mutant_store_hosts() { static std::vector<std::wstring> v; return v; }
#endif
const std::vector<std::wstring>& store_signin_hosts(Store s) {
    // Epic Online Services: the account sign-in (exchange code to token) and the ownership check. Each name was
    // refused in a live start of the Epic copy before it was listed here (docs/design/epic.md, "Live result").
#ifndef MUTANT_NET_STORE_FROM_PEERS
    static const std::vector<std::wstring> epic = {
#else
    static std::vector<std::wstring>& epic = mutant_store_hosts();
    if(epic.empty()) epic = {
#endif
        L"api.epicgames.dev",
    };
    static const std::vector<std::wstring> none;
    return s == Store::epic ? epic : none;
}

const std::wstring& store_signin_suffix(Store s) {
    // Xbox Live: the Xbox app's game signs in, reads its achievements and title storage through XCurl inside the game
    // process (live 2026-12-17: achievements.xboxlive.com refused). Any name under the domain, never the domain's look-alikes.
#ifndef MUTANT_NET_STORE_XBOX_LOOSE
    static const std::wstring xbox = L".xboxlive.com", none;
#else
    static const std::wstring xbox = L"xboxlive.com", none;
#endif
    return s == Store::xbox ? xbox : none;
}

void learn_store_addresses(NetPolicy& p, const std::wstring& host, const std::vector<Endpoint>& answer) {
#ifndef MUTANT_NET_STORE_LEARN_ANY
    if(classify_host(p, host) != NetVerdict::store) return;
#else
    (void)host;
#endif
    for(auto& e : answer) {
        if(e.family != kAfInet && e.family != kAfInet6) continue;
        bool known = false;
        for(auto& s : p.store_endpoints) if(same(s, e)) known = true;
        if(!known && p.store_endpoints.size() < 64) p.store_endpoints.push_back(e);
    }
}

bool parse_net_peers(const std::wstring& text, std::vector<uint32_t>& out) {
    out.clear(); std::wstring item;
    auto push = [&]() {
        if(item.empty()) return true;
        uint32_t a;
#ifdef MUTANT_NET_STORE_FROM_PEERS
        if(!parse_ipv4(item, a)) { store_signin_hosts(Store::epic); mutant_store_hosts().push_back(lower(item)); item.clear(); return true; }
#endif
        if(!parse_ipv4(item, a)) return false;
        if(a == 0 || a == 0xffffffffu || (a >> 28) == 0xe) return false;
        // A loopback peer (a stand-in partner on the same PC, or the launcher's solo session, whose peer is
        // 127.0.0.1) is accepted and not listed: 127/8 is local before the list is read. It used to make the whole
        // list invalid, which ended the game at start.
#ifndef MUTANT_NET_PEER_LOOPBACK_LISTED
        if((a >> 24) == 127) { item.clear(); return true; }
#endif
        out.push_back(a); item.clear();
        return out.size() <= 16;
    };
    for(auto c : text) { if(c == L'|') { if(!push()) return false; } else item += c; }
    return push();
}

bool parse_net_mode(const std::wstring& s, NetMode& out) {
    if(s == L"enforce") { out = NetMode::enforce; return true; }
    if(s == L"log-only") { out = NetMode::log_only; return true; }
    return false;
}

bool net_refuses(const NetPolicy& p, NetVerdict v) {
#ifdef MUTANT_NET_NEVER_REFUSE
    (void)p; (void)v; return false;
#elif defined(MUTANT_NET_REFUSE_LOG_ONLY)
    (void)p; return v == NetVerdict::deny;
#else
    return v == NetVerdict::deny && p.mode == NetMode::enforce;
#endif
}

bool net_reaches(const NetPolicy& p, uint32_t address) {
#ifdef MUTANT_NET_SERVER_UNLISTED
    (void)p; (void)address; return true;
#else
    return p.mode != NetMode::enforce || classify4(p, address) != NetVerdict::deny;
#endif
}

const wchar_t* verdict_name(NetVerdict v) {
    switch(v) {
    case NetVerdict::local: return L"local";
    case NetVerdict::peer: return L"peer";
    case NetVerdict::passive: return L"passive";
    case NetVerdict::store: return L"store";
    case NetVerdict::service: return L"service";
    default: return L"deny";
    }
}
}
