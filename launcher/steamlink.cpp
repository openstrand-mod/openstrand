#include "steamlink.h"
#include "../dist/sha256.h"
#include <algorithm>
#include <cstring>
#ifndef _WIN32
#include <netinet/tcp.h>
#endif
namespace launcher::steamlink {
using namespace common::http::detail;
namespace {
sockaddr_in here(unsigned port){sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(uint16_t(port));a.sin_addr.s_addr=htonl(0x7f000001);return a;}
#ifdef _WIN32
bool later(){const int e=WSAGetLastError();return e==WSAEWOULDBLOCK;}
constexpr int ShutSend=SD_SEND;
#else
bool later(){return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
constexpr int ShutSend=SHUT_WR;
#endif
uint32_t number(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
void number(std::string& s,uint32_t v){for(int k=0;k<4;++k)s+=char(v>>(8*k)&255);}
LinkPoll asked(Socket s,short what){LinkPoll p{};p.fd=s;p.events=what;return p;}
}
int wait(std::vector<LinkPoll>& p,int ms){
#ifdef _WIN32
    if(p.empty()){Sleep(DWORD(ms));return 0;}
    return WSAPoll(p.data(),ULONG(p.size()),ms);
#else
    return ::poll(p.data(),nfds_t(p.size()),ms);
#endif
}
std::string proof(uint32_t secret,uint64_t host){
    const auto text="OpenStrand Steam link 1|"+std::to_string(secret)+"|"+std::to_string(host);
    sha256_ctx c;sha256_init(&c);sha256_update(&c,text.data(),text.size());char h[65];sha256_final_hex(&c,h);return h;}
Tunnel::Tunnel(bool host,unsigned port,std::string p,Send send):host_(host),port_(port),proof_(std::move(p)),send_(std::move(send)){}
Tunnel::~Tunnel(){for(auto& [id,s]:streams_)if(s.s!=NoSocket)closeSocket(s.s);for(auto& [id,f]:flows_)closeSocket(f.s);}
void Tunnel::put(Kind k,uint32_t id,const char* data,size_t n){
    std::string m;m.reserve(5+n);m+=char(k);number(m,id);if(n)m.append(data,n);queued_+=m.size();out_.push_back(std::move(m));}
void Tunnel::flush(){
    while(!gone_&&!out_.empty()){
        const auto& m=out_.front();const auto r=send_(reinterpret_cast<const uint8_t*>(m.data()),m.size(),true);
        if(r==Sent::Gone)gone_=true;
        if(r!=Sent::Yes)return;
        queued_-=m.size();out_.pop_front();}
}
void Tunnel::begin(){put(Kind::Hello,1,proof_.data(),proof_.size());flush();}
void Tunnel::drop(std::map<uint32_t,Stream>::iterator& it,bool tell){
    if(it->second.s!=NoSocket)closeSocket(it->second.s);
    if(tell)put(Kind::Reset,it->first);
    it=streams_.erase(it);}
void Tunnel::accepted(Socket s){
    if(!open_||streams_.size()>=StreamsMax){closeSocket(s);return;}
    nonblocking(s);int one=1;setsockopt(s,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&one),sizeof one);
    Stream v;v.s=s;streams_[++next_]=std::move(v);put(Kind::Open,next_);}
void Tunnel::datagram(uint16_t from,const uint8_t* d,size_t n){
    if(!open_)return;
    std::string m;m+=char(Kind::Datagram);number(m,from);m.append(reinterpret_cast<const char*>(d),n);
    if(send_(reinterpret_cast<const uint8_t*>(m.data()),m.size(),false)==Sent::Gone)gone_=true;}
void Tunnel::received(const uint8_t* p,size_t n){
    if(n<5)return;
    const auto kind=Kind(p[0]);const uint32_t id=number(p+1);p+=5;n-=5;
    if(!open_){
        if(host_&&kind==Kind::Hello&&!refused_){
#ifndef MUTANT_LINK_ANYBODY
            if(std::string(reinterpret_cast<const char*>(p),n)!=proof_){refused_=true;put(Kind::Refused,0);flush();return;}
#endif
            open_=true;put(Kind::Welcome,1);flush();}
        else if(!host_&&kind==Kind::Welcome)open_=true;
        else if(!host_&&kind==Kind::Refused)refused_=true;
        return;}
    if(kind==Kind::Datagram){
        if(id>65535)return;
        if(!host_){if(answer)answer(uint16_t(id),p,n);return;}
        auto it=flows_.find(uint16_t(id));
        if(it==flows_.end()){
            if(flows_.size()>=FlowsMax){auto old=std::min_element(flows_.begin(),flows_.end(),[](auto& a,auto& b){return a.second.used<b.second.used;});closeSocket(old->second.s);flows_.erase(old);}
            Socket s=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(s==NoSocket)return;
            const auto a=here(port_);nonblocking(s);if(::connect(s,reinterpret_cast<const sockaddr*>(&a),sizeof a)){closeSocket(s);return;}
            it=flows_.emplace(uint16_t(id),Flow{s,now_}).first;}
        it->second.used=now_;::send(it->second.s,reinterpret_cast<const char*>(p),int(n),SendFlags);return;}
    if(kind==Kind::Open){
        if(!host_||streams_.count(id))return;
        Socket s=streams_.size()<StreamsMax?::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP):NoSocket;
        if(s==NoSocket){put(Kind::Reset,id);return;}
        nonblocking(s);int one=1;setsockopt(s,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&one),sizeof one);
        const auto a=here(port_);Stream v;v.s=s;v.since=now_;
        if(::connect(s,reinterpret_cast<const sockaddr*>(&a),sizeof a)){if(!common::http::detail::connecting()){closeSocket(s);put(Kind::Reset,id);return;}v.connecting=true;}
        streams_[id]=std::move(v);return;}
    auto it=streams_.find(id);if(it==streams_.end())return;   // under way while this side let the connection go
    auto& v=it->second;
    if(kind==Kind::Data){if(v.in.size()-v.at+n>Window+Chunk){drop(it,true);return;}v.in.append(reinterpret_cast<const char*>(p),n);}   // more than it was allowed: not ours
    else if(kind==Kind::End)v.there=true;
    else if(kind==Kind::Reset)drop(it,false);
    else if(kind==Kind::Credit&&n==4)v.credit=std::min(v.credit+size_t(number(p)),Window);
}
void Tunnel::collect(std::vector<LinkPoll>& p) const {
    for(auto& [id,v]:streams_){
        short e=0;
        if(v.connecting||v.at<v.in.size())e|=POLLOUT;
        if(!v.connecting&&!v.here&&v.credit&&queued_<QueueMax)e|=POLLIN;
        if(e)p.push_back(asked(v.s,e));}
    for(auto& [id,f]:flows_)p.push_back(asked(f.s,POLLIN));}
