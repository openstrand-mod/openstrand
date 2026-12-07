// The in-memory network of presence_test.cpp, shared with the other linked-server tests (link_signals_test.cpp,
// region_link_test.cpp, fight_link_test.cpp): relays on clocks of their own, linked to each other, with real
// players' sides (core/broadcast_client.h Client) on each.
#pragma once
#include "relay.h"
#include "../core/broadcast_client.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include "../common/test_support.h"
using namespace world;
namespace bc=ds::broadcast;
using ds::relay::Buffer;
inline bc::BuildId buildOf(uint8_t seed){bc::BuildId b{};for(size_t i=0;i<b.size();++i)b[i]=uint8_t(seed+i);return b;}
inline std::function<ds::State(double)> circle(std::array<double,3> centre){
    return [centre](double t){double a=t*0.75;ds::State s;s.position={centre[0]+2*std::cos(a),centre[1],centre[2]+2*std::sin(a)};
        s.velocity={-1.5*std::sin(a),0,1.5*std::cos(a)};s.yaw=0.5;s.action=3;s.phase=0.25;return s;};}
inline std::function<ds::State(double)> standing(std::array<double,3> at){return [at](double){ds::State s;s.position=at;s.action=3;return s;};}
inline double distance(const std::array<double,3>& a,const std::array<double,3>& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);}
inline std::string nameShown(const bc::Client& c,uint64_t source){
    auto* b=c.state(source,bc::StateKind::Name);if(!b)return "(none)";auto n=presence::nameOf(b->data(),b->size());return n?*n:"(not a name)";}

