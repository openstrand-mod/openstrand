#pragma once
// The one blocking HTTP client of the launcher, the mod, the server's links and the directory client: one request on a
// connection of its own (Connection: close), every step bounded in time, the answer read through http.h's strict
// parser. Portable: Winsock on Windows (the includer has WSAStartup done and includes winsock2.h before windows.h),
// POSIX sockets elsewhere.
#include "http.h"
#include <algorithm>
#include <chrono>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
namespace common::http {
struct ClientLimits {
    unsigned connectMs=3000;    // the TCP connection
    unsigned totalMs=10000;     // the whole exchange, connect included: a server that drips its answer keeps nothing
    size_t maxBody=1024*1024;   // a longer answer is no answer
    size_t maxHead=MaxHeadBytes;
};
namespace detail {
#ifdef _WIN32
using Socket=SOCKET;inline const Socket NoSocket=INVALID_SOCKET;
inline void closeSocket(Socket s){closesocket(s);}
inline void nonblocking(Socket s){u_long one=1;ioctlsocket(s,FIONBIO,&one);}
inline bool connecting(){return WSAGetLastError()==WSAEWOULDBLOCK;}
constexpr int SendFlags=0;
#else
using Socket=int;constexpr Socket NoSocket=-1;
inline void closeSocket(Socket s){::close(s);}
inline void nonblocking(Socket s){fcntl(s,F_SETFL,fcntl(s,F_GETFL,0)|O_NONBLOCK);}
inline bool connecting(){return errno==EINPROGRESS;}
constexpr int SendFlags=MSG_NOSIGNAL;   // a server that went away is a failed write, never a signal to the process
#endif
inline int64_t monotonicMs(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
// Waits until `s` can be written (or read) before `deadline` (monotonic ms).
inline bool ready(Socket s,bool write,int64_t deadline){
    const int64_t left=deadline-monotonicMs();if(left<=0)return false;
#ifdef _WIN32
    fd_set set,failed;FD_ZERO(&set);FD_ZERO(&failed);FD_SET(s,&set);FD_SET(s,&failed);timeval t{long(left/1000),long(left%1000)*1000};
    return select(0,write?nullptr:&set,write?&set:nullptr,&failed,&t)>0&&FD_ISSET(s,&set);
#else
    pollfd p{s,short(write?POLLOUT:POLLIN),0};return poll(&p,1,int(left))>0&&p.revents;
#endif
}
}
// Sends `request` (requestText) to ip:port (host byte order) and reads the answer: true with `out` when a whole,
// well-framed answer came within the limits; false for anything else (no connection, a timeout, a cut, extra bytes,
// a bad head). Any status is an answer: the caller decides what a 404 means.
inline bool exchange(uint32_t ip,unsigned port,const std::string& request,const ClientLimits& limits,Response& out){
    using namespace detail;
    out=Response{};
    if(!port||port>65535)return false;
    const int64_t began=monotonicMs(),deadline=began+limits.totalMs;
    const int64_t connectBy=std::min<int64_t>(deadline,began+limits.connectMs);
    Socket s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(s==NoSocket)return false;
    nonblocking(s);
    sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(uint16_t(port));a.sin_addr.s_addr=htonl(ip);
    if(::connect(s,reinterpret_cast<sockaddr*>(&a),sizeof a)!=0){
        int error=0;
#ifdef _WIN32
        int size=sizeof error;
#else
        socklen_t size=sizeof error;
#endif
        if(!connecting()||!ready(s,true,connectBy)||getsockopt(s,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&size)!=0||error){closeSocket(s);return false;}}
    for(size_t at=0;at<request.size();){
        if(!ready(s,true,deadline)){closeSocket(s);return false;}
        const auto n=::send(s,request.data()+at,int(request.size()-at),SendFlags);
        if(n<=0){closeSocket(s);return false;}
        at+=size_t(n);}
    std::string in;char chunk[8192];size_t want=0;
    while(true){
#ifndef MUTANT_HTTP_CLIENT_DEADLINE
        const int64_t readBy=deadline;
#else
        const int64_t readBy=monotonicMs()+limits.totalMs;   // each wait anew: a server that drips holds the client
#endif
        if(!ready(s,false,readBy)){closeSocket(s);return false;}
        const auto n=::recv(s,chunk,int(sizeof chunk),0);
        if(n<=0)break;   // the server closed: what came is the answer, if it is whole
        in.append(chunk,size_t(n));
        if(!want)want=responseSize(in,limits.maxBody,limits.maxHead);
        if(want==SIZE_MAX){closeSocket(s);return false;}
        if(want&&in.size()>=want)break;}
    closeSocket(s);
    return parseResponse(in,limits.maxBody,out,limits.maxHead);
}
}