void Tunnel::step(int64_t now){
    now_=now;flush();
    char b[Chunk];
    for(auto it=streams_.begin();it!=streams_.end();){
        auto& v=it->second;
        if(v.connecting){
            LinkPoll q=asked(v.s,POLLOUT);std::vector<LinkPoll> one{q};
            if(wait(one,0)<=0){if(now-v.since>ConnectMs){drop(it,true);continue;}++it;continue;}
            int e=0;socklen_t z=sizeof e;getsockopt(v.s,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&e),&z);
            if(e||(one[0].revents&(POLLERR|POLLHUP))){drop(it,true);continue;}
            v.connecting=false;}
        bool failed=false;
        while(v.at<v.in.size()){
            const int n=int(::send(v.s,v.in.data()+v.at,int(std::min(v.in.size()-v.at,Chunk)),SendFlags));
            if(n>0){v.at+=size_t(n);v.taken+=size_t(n);continue;}
            failed=!later();break;}
        if(v.at==v.in.size()){v.in.clear();v.at=0;}else if(v.at>=Window/2){v.in.erase(0,v.at);v.at=0;}
#ifndef MUTANT_LINK_NO_CREDIT
        if(v.taken>=Window/4&&!v.there){std::string c;number(c,uint32_t(v.taken));put(Kind::Credit,it->first,c.data(),4);v.taken=0;}
#endif
        if(!failed&&v.there&&v.in.empty()&&!v.shut){::shutdown(v.s,ShutSend);v.shut=true;}
        while(!failed&&!v.here&&v.credit&&queued_<QueueMax){
            const int n=int(::recv(v.s,b,int(std::min(Chunk,v.credit)),0));
            if(n>0){v.credit-=size_t(n);put(Kind::Data,it->first,b,size_t(n));continue;}
            if(!n){v.here=true;put(Kind::End,it->first);break;}
            failed=!later();break;}
        if(failed){drop(it,true);continue;}
        if(v.here&&v.shut){drop(it,false);continue;}
        ++it;}
    for(auto it=flows_.begin();it!=flows_.end();){
        for(int n;(n=int(::recv(it->second.s,b,sizeof b,0)))>0;){
            it->second.used=now;std::string m;m+=char(Kind::Datagram);number(m,it->first);m.append(b,size_t(n));
            if(send_(reinterpret_cast<const uint8_t*>(m.data()),m.size(),false)==Sent::Gone)gone_=true;}
        if(now-it->second.used>FlowIdleMs){closeSocket(it->second.s);it=flows_.erase(it);}else ++it;}
    flush();}
