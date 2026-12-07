#pragma once
// The Windows side of the router port mapping (portmap.h): plain sockets and the adapter list, nothing else. It only
// ever talks to an address on the home network (the default gateway, a router that answered the SSDP search, the SSDP
// multicast group); the core refuses everything else before a socket is opened, and this file checks again.
#include "adapters_win.h"
#include "portmap.h"
#include "../common/random.h"
#include <stdexcept>
#include <cctype>
#include <cstdlib>
#include <atomic>
#include <string>

namespace launcher::portmap {
class WinNet : public Net {
    static bool ready(){static WSADATA d;static bool ok=WSAStartup(MAKEWORD(2,2),&d)==0;return ok;}
    static sockaddr_in at(uint32_t ip,unsigned port){sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(ip);a.sin_port=htons(uint16_t(port));return a;}
    // Wait for the socket to be readable (or writable) for `ms` at most.
    static bool wait(SOCKET s,bool write,unsigned ms){
        fd_set set;FD_ZERO(&set);FD_SET(s,&set);timeval tv{long(ms/1000),long((ms%1000)*1000)};
        return select(0,write?nullptr:&set,write?&set:nullptr,nullptr,&tv)>0;
    }
    // A reply that is whole before the router closes the connection: its Content-Length is there, or its last chunk.
    static bool complete(const std::string& r) {
        auto split=r.find("\r\n\r\n");if(split==std::string::npos)return false;
        std::string head=r.substr(0,split);for(auto& c:head)c=char(std::tolower(static_cast<unsigned char>(c)));
        if(head.find("transfer-encoding: chunked")!=std::string::npos)return r.size()>=5&&r.compare(r.size()-5,5,"0\r\n\r\n")==0;
        auto cl=head.find("\r\ncontent-length:");if(cl==std::string::npos)return false;
        auto n=std::strtoull(head.c_str()+cl+17,nullptr,10);return r.size()-split-4>=n;
    }
public:
    std::atomic<bool>* cancel=nullptr;   // set when the launcher is closing: waits end early
    uint32_t gateway() override {
        ready();ULONG size=0;GetAdaptersInfo(nullptr,&size);if(!size)return 0;
        std::string buffer(size,'\0');auto list=reinterpret_cast<IP_ADAPTER_INFO*>(&buffer[0]);
        if(GetAdaptersInfo(list,&size)!=NO_ERROR)return 0;
        for(auto a=list;a;a=a->Next)for(auto g=&a->GatewayList;g;g=g->Next) {
            auto ip=parseIp(g->IpAddress.String);if(ip&&homeAddress(*ip))return *ip;
        }
        return 0;
    }
    uint32_t localFor(uint32_t router) override {
        if(!ready())return 0;
        SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(s==INVALID_SOCKET)return 0;
        auto to=at(router,9);sockaddr_in me{};int len=sizeof(me);uint32_t ip=0;
        if(connect(s,reinterpret_cast<sockaddr*>(&to),sizeof(to))==0&&getsockname(s,reinterpret_cast<sockaddr*>(&me),&len)==0)ip=ntohl(me.sin_addr.s_addr);
        closesocket(s);return ip;
    }
    std::vector<std::pair<uint32_t,std::string>> ssdp(const std::string& request,unsigned ms) override {
        std::vector<std::pair<uint32_t,std::string>> out;if(!ready())return out;
        auto adapterList=adapters();int n=int(adapterList.size());
        std::vector<SOCKET> sockets;
        for(int i=0;i<n;++i) {                      // one search out of every home adapter: the multicast route may not be the right one
            auto ip=adapterList[size_t(i)].ip;if(!homeAddress(ip))continue;
            SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(s==INVALID_SOCKET)continue;
            auto local=at(ip,0);in_addr iface{};iface.s_addr=htonl(ip);unsigned char ttl=2;
            if(bind(s,reinterpret_cast<sockaddr*>(&local),sizeof(local))!=0||setsockopt(s,IPPROTO_IP,IP_MULTICAST_IF,reinterpret_cast<const char*>(&iface),sizeof(iface))!=0){closesocket(s);continue;}
            setsockopt(s,IPPROTO_IP,IP_MULTICAST_TTL,reinterpret_cast<const char*>(&ttl),sizeof(ttl));
            auto group=at(0xEFFFFFFAu,1900);
            if(sendto(s,request.data(),int(request.size()),0,reinterpret_cast<sockaddr*>(&group),sizeof(group))<0){closesocket(s);continue;}
            sockets.push_back(s);
        }
        auto start=GetTickCount();
        while(!sockets.empty()&&GetTickCount()-start<ms&&!(cancel&&*cancel)) {
            fd_set set;FD_ZERO(&set);for(auto s:sockets)FD_SET(s,&set);
            timeval tv{0,100000};if(select(0,&set,nullptr,nullptr,&tv)<=0)continue;
            for(auto s:sockets)if(FD_ISSET(s,&set)) {
                char buffer[4096];sockaddr_in from{};int len=sizeof(from);
                int got=recvfrom(s,buffer,sizeof(buffer),0,reinterpret_cast<sockaddr*>(&from),&len);
                if(got>0&&out.size()<32)out.push_back({ntohl(from.sin_addr.s_addr),std::string(buffer,size_t(got))});
            }
        }
        for(auto s:sockets)closesocket(s);
        return out;
    }
    bool http(uint32_t ip,unsigned port,const std::string& request,std::string& reply,unsigned ms) override {
        if(!homeAddress(ip)||!ready())return false;
        SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(s==INVALID_SOCKET)return false;
        u_long nb=1;ioctlsocket(s,FIONBIO,&nb);auto to=at(ip,port);
        bool ok=false;reply.clear();
        do {
            if(connect(s,reinterpret_cast<sockaddr*>(&to),sizeof(to))!=0&&WSAGetLastError()!=WSAEWOULDBLOCK)break;
            if(!wait(s,true,ms))break;
            int error=0,len=sizeof(error);getsockopt(s,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&len);if(error)break;
            size_t sent=0;auto start=GetTickCount();
            while(sent<request.size()&&GetTickCount()-start<ms) {
                int n=send(s,request.data()+sent,int(request.size()-sent),0);
                if(n>0)sent+=size_t(n);else if(WSAGetLastError()==WSAEWOULDBLOCK)wait(s,true,100);else break;
            }
            if(sent<request.size())break;
            for(;;) {                                // until the router closes the connection, within the time allowed
                if(GetTickCount()-start>=ms+ms||(cancel&&*cancel))break;
                if(!wait(s,false,200))continue;
                char buffer[4096];int n=recv(s,buffer,sizeof(buffer),0);
                if(n==0){ok=true;break;}
                if(n<0){if(WSAGetLastError()==WSAEWOULDBLOCK)continue;break;}
                reply.append(buffer,size_t(n));
                if(reply.size()>MaxHttpBytes){reply.clear();break;}
                if(complete(reply)){ok=true;break;}
            }
            if(!ok&&!reply.empty()&&reply.find("\r\n\r\n")!=std::string::npos)ok=true;   // a router that does not close: what came is what there is
        }while(false);
        closesocket(s);return ok;
    }
    bool udp(uint32_t ip,unsigned port,const std::string& request,std::string& reply,unsigned ms) override {
        if(!homeAddress(ip)||!ready())return false;
        SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(s==INVALID_SOCKET)return false;
        auto to=at(ip,port);bool ok=false;
        if(sendto(s,request.data(),int(request.size()),0,reinterpret_cast<sockaddr*>(&to),sizeof(to))>=0) {
            auto start=GetTickCount();
            while(GetTickCount()-start<ms&&!ok) {
                if(!wait(s,false,ms-(GetTickCount()-start)))break;
                char buffer[1100];sockaddr_in from{};int len=sizeof(from);
                int got=recvfrom(s,buffer,sizeof(buffer),0,reinterpret_cast<sockaddr*>(&from),&len);
                if(got>0&&ntohl(from.sin_addr.s_addr)==ip&&ntohs(from.sin_port)==port){reply.assign(buffer,size_t(got));ok=true;}   // an answer from the router only
            }
        }
        closesocket(s);return ok;
    }
    void random(uint8_t* out,size_t n) override {
        // The nonce of a mapping request: the system's generator, never a clock (a throw ends the mapping job, which fails).
        if(!common::osRandom(out,n))throw std::runtime_error("Windows random generator failed.");
    }
};
}
