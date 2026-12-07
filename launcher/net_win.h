#pragma once
#include "adapters_win.h"
#include "core.h"
#include "../mod/identity.h"
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>
#include <bcrypt.h>
namespace launcher {
inline std::string wireVersion() {std::string v;for(auto b:mod::WireBuild){v+="0123456789abcdef"[b>>4];v+="0123456789abcdef"[b&15];}return v;}
inline uint32_t random32() {uint32_t n=0;if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&n),sizeof(n),BCRYPT_USE_SYSTEM_PREFERRED_RNG)||!n)throw std::runtime_error("Windows random generator failed. Try again.");return n;}
inline std::string ipText(uint32_t ip) {char b[32];snprintf(b,sizeof(b),"%u.%u.%u.%u",ip>>24,(ip>>16)&255,(ip>>8)&255,ip&255);return b;}
inline sockaddr_in endpoint(uint32_t ip,unsigned port) {sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(ip);a.sin_port=htons(uint16_t(port));return a;}
inline uint32_t ipOf(const uint8_t b[4]) {return uint32_t(b[0])<<24|uint32_t(b[1])<<16|uint32_t(b[2])<<8|b[3];}
inline bool tailscaleIp(uint32_t ip) {return (ip&0xffc00000u)==0x64400000u;}   // 100.64.0.0/10
// This PC's addresses a friend can reach it at, for an invite: LAN first, then Tailscale, with a place kept for
// Tailscale when virtual adapters would otherwise fill all four.
inline std::vector<ci_route> localRoutes() {
    std::vector<ci_route> out;auto ad=adapters();int n=int(ad.size());
    bool vpn=false;for(int i=0;i<n;++i)vpn|=tailscaleIp(ad[size_t(i)].ip);
    for(int pass=0;pass<2;++pass)for(int i=0;i<n&&out.size()<(pass==0&&vpn?3u:4u);++i) {
        auto ip=ad[size_t(i)].ip;
        if(ad[size_t(i)].name.rfind("vEthernet (WSL",0)==0||ad[size_t(i)].name.rfind("vEthernet (Default Switch",0)==0)continue;   // only this PC reaches these: another PC may have the same addresses
        if(!mod::peerAddress(ipText(ip))||((ip>>24)==127)||tailscaleIp(ip)!=(pass==1))continue;
        bool duplicate=false;for(auto& r:out)duplicate|=ipOf(r.ip)==ip;
        if(duplicate)continue;
        ci_route r{};r.kind=tailscaleIp(ip)?CI_VPN:CI_LAN;
        for(int k=0;k<4;++k)r.ip[k]=uint8_t(ip>>(24-8*k));
        out.push_back(r);
    }
    return out;
}
// Group play: which of a group invite's routes has the group's server listening (a TCP connect to every route at
// once, `ms` at most; it ends as soon as the best route that can still answer has answered). Nothing is sent.
inline std::vector<bool> probeServers(const ci_invite& v,unsigned ms=1500) {
    size_t count=size_t(v.n<0?0:v.n>CI_MAX_ROUTES?CI_MAX_ROUTES:v.n);
    std::vector<bool> answered(count,false);std::vector<SOCKET> socks(count,INVALID_SOCKET);
    for(size_t i=0;i<count;++i) {
        auto ip=ipOf(v.route[i].ip);if(!mod::peerAddress(ipText(ip)))continue;
        SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(s==INVALID_SOCKET)continue;
        u_long nb=1;ioctlsocket(s,FIONBIO,&nb);auto a=endpoint(ip,v.port);
        if(connect(s,reinterpret_cast<sockaddr*>(&a),sizeof(a))==0)answered[i]=true;
        else if(WSAGetLastError()!=WSAEWOULDBLOCK){closesocket(s);continue;}
        socks[i]=s;
    }
    auto start=GetTickCount();
    for(;;) {
        bool waiting=false;                                  // for a route better than every one that answered
        for(size_t i=0;i<count;++i){if(answered[i])break;if(socks[i]!=INVALID_SOCKET){waiting=true;break;}}
        auto elapsed=GetTickCount()-start;if(!waiting||elapsed>=ms)break;
        fd_set writable,failed;FD_ZERO(&writable);FD_ZERO(&failed);
        for(size_t i=0;i<count;++i)if(socks[i]!=INVALID_SOCKET&&!answered[i]){FD_SET(socks[i],&writable);FD_SET(socks[i],&failed);}
        timeval wait{0,100000};
        if(select(0,nullptr,&writable,&failed,&wait)<=0)continue;
        for(size_t i=0;i<count;++i)if(socks[i]!=INVALID_SOCKET&&!answered[i]) {
            if(FD_ISSET(socks[i],&writable))answered[i]=true;
            else if(FD_ISSET(socks[i],&failed)){closesocket(socks[i]);socks[i]=INVALID_SOCKET;}
        }
    }
    for(auto s:socks)if(s!=INVALID_SOCKET)closesocket(s);
    return answered;
}
}
