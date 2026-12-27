// The tunnel through Steam without Steam: two sides joined in memory (delay, a full queue and lost datagrams on demand), a real server on
// 127.0.0.1 behind the host's side and real clients at the friend's door. MUTANT_LINK_* must fail here.
#define TEST_LABEL "steamlink"
#include "../common/test_support.h"
#include "steamlink.h"
#include <atomic>
#include <chrono>
#include <cstring>
#include <memory>
#include <thread>
using namespace launcher::steamlink;using namespace common::http::detail;
namespace {
struct Wire {std::deque<std::string> toHost,toFriend;bool full=false,gone=false;size_t most=0;};
sockaddr_in at(unsigned port){sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(uint16_t(port));a.sin_addr.s_addr=htonl(0x7f000001);return a;}
Socket client(unsigned port){Socket s=::socket(AF_INET,SOCK_STREAM,0);auto a=at(port);if(::connect(s,reinterpret_cast<sockaddr*>(&a),sizeof a)){closeSocket(s);return NoSocket;}timeval t{5,0};setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t);return s;}
std::string rest(Socket s){std::string r;char b[70000];for(int n;(n=int(::recv(s,b,sizeof b,0)))>0;)r.append(b,size_t(n));return r;}
bool all(Socket s,const std::string& d){for(size_t i=0;i<d.size();){int n=int(::send(s,d.data()+i,d.size()-i,SendFlags));if(n<=0)return false;i+=size_t(n);}return true;}
// The group's server of the test. The first letter says what it does: e = send back everything once the other side has finished, h = say hello and close,
// s = 8 MB at once, w = wait for the other side's end and count it.
struct Server {
    Socket tcp,udp;unsigned port=0;std::atomic<bool> stop{false};std::atomic<int> ended{0},seen{0};std::thread a,b;std::vector<std::thread> each;
    Server(){
        for(unsigned p=49320;p<49400;++p){tcp=::socket(AF_INET,SOCK_STREAM,0);udp=::socket(AF_INET,SOCK_DGRAM,0);int one=1;setsockopt(tcp,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);auto x=at(p);
            if(!::bind(tcp,reinterpret_cast<sockaddr*>(&x),sizeof x)&&!::bind(udp,reinterpret_cast<sockaddr*>(&x),sizeof x)&&!::listen(tcp,64)){port=p;break;}
            closeSocket(tcp);closeSocket(udp);}
        nonblocking(tcp);nonblocking(udp);
        a=std::thread([this]{while(!stop){pollfd p{tcp,POLLIN,0};if(::poll(&p,1,20)<=0)continue;Socket s=::accept(tcp,nullptr,nullptr);if(s==NoSocket)continue;++seen;each.emplace_back([this,s]{serve(s);});}});
        b=std::thread([this]{while(!stop){pollfd p{udp,POLLIN,0};if(::poll(&p,1,20)<=0)continue;char d[3000];sockaddr_in from{};socklen_t z=sizeof from;int n=int(::recvfrom(udp,d,sizeof d,0,reinterpret_cast<sockaddr*>(&from),&z));if(n<0)continue;
            std::string r=std::to_string(100000+ntohs(from.sin_port)).substr(1)+std::string(d,size_t(n));::sendto(udp,r.data(),r.size(),0,reinterpret_cast<sockaddr*>(&from),z);}});}
    void serve(Socket s){
        timeval t{6,0};setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t);char k=0;if(::recv(s,&k,1,0)!=1){closeSocket(s);return;}
        if(k=='e')all(s,rest(s));
        if(k=='h')all(s,"hello");
        if(k=='s')all(s,std::string(8u<<20,'s'));
        if(k=='w'){char c;while(::recv(s,&c,1,0)>0);++ended;}
        closeSocket(s);}
    ~Server(){stop=true;a.join();b.join();for(auto& t:each)t.join();closeSocket(tcp);closeSocket(udp);}
};
struct Pair {
    Wire w;std::unique_ptr<Tunnel> host,guest;Door door;std::atomic<bool> stop{false};std::thread run;std::atomic<size_t> hostStreams{0},hostFlows{0};std::atomic<bool> block{false};
    Sent send(std::deque<std::string>& q,const uint8_t* d,size_t n,bool reliable){if(w.gone)return Sent::Gone;if(block||q.size()>40)return reliable?Sent::Full:Sent::Yes;q.emplace_back(reinterpret_cast<const char*>(d),n);return Sent::Yes;}
    Pair(unsigned server,const std::string& shown,const std::string& wanted,unsigned from=49400){
        host=std::make_unique<Tunnel>(true,server,wanted,[this](auto d,auto n,bool r){return send(w.toFriend,d,n,r);});
        guest=std::make_unique<Tunnel>(false,0,shown,[this](auto d,auto n,bool r){return send(w.toHost,d,n,r);});
        CHECK(door.open(from,from+60)>=from);guest->begin();
        run=std::thread([this]{int64_t now=1000;while(!stop){
            while(!w.toHost.empty()){auto m=std::move(w.toHost.front());w.toHost.pop_front();host->received(reinterpret_cast<const uint8_t*>(m.data()),m.size());}
            while(!w.toFriend.empty()){auto m=std::move(w.toFriend.front());w.toFriend.pop_front();guest->received(reinterpret_cast<const uint8_t*>(m.data()),m.size());}
            door.step(guest.get());guest->step(now);host->step(now);hostStreams=host->streams();hostFlows=host->flows();w.most=std::max({w.most,host->waiting(),guest->waiting()});
            std::vector<LinkPoll> p;door.collect(p);guest->collect(p);host->collect(p);if(w.toHost.empty()&&w.toFriend.empty())wait(p,1);++now;}});}
    ~Pair(){stop=true;run.join();}
};
template<class F>bool soon(F f,int ms=3000){for(int i=0;i<ms/5;++i){if(f())return true;std::this_thread::sleep_for(std::chrono::milliseconds(5));}return false;}
}
int main(){
    CHECK(proof(1,2)!=proof(1,3)&&proof(1,2)!=proof(2,2)&&proof(1,2)==proof(1,2)&&proof(1,2).size()==64);
    Server server;REQUIRE(server.port);const auto key=proof(7,99);
    {   Pair p(server.port,key,key);const unsigned port=p.door.port();
        CHECK(soon([&]{return p.guest->open();}));
        // Both directions, more than fits in one piece, and the end of one side while the other still talks.
        std::string big(3000000,'x');for(size_t i=0;i<big.size();++i)big[i]=char(i*31>>3);
        Socket s=client(port);REQUIRE(s!=NoSocket);CHECK(all(s,"e"+big));::shutdown(s,SHUT_WR);CHECK(rest(s)==big);closeSocket(s);
        s=client(port);CHECK(all(s,"h")&&rest(s)=="hello");closeSocket(s);
        // Twenty at once, none waits for another's answer.
        std::vector<std::thread> many;std::atomic<int> good{0};
        for(int i=0;i<20;++i)many.emplace_back([&,i]{Socket c=client(port);if(c==NoSocket)return;std::string d(size_t(20000+i*7),char('a'+i));if(all(c,"e"+d)){::shutdown(c,SHUT_WR);good+=rest(c)==d;}closeSocket(c);});
        for(auto& t:many)t.join();
        CHECK(good==20);
        // Somebody who does not read does not fill the memory, nor stop the others.
        Socket lazy=client(port);CHECK(all(lazy,"s"));std::this_thread::sleep_for(std::chrono::milliseconds(300));
        s=client(port);CHECK(all(s,"h")&&rest(s)=="hello");closeSocket(s);CHECK(p.w.most<QueueMax+4*Chunk);
        CHECK(rest(lazy).size()==8u<<20);closeSocket(lazy);
        // The program goes: the server hears of it.
        s=client(port);CHECK(all(s,"w"));CHECK(soon([&]{return p.hostStreams>0;}));closeSocket(s);CHECK(soon([&]{return server.ended==1;}));
        CHECK(soon([&]{return p.hostStreams==0;}));
        // Datagrams: two programs, each its own way there and back.
        Socket u[2];sockaddr_in to=at(port);std::string names[2];
        for(int i=0;i<2;++i){u[i]=::socket(AF_INET,SOCK_DGRAM,0);CHECK(!::connect(u[i],reinterpret_cast<sockaddr*>(&to),sizeof to));timeval t{2,0};setsockopt(u[i],SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t);}
        for(int round=0;round<2;++round)for(int i=0;i<2;++i){std::string d(size_t(1200),char('0'+i));CHECK(::send(u[i],d.data(),d.size(),0)==1200);char b[3000];int n=int(::recv(u[i],b,sizeof b,0));
            CHECK(n==1205&&std::string(b+5,1200)==d);std::string name(b,5);CHECK(!round||name==names[i]);names[i]=name;}
        CHECK(names[0]!=names[1]&&p.hostFlows==2);closeSocket(u[0]);closeSocket(u[1]);
        // Steam takes nothing for a moment: nothing is lost.
        p.block=true;s=client(port);std::string d(100000,'q');CHECK(all(s,"e"+d));::shutdown(s,SHUT_WR);std::this_thread::sleep_for(std::chrono::milliseconds(80));p.block=false;CHECK(rest(s)==d);closeSocket(s);
    }
    {   // Somebody without the invite: not let in, and nothing of the server is touched.
        const int before=server.seen;Pair p(server.port,proof(8,99),key,49470);CHECK(soon([&]{return p.guest->refused();}));CHECK(!p.host->open()&&!p.guest->open());
        Socket s=client(p.door.port());if(s!=NoSocket){all(s,"h");CHECK(rest(s).empty());closeSocket(s);}CHECK(server.seen==before);
        // Nor by leaving out the greeting.
        std::string open;open+=char(Kind::Open);open+=std::string("\1\0\0\0",4);p.host->received(reinterpret_cast<const uint8_t*>(open.data()),open.size());CHECK(p.host->streams()==0);}
    {   // No server there: the program hears it as a connection that ends, soon.
        unsigned nobody=49599;Pair p(nobody,key,key,49530);CHECK(soon([&]{return p.guest->open();}));Socket s=client(p.door.port());REQUIRE(s!=NoSocket);all(s,"h");CHECK(rest(s).empty());closeSocket(s);CHECK(soon([&]{return p.hostStreams==0;}));}
    {   // Two doors on one PC take two ports.
        Door a,b;const auto x=a.open(49640,49660),y=b.open(49640,49660);CHECK(x&&y&&x!=y);a.close();CHECK(!a.port());}
    if(failures)return 1;
    std::puts("steamlink: connections and datagrams through the tunnel, slow readers, a stranger, no server");return 0;
}
