#include "http.h"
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
bool message(Socket s,std::string& first,Headers& headers,std::string& body,size_t cap,int64_t deadline){
    std::string in;char chunk[4096];size_t end;
    auto more=[&]{if(!ready(s,false,deadline))return false;int n=recv(s,chunk,sizeof chunk,0);if(n<=0)return false;in.append(chunk,size_t(n));return true;};
    while((end=in.find("\r\n\r\n"))==std::string::npos){if(in.size()>MaxHeader||!more())return false;}
    if(end>MaxHeader)return false;
    std::istringstream head(in.substr(0,end));std::string row;
    if(!std::getline(head,first))return false;
    if(!first.empty()&&first.back()=='\r')first.pop_back();
    while(std::getline(head,row)){
        if(!row.empty()&&row.back()=='\r')row.pop_back();
        auto colon=row.find(':');if(colon==std::string::npos||colon==0)return false;
        auto key=row.substr(0,colon),value=row.substr(colon+1);
        std::transform(key.begin(),key.end(),key.begin(),[](unsigned char c){return char(std::tolower(c));});
        while(!value.empty()&&(value.front()==' '||value.front()=='\t'))value.erase(0,1);
        if(!headers.emplace(key,value).second)return false;}
    if(headers.count("transfer-encoding"))return false;
    auto length=headers.find("content-length");size_t count=0;
    if(length!=headers.end()){
        auto& v=length->second;if(v.empty()||v.size()>8||v.find_first_not_of("0123456789")!=std::string::npos)return false;
        count=size_t(std::stoul(v));if(count>cap)return false;}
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
    std::string first;if(!message(s,first,r.headers,r.body,4096,monotonic()+DeadlineMs))return false;
    std::istringstream line(first);std::string version,extra;
    return bool(line>>r.method>>r.target>>version)&&version=="HTTP/1.1"&&!(line>>extra);
}
void respond(Socket s,const Reply& r){
    send(s,"HTTP/1.1 "+std::to_string(r.status)+" Result\r\nContent-Type: "+r.type+
        "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'self'; frame-ancestors 'none'; base-uri 'none'\r\nContent-Length: "+std::to_string(r.body.size())+"\r\nConnection: close\r\n\r\n"+r.body,monotonic()+DeadlineMs);
}
Reply request(const Endpoint& e,const Request& r){
    Reply failure{502};sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(uint16_t(e.port));
    if(inet_pton(AF_INET,e.address.c_str(),&a.sin_addr)!=1)return failure;
    Socket s=socket(AF_INET,SOCK_STREAM,0);if(s==Invalid)return failure;nonblocking(s);
    const auto deadline=monotonic()+DeadlineMs;
    ::connect(s,reinterpret_cast<sockaddr*>(&a),sizeof a);
    int error=0;
#ifdef _WIN32
    int size=sizeof error;
#else
    socklen_t size=sizeof error;
#endif
    if(!ready(s,true,deadline)||getsockopt(s,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&size)!=0||error){close(s);return failure;}
    std::string out=r.method+" "+r.target+" HTTP/1.1\r\nHost: "+e.address+":"+std::to_string(e.port)+"\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: "+std::to_string(r.body.size())+"\r\n";
    for(auto& h:r.headers)out+=h.first+": "+h.second+"\r\n";
    std::string first,body;Headers headers;
    bool ok=send(s,out+"\r\n"+r.body,deadline)&&message(s,first,headers,body,MaxBody,deadline);close(s);
    if(!ok||!headers.count("content-length"))return failure;
    std::istringstream line(first);std::string version;int status=0;line>>version>>status;
    if((version!="HTTP/1.1"&&version!="HTTP/1.0")||status<100||status>599)return failure;   // a proxy in front of the directory may answer 1.0
    return {status,body};
}
}