// ---- the friend's side on this PC
Door::~Door(){close();}
void Door::close(){if(tcp_!=NoSocket)closeSocket(tcp_);if(udp_!=NoSocket)closeSocket(udp_);tcp_=udp_=NoSocket;port_=0;}
unsigned Door::open(unsigned first,unsigned last){
    close();
    for(unsigned p=first;p<=last;++p){
        const auto a=here(p);tcp_=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);udp_=::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if(tcp_==NoSocket||udp_==NoSocket){close();return 0;}
#ifndef _WIN32
        int one=1;setsockopt(tcp_,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
#endif
        if(!::bind(tcp_,reinterpret_cast<const sockaddr*>(&a),sizeof a)&&!::bind(udp_,reinterpret_cast<const sockaddr*>(&a),sizeof a)&&!::listen(tcp_,64)){
            nonblocking(tcp_);nonblocking(udp_);return port_=p;}
        close();}
    return 0;}
void Door::collect(std::vector<LinkPoll>& p) const {if(port_){p.push_back(asked(tcp_,POLLIN));p.push_back(asked(udp_,POLLIN));}}
void Door::step(Tunnel* t){
    if(!port_)return;
    const bool through=t&&t->open();
    if(through&&!t->answer)t->answer=[this](uint16_t to,const uint8_t* d,size_t n){if(!port_)return;const auto a=here(to);::sendto(udp_,reinterpret_cast<const char*>(d),int(n),SendFlags,reinterpret_cast<const sockaddr*>(&a),sizeof a);};
    for(Socket s;(s=::accept(tcp_,nullptr,nullptr))!=NoSocket;){if(through)t->accepted(s);else closeSocket(s);}
    char b[65536];sockaddr_in from{};socklen_t z=sizeof from;
    for(;;){
        z=sizeof from;const int n=int(::recvfrom(udp_,b,sizeof b,0,reinterpret_cast<sockaddr*>(&from),&z));
        if(n<0&&later())break;
        if(n<0){
#ifdef _WIN32
            if(WSAGetLastError()==WSAECONNRESET)continue;   // a program on this PC that left: Windows tells it here
#endif
            break;}
        if(through&&n>0)t->datagram(ntohs(from.sin_port),reinterpret_cast<const uint8_t*>(b),size_t(n));}
}
}