struct Net {
    struct Server {std::string name;RelayAddress address;int64_t skew=0;RelayConfig config;std::unique_ptr<Relay> relay;uint32_t seed=1;
                   uint64_t clock(uint64_t now) const {return uint64_t(int64_t(now)+skew);}};
    struct Peer {
        uint64_t id=0;Server* server=nullptr;RelayAddress address;int64_t skew=0;bool silent=false;uint32_t area=0;
        std::unique_ptr<bc::Client> client;bc::BuildId build{};uint32_t game=ds::GameBuild;std::string nickname;
        std::function<ds::State(double)> pose;bool jump=false,animate=false;unsigned pulses=0;
        std::vector<std::pair<uint64_t,unsigned>> pulsesSent;std::map<uint64_t,std::set<unsigned>> pulsesGot;
        std::vector<Buffer> got;
        uint64_t clock(uint64_t now) const {return uint64_t(int64_t(now)+skew);}
        bool sees(uint64_t other) const {return client->nearby().count(other)!=0;}
        std::string nickOf(uint64_t other) const {auto it=client->nearby().find(other);return it==client->nearby().end()?"":it->second;}
        size_t entries(uint64_t source,uint8_t parts=0) const {
            size_t n=0;
            for(auto& b:got){bc::Message m;if(bc::parse(b.data(),b.size(),m)!=ds::relay::Error::None||m.type!=bc::Type::Frame)continue;
                for(auto& u:m.frame.entries)if(u.player==source&&(u.parts&parts)==parts)++n;}
            return n;}
    };
    struct Datagram {RelayAddress from,to;Buffer bytes;};
    uint64_t now=100000;std::vector<std::unique_ptr<Server>> servers;std::vector<std::unique_ptr<Peer>> peers;
    std::map<RelayAddress,Server*> serverAt;std::map<RelayAddress,Peer*> peerAt;std::deque<Datagram> queue;
    std::function<bool(const Datagram&)> drop;   // between servers: true drops it
    std::vector<Datagram> between;                // every datagram between servers that was delivered
    uint64_t lost=0;
    Server& server(const std::string& name,int64_t skew){
        auto s=std::make_unique<Server>();s->name=name;s->skew=skew;s->address={0x0a640000u+uint32_t(servers.size())+1,9000};
        s->config.token="group";s->config.serverId="server"+name;s->config.seed=uint32_t(11+servers.size()*31);s->seed=s->config.seed;
        serverAt[s->address]=s.get();servers.push_back(std::move(s));return *servers.back();}
    // A link both ways; `known`: each side is given the other's address (false: only `a` is, `b` learns it).
    void link(Server& a,Server& b,const std::string& key,uint32_t budget=250000,size_t players=64,bool known=true){
        RelayLink x;x.name=b.name;x.key=key;x.peer=b.address;x.budget=budget;x.players=players;a.config.links.push_back(x);
        RelayLink y;y.name=a.name;y.key=key;if(known)y.peer=a.address;y.budget=budget;y.players=players;b.config.links.push_back(y);}
    void start(Server& s){
        auto* raw=&s;s.relay=std::make_unique<Relay>(s.config,[this,raw](const RelayAddress& to,const uint8_t* d,size_t n){queue.push_back({raw->address,to,Buffer(d,d+n)});});}
    void startAll(){for(auto& s:servers)start(*s);}
    void restart(Server& s){s.config.seed+=1000;start(s);}
    Peer& add(Server& s,uint64_t id,const std::string& nickname,std::array<double,3> at,bc::BuildId build=buildOf(1),uint32_t game=ds::GameBuild){
        auto p=std::make_unique<Peer>();auto* raw=p.get();p->id=id;p->server=&s;p->nickname=nickname;p->build=build;p->game=game;
        p->address={0x0b000000u+uint32_t(peers.size())+1,uint16_t(40000+peers.size())};p->skew=int64_t((peers.size()*7919)%6000)-3000;
        peerAt[p->address]=raw;peers.push_back(std::move(p));fresh(*raw);raw->client->setPosition(at);raw->pose=standing(at);return *raw;}
    void fresh(Peer& p){   // a game that started again: a new client, the same id and address
        bc::ClientConfig c;c.id=p.id;c.token="group";c.nickname=p.nickname;c.build=p.build;c.game=p.game;
        auto* raw=&p;p.client=std::make_unique<bc::Client>(c,[this,raw](const uint8_t* d,size_t n){queue.push_back({raw->address,raw->server->address,Buffer(d,d+n)});});
        p.client->setState(bc::StateKind::Name,presence::nameBlob(p.nickname));}   // the name, as the mod posts it (mod/crowd.h)
    void deliver(Datagram d){
        if(auto s=serverAt.find(d.to);s!=serverAt.end()){
            if(serverAt.count(d.from)){if(drop&&drop(d)){++lost;return;}between.push_back(d);}
            if(s->second->relay)s->second->relay->receive(d.from,d.bytes.data(),d.bytes.size(),s->second->clock(now));
            return;}
        auto p=peerAt.find(d.to);if(p==peerAt.end())return;
        auto& peer=*p->second;if(peer.silent)return;peer.got.push_back(d.bytes);
        peer.client->receive(d.bytes.data(),d.bytes.size(),peer.clock(now));peer.client->takeEvents();}
    void pump(){while(!queue.empty()){auto d=std::move(queue.front());queue.pop_front();deliver(std::move(d));}}
    void raw(const RelayAddress& from,Server& to,const Buffer& b){to.relay->receive(from,b.data(),b.size(),to.clock(now));pump();}
    void step(uint64_t ms=10){
        now+=ms;
        for(auto& p:peers){
            if(p->silent)continue;
            uint64_t t=p->clock(now);
            auto s=p->pose(double(now)/1000.);p->client->setPosition(s.position,p->area);p->client->setLocal(s,true,false,t,p->jump);p->jump=false;
            if(p->animate){
                ds::Animation a;a.held[0]=1;a.floats[0]=float(now%1000)/1000.f;unsigned k=p->pulses%256;a.rose[k/8]=uint8_t(1u<<(k%8));
                if(p->client->offerAnimation(a,t)){p->pulsesSent.push_back({now,k});++p->pulses;}}
            p->client->tick(t);}
        pump();
        for(auto& s:servers)if(s->relay)s->relay->tick(s->clock(now));
        pump();
        for(auto& p:peers)if(p->client&&!p->silent)for(auto& near:p->client->nearby()){
            auto a=p->client->takeAnimation(near.first,p->clock(now));if(!a)continue;
            for(unsigned k=0;k<256;++k)if(a->animation.rose[k/8]&(1u<<(k%8)))p->pulsesGot[near.first].insert(k);}
    }
    void run(uint64_t ms){for(uint64_t t=0;t<ms;t+=10)step();}
    template<class F> bool until(F done,uint64_t ms){for(uint64_t t=0;t<ms;t+=10){if(done())return true;step();}return done();}
    void clear(){for(auto& p:peers)p->got.clear();}
    // The update entries of one player in the FRAMEs between two servers (opened with the link's key).
    size_t carried(const Server& from,const std::string& key,uint64_t source) const {
        size_t n=0;auto k=presence::keyOf(key);
        for(auto& d:between){if(!(d.from==from.address))continue;
            presence::Header h;const uint8_t* body=nullptr;size_t size=0;
            if(!presence::open(d.bytes.data(),d.bytes.size(),k,h,body,size)||h.type!=presence::Type::Frame)continue;
            bc::Message m;if(bc::parse(body,size,m)!=ds::relay::Error::None)continue;
            for(auto& u:m.frame.entries)n+=u.player==source;}
        return n;}
};
