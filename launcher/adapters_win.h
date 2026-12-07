#pragma once
// This PC's network adapters, as the launcher needs them: the addresses a group's invite can name (net_win.h) and the
// home-network addresses a router search goes out of (portmap_win.h). Windows only; plain GetAdaptersAddresses.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <cstdint>
#include <string>
#include <vector>

namespace launcher {
struct Adapter {uint32_t ip=0;std::string name;};   // ip: host byte order; name: the adapter's name as Windows shows it
// Every unicast IPv4 address of every adapter that is up (Ethernet, Wi-Fi, VPN/TAP, WireGuard, Tailscale, Hyper-V
// switches), loopback excluded. Empty when Windows cannot say.
inline std::vector<Adapter> adapters() {
    std::vector<Adapter> out;
    ULONG size=32768,result=ERROR_BUFFER_OVERFLOW;std::vector<char> buffer;
    for(int tries=0;tries<4&&result==ERROR_BUFFER_OVERFLOW;++tries) {
        buffer.assign(size,'\0');
        result=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,nullptr,reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()),&size);
    }
    if(result!=ERROR_SUCCESS)return out;
    for(auto p=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());p;p=p->Next) {
        if(p->OperStatus!=IfOperStatusUp||p->IfType==IF_TYPE_SOFTWARE_LOOPBACK)continue;
        std::string name="adapter";
        if(p->FriendlyName) {
            char text[128];
            if(WideCharToMultiByte(CP_UTF8,0,p->FriendlyName,-1,text,int(sizeof(text)),nullptr,nullptr))name=text;
        }
        for(auto u=reinterpret_cast<IP_ADAPTER_UNICAST_ADDRESS_LH*>(p->FirstUnicastAddress);u;u=u->Next) {   // the Vista+ layout, whatever _WIN32_WINNT the build names
            auto sin=reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr);
            if(!sin||sin->sin_family!=AF_INET)continue;
            out.push_back({ntohl(sin->sin_addr.s_addr),name});
        }
    }
    return out;
}
}
