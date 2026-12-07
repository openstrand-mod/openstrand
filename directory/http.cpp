#include "http.h"
#include "../common/http_client.h"
#include <algorithm>
#include <chrono>
#include <sstream>
#ifndef _WIN32
#include <arpa/inet.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace directory::http {
namespace {
constexpr size_t MaxHeader=8192,MaxBody=1024*1024;
constexpr int DeadlineMs=3000;
int64_t monotonic(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
bool ready(Socket s,bool write,int64_t deadline){
    auto remaining=deadline-monotonic();if(remaining<=0)return false;
#ifdef _WIN32
    fd_set set;FD_ZERO(&set);FD_SET(s,&set);timeval t{long(remaining/1000),long(remaining%1000)*1000};
    return select(0,write?nullptr:&set,write?&set:nullptr,nullptr,&t)>0;
#else
    pollfd p{s,short(write?POLLOUT:POLLIN),0};return poll(&p,1,int(remaining))>0;
#endif
}
void nonblocking(Socket s){
#ifdef _WIN32
    u_long one=1;ioctlsocket(s,FIONBIO,&one);
#else
    fcntl(s,F_SETFL,fcntl(s,F_GETFL,0)|O_NONBLOCK);
#endif
}
bool send(Socket s,const std::string& data,int64_t deadline){
    size_t at=0;while(at<data.size()){
        if(!ready(s,true,deadline))return false;
#ifdef _WIN32
        int flags=0;
#else
        int flags=MSG_NOSIGNAL;
#endif
        auto n=::send(s,data.data()+at,int(data.size()-at),flags);if(n<=0)return false;at+=size_t(n);}
    return true;
}
// One request's head and body, read until the deadline, framed by common/http.h's strict parser.
bool message(Socket s,common::http::RequestHead& head,std::string& body,size_t cap,int64_t deadline){
    std::string in;char chunk[4096];size_t end;
    auto more=[&]{if(!ready(s,false,deadline))return false;int n=recv(s,chunk,sizeof chunk,0);if(n<=0)return false;in.append(chunk,size_t(n));return true;};
    while((end=in.find("\r\n\r\n"))==std::string::npos){if(in.size()>MaxHeader||!more())return false;}
    if(end>MaxHeader||!common::http::parseRequestHead(in.substr(0,end),head))return false;
    size_t count=0;if(common::http::bodyLength(head.headers,cap,count)!=common::http::Length::Ok)return false;
    while(in.size()-end-4<count)if(!more())return false;
    if(in.size()-end-4!=count)return false;
    body=in.substr(end+4);return true;
}
}
bool initialize(){
#ifdef _WIN32
    WSADATA wsa;return WSAStartup(MAKEWORD(2,2),&wsa)==0;
#else
    return true;
#endif
}
void close(Socket s){
#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
}
int64_t now(){return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();}
Socket listen(const std::string& bind,int port){
    sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(uint16_t(port));if(inet_pton(AF_INET,bind.c_str(),&a.sin_addr)!=1)return Invalid;
    Socket s=socket(AF_INET,SOCK_STREAM,0);if(s==Invalid)return s;
    int one=1;setsockopt(s,SOL_SOCKET,SO_REUSEADDR,reinterpret_cast<const char*>(&one),sizeof one);
    if(::bind(s,reinterpret_cast<sockaddr*>(&a),sizeof a)!=0||::listen(s,16)!=0){close(s);return Invalid;}return s;
}
Socket accept(Socket listener,std::string& peer){
    sockaddr_in from{};
#ifdef _WIN32
    int size=sizeof from;
#else
    socklen_t size=sizeof from;
#endif
    Socket s=::accept(listener,reinterpret_cast<sockaddr*>(&from),&size);if(s==Invalid)return s;
    char text[INET_ADDRSTRLEN];if(!inet_ntop(AF_INET,&from.sin_addr,text,sizeof text)){close(s);return Invalid;}
    peer=text;nonblocking(s);return s;
}
bool receive(Socket s,Request& r){
    common::http::RequestHead head;
    if(!message(s,head,r.body,4096,monotonic()+DeadlineMs)||head.version!="HTTP/1.1")return false;
    r.method=std::move(head.method);r.target=std::move(head.target);r.headers=std::move(head.headers);return true;
}
void respond(Socket s,const Reply& r){
    send(s,common::http::responseText(r.status,r.type,"Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'self'; frame-ancestors 'none'; base-uri 'none'\r\n",r.body,true),monotonic()+DeadlineMs);
}
// The directory's client (servers publishing themselves, region groups, tests): common/http_client.h, 3 s in all, an
// answer of at most 1 MB; a proxy in front of the directory may answer HTTP/1.0.
Reply request(const Endpoint& e,const Request& r){
    Reply failure{502};in_addr a{};
    if(inet_pton(AF_INET,e.address.c_str(),&a)!=1)return failure;
    std::vector<std::pair<std::string,std::string>> headers(r.headers.begin(),r.headers.end());
    common::http::ClientLimits limits;limits.connectMs=DeadlineMs;limits.totalMs=DeadlineMs;limits.maxBody=MaxBody;
    common::http::Response answer;
    if(!common::http::exchange(ntohl(a.s_addr),unsigned(e.port),common::http::requestText(r.method,r.target,e.address+":"+std::to_string(e.port),headers,r.body),limits,answer))return failure;
    return {answer.status,answer.body};
}
}
