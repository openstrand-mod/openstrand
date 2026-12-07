// The relay (relay.h) with a clock of its own and a network in memory: real players' sides (core/broadcast_client.h
// Client, the only mode) and raw datagrams from addresses that are not players. Who is near whom with hysteresis,
// nothing passed on to players who are far, sources that never said HELLO or are another player's, a datagram of
// version 1 (the retired pairs mode) counted and dropped, silence, the rate cap, the player cap, a lossy link and a
// hundred players.
#include "relay.h"
#include "../core/broadcast_client.h"
#include <cstdio>
#include <cstring>
#include <memory>
#include "../common/test_support.h"
using namespace world;
namespace bc=ds::broadcast;
using ds::relay::Buffer;
static bc::Presence blockOf(const ds::State& s){ds::Packet q;q.kind=ds::Kind::Presence;q.state=s;auto b=ds::encode(q);return bc::presenceOf(b.data());}
static ds::State standing(std::array<double,3> at){ds::State s;s.position=at;s.action=3;return s;}
struct Sim {
    struct Peer {
        uint64_t id=0;std::string nickname,token;RelayAddress address;std::unique_ptr<bc::Client> client;bool silent=false;
        std::array<double,3> at{};bool animated=false;   // animated: the porter stands where he is and his side publishes
        std::vector<ds::relay::RosterEvent> events;std::vector<Buffer> got,sent;
        bool sees(uint64_t other) const {return client->nearby().count(other)!=0;}
        // The update entries of one source that reached this player (only while `Sim::keep`).
        size_t entries(uint64_t source) const {
            size_t n=0;
            for(auto& b:got){bc::Message m;if(bc::parse(b.data(),b.size(),m)!=ds::relay::Error::None||m.type!=bc::Type::Frame)continue;
                for(auto& u:m.frame.entries)n+=u.player==source;}
            return n;}
        std::set<uint64_t> sources() const {
            std::set<uint64_t> out;
            for(auto& b:got){bc::Message m;if(bc::parse(b.data(),b.size(),m)!=ds::relay::Error::None||m.type!=bc::Type::Frame)continue;
                for(auto& u:m.frame.entries)out.insert(u.player);}
            return out;}
    };
    RelayConfig config;std::unique_ptr<Relay> relay;std::vector<std::unique_ptr<Peer>> peers;std::map<RelayAddress,Peer*> byAddress;
    std::deque<std::pair<RelayAddress,Buffer>> up,down;std::map<RelayAddress,std::vector<Buffer>> stray;std::vector<std::string> lines;
    uint64_t now=1000,rng=88172645463325252ull,relaySent=0;unsigned lossPerMille=0;bool keep=true;
    explicit Sim(RelayConfig c={}):config(std::move(c)){if(config.token.empty())config.token="group";start();}
    void start(){
        relay=std::make_unique<Relay>(config,[this](const RelayAddress& a,const uint8_t* d,size_t n){++relaySent;down.push_back({a,Buffer(d,d+n)});});
        relay->log=[this](const std::string& s){lines.push_back(s);};}
    void fresh(Peer& p){   // a game that starts again: a new client, the same id and address
        auto* raw=&p;bc::ClientConfig c;c.id=p.id;c.token=p.token;c.nickname=p.nickname;
        p.client=std::make_unique<bc::Client>(c,[this,raw](const uint8_t* d,size_t n){raw->sent.emplace_back(d,d+n);up.push_back({raw->address,Buffer(d,d+n)});});
        p.client->setPosition(p.at);}
    Peer& add(uint64_t id,const std::string& nickname,std::array<double,3> position,uint32_t area=0,const std::string& token="group"){
        auto p=std::make_unique<Peer>();auto* raw=p.get();p->address={0x0a000000u+uint32_t(peers.size())+1,uint16_t(40000+peers.size())};
        p->id=id;p->nickname=nickname;p->token=token;p->at=position;fresh(*p);
        p->client->setPosition(position,area);byAddress[p->address]=raw;peers.push_back(std::move(p));return *raw;}
    bool lost(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng%1000<lossPerMille;}
    void pump(){
        while(!up.empty()||!down.empty()){
            if(!up.empty()){auto d=std::move(up.front());up.pop_front();if(!lost())relay->receive(d.first,d.second.data(),d.second.size(),now);continue;}
            auto d=std::move(down.front());down.pop_front();
            auto it=byAddress.find(d.first);if(it==byAddress.end()){stray[d.first].push_back(d.second);continue;}
            if(lost())continue;
            auto& p=*it->second;if(keep)p.got.push_back(d.second);
            p.client->receive(d.second.data(),d.second.size(),now);
            for(auto& e:p.client->takeEvents())p.events.push_back(e);}
    }
    void raw(const RelayAddress& from,const Buffer& b){relay->receive(from,b.data(),b.size(),now);pump();}
    void step(uint64_t ms=100){
        now+=ms;
        for(auto& p:peers)if(!p->silent){
            if(p->animated)p->client->setLocal(standing(p->at),true,false,now,false);
            p->client->tick(now);for(auto& e:p->client->takeEvents())p->events.push_back(e);}
        pump();relay->tick(now);pump();}
    void clear(){for(auto& p:peers)p->got.clear();}
    void run(uint64_t ms){for(uint64_t t=0;t<ms;t+=100)step();}
    void move(Peer& p,std::array<double,3> position,uint32_t area=0){p.at=position;p.client->setPosition(position,area);run(1000);}
};
static Buffer helloFrom(uint64_t id,const std::string& token,std::array<double,3> position,uint32_t sequence=1){
    bc::Hello h;h.base.id=id;h.base.token=token;h.base.nickname="raw";h.base.sequence=sequence;h.base.havePosition=true;h.base.position=position;h.game=ds::GameBuild;return bc::encode(h);}
static Buffer publishRaw(uint64_t player,uint32_t sequence,uint64_t stamp,std::array<double,3> at){
    auto block=blockOf(standing(at));bc::Update u;u.player=player;u.sequence=sequence;u.stamp=stamp;u.parts=bc::HasPresence;u.presence=block.data();return bc::encodePublish(u);}
static const RelayAddress Stranger{0xc0a80063u,5555};

static void nearAndFar(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{300,0,0});
    s.run(1000);CHECK(a.client->online()&&b.client->online()&&s.relay->players()==2);
    CHECK(a.client->welcome().base.enterMetres==150&&a.client->welcome().base.leaveMetres==200&&a.client->welcome().base.timeoutSeconds==10);
    CHECK(!a.sees(2)&&!b.sees(1)&&a.events.empty());
    // In at 150 m, out past 200 m: between the two nothing changes either way.
    s.move(b,{160,0,0});CHECK(!a.sees(2)&&!s.relay->areNear(1,2));
    s.move(b,{150.5,0,0});CHECK(!a.sees(2));
    s.move(b,{150,0,0});CHECK(a.sees(2)&&b.sees(1)&&s.relay->areNear(1,2)&&s.relay->areNear(2,1)&&s.relay->shows(1,2)&&s.relay->shows(2,1));
    CHECK(a.events.size()==1&&a.events[0].enter&&a.events[0].id==2&&a.events[0].nickname=="Bob"&&b.events.size()==1&&b.events[0].nickname=="Ann");
    CHECK(a.client->welcome().base.nearby==1);
    s.move(b,{175,0,0});s.move(b,{199,0,0});s.move(b,{200,0,0});CHECK(a.sees(2)&&b.sees(1)&&a.events.size()==1);
    s.move(b,{200.5,0,0});CHECK(!a.sees(2)&&!b.sees(1)&&!s.relay->areNear(1,2)&&a.events.size()==2&&!a.events[1].enter&&a.events[1].id==2&&b.events.size()==2);
    s.move(b,{199,0,0});s.move(b,{151,0,0});CHECK(!a.sees(2)&&a.events.size()==2);
    // Distance is in three dimensions: 120 m along and 100 m up is 156 m.
    s.move(b,{120,100,0});CHECK(!a.sees(2));s.move(b,{120,80,0});CHECK(a.sees(2));
    // The other one moving away counts the same.
    s.move(a,{-90,0,0});CHECK(!a.sees(2)&&!b.sees(1));
    // Another area is another map: never near, however close. No position: near nobody.
    s.move(a,{120,80,0},7);CHECK(!a.sees(2));s.move(b,{120,80,0},7);CHECK(a.sees(2)&&b.sees(1));
    s.move(b,{120,80,0},8);CHECK(!a.sees(2)&&!b.sees(1));s.move(a,{120,80,0},8);CHECK(a.sees(2));
    b.client->clearPosition();s.run(1000);CHECK(!a.sees(2)&&!b.sees(1)&&s.relay->known(2));
    b.client->setPosition({120,80,0},8);s.run(1000);CHECK(a.sees(2)&&b.sees(1));
}
static void updates(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{50,0,0});auto& c=s.add(3,"Cy",{1000,0,0});
    a.animated=b.animated=c.animated=true;
    s.run(1500);CHECK(a.sees(2)&&b.sees(1)&&!a.sees(3)&&!c.sees(1));
    // Near: the updates arrive, marked with who sent them; far: none, and nothing of a far player comes back.
    CHECK(b.entries(1)>0&&a.entries(2)>0&&a.entries(1)==0&&c.entries(1)==0&&a.entries(3)==0&&b.entries(3)==0);
    CHECK(c.sources().empty());
    // Once they part, nothing more goes through, in either direction.
    s.move(b,{500,0,0});CHECK(!a.sees(2));
    s.clear();s.run(1000);CHECK(b.entries(1)==0&&a.entries(2)==0);
    s.move(b,{50,0,0});CHECK(a.sees(2)&&b.sees(1));s.clear();s.run(1000);CHECK(b.entries(1)>0&&a.entries(2)>0);
    // A source that never said HELLO: dropped, whatever it names; nothing is answered.
    auto sent=s.relaySent;auto unknown=s.relay->stats().unknownSource;s.clear();
    s.raw(Stranger,publishRaw(2,1,s.now,{50,0,0}));s.raw(Stranger,publishRaw(1,1,s.now,{0,0,0}));
    CHECK(s.relaySent==sent&&s.relay->stats().unknownSource==unknown+2&&s.stray.empty()&&c.sources().empty());
    // A player naming another player than his address: counted and dropped.
    auto spoofed=s.relay->stats().spoofed;s.raw(a.address,publishRaw(2,900,s.now,{9,9,9}));CHECK(s.relay->stats().spoofed==spoofed+1);
    // HELLO without the group's token: not a player, no answer, and what it publishes still goes nowhere.
    s.raw(Stranger,helloFrom(9,"wrong",{0,0,0}));s.raw(Stranger,helloFrom(9,"",{0,0,0}));s.raw(Stranger,helloFrom(9,"groupX",{0,0,0}));s.raw(Stranger,helloFrom(9,"grou",{0,0,0}));
    CHECK(!s.relay->known(9)&&s.relay->players()==3&&s.relaySent==sent&&s.stray.empty()&&s.relay->stats().badToken==4);
    s.raw(Stranger,publishRaw(9,1,s.now,{0,0,0}));CHECK(s.relaySent==sent&&s.stray.empty());
    // HELLO with the token for a player who is here, from another address: refused, and the player keeps his address.
    s.raw(Stranger,helloFrom(1,"group",{50,0,0},5000));
    CHECK(s.stray[Stranger].size()==1);
    {bc::Message m;auto& r=s.stray[Stranger][0];CHECK(bc::parse(r.data(),r.size(),m)==ds::relay::Error::None&&m.type==bc::Type::Refused&&m.refused.reason==bc::Refusal::IdInUse&&m.refused.id==1&&m.refused.sequence==5000);}
    s.run(1000);CHECK(s.relay->known(1)&&a.sees(2)&&b.entries(1)>0&&s.stray[Stranger].size()==1);
    // Garbage and messages meant for players: counted, never answered.
    sent=s.relaySent;auto malformed=s.relay->stats().malformed,wrong=s.relay->stats().wrongMode;
    s.raw(a.address,Buffer(ds::relay::MaxDatagram+1,0x44));s.raw(a.address,Buffer(5,0));s.raw(Stranger,Buffer(700,0xff));
    {bc::Welcome w;w.base.id=2;w.base.stream=1;s.raw(a.address,bc::encode(w));   // the server's own type
     ds::relay::Welcome v1;v1.id=2;v1.stream=1;s.raw(a.address,ds::relay::encode(v1));}   // version 1
    CHECK(s.relaySent==sent&&s.relay->stats().malformed==malformed+4&&s.relay->stats().wrongMode==wrong+1);
    // Version 1, the retired pairs mode: neither its HELLO nor its DATA does anything, from anyone, and nothing is answered.
    {ds::relay::Hello h;h.id=9;h.token="group";h.nickname="Pat";h.havePosition=true;h.position={0,0,8};
     wrong=s.relay->stats().wrongMode;s.raw(Stranger,ds::relay::encode(h));s.raw(a.address,ds::relay::encode(h));
     auto data=ds::relay::encode(h);data[6]=5;s.raw(Stranger,data);s.raw(b.address,data);
     CHECK(s.relay->stats().wrongMode==wrong+4&&s.relaySent==sent&&s.stray.size()==1&&s.stray.count(Stranger)&&!s.relay->known(9)&&s.relay->players()==3);}
}
static void silenceAndBye(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{50,0,0});auto& c=s.add(3,"Cy",{0,50,0});
    a.animated=b.animated=true;
    s.run(1000);CHECK(a.sees(2)&&a.sees(3)&&b.sees(3)&&s.relay->players()==3);
    // Ten seconds without HELLO: gone, and the others are told. Updates alone do not keep a player.
    b.silent=true;auto start=s.now;uint32_t sequence=1000;
    while(s.now-start<9000){s.step();s.raw(b.address,publishRaw(2,++sequence,s.now,{50,0,0}));}
    CHECK(s.relay->known(2)&&a.sees(2)&&a.entries(2)>0);
    s.run(2000);CHECK(!s.relay->known(2)&&s.relay->players()==2&&!a.sees(2)&&!c.sees(2)&&a.sees(3)&&s.relay->stats().timedOut==1);
    CHECK(!a.events.empty()&&!a.events.back().enter&&a.events.back().id==2);
    auto got=a.entries(2);s.raw(b.address,publishRaw(2,++sequence,s.now,{50,0,0}));s.run(200);CHECK(a.entries(2)==got);   // his address is forgotten with him
    // He comes back: a new start, everyone near again; his own side noticed the silence and forgot them in between.
    b.silent=false;s.run(1000);CHECK(s.relay->known(2)&&a.sees(2)&&b.sees(1)&&b.sees(3)&&c.sees(2));
    // BYE: at once.
    c.client->bye();c.silent=true;s.pump();CHECK(!s.relay->known(3)&&!a.sees(3)&&!b.sees(3)&&c.client->nearby().empty());
    // A BYE from someone else's address, or with the wrong token, removes nobody.
    {ds::relay::Bye y;y.id=1;y.token="group";s.raw(Stranger,bc::encodeBye(y));s.raw(b.address,bc::encodeBye(y));y.token="x";s.raw(a.address,bc::encodeBye(y));}
    CHECK(s.relay->known(1)&&a.sees(2));
    // The same address under a new id is the same sender again: the old player goes.
    s.raw(b.address,helloFrom(77,"group",{0,0,0}));CHECK(!s.relay->known(2)&&s.relay->known(77)&&s.relay->areNear(1,77)&&!s.relay->areNear(1,2));
    CHECK(s.lines.size()>=6);
}
static void rateCap(){
    RelayConfig config;config.broadcastRate=200;
    Sim s(config);auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{50,0,0});
    s.run(3000);CHECK(a.sees(2));
    // A burst far over the cap (200 a second): about a second's worth gets through, no more.
    auto before=s.relay->stats().published,dropped=s.relay->stats().rateDropped;
    for(unsigned i=0;i<2000;++i)s.raw(a.address,publishRaw(1,10000+i,s.now-1900+i,{0,0,0}));
    auto passed=s.relay->stats().published-before;CHECK(passed>=150&&passed<=200&&s.relay->stats().rateDropped-dropped==2000-passed);
    // It does not cost the other player anything, and after a second the sender may send again.
    CHECK(b.client->online()&&s.relay->stats().rateDropped-dropped==2000-passed);
    s.run(1000);CHECK(a.sees(2)&&s.relay->known(1));
    before=s.relay->stats().published;dropped=s.relay->stats().rateDropped;for(unsigned i=0;i<50;++i)s.raw(a.address,publishRaw(1,20000+i,s.now-1000+i,{0,0,0}));
    CHECK(s.relay->stats().published-before==50&&s.relay->stats().rateDropped==dropped);
    // A steady 100 a second for ten seconds is under the cap: all of it is taken.
    before=s.relay->stats().published;dropped=s.relay->stats().rateDropped;uint32_t sequence=30000;
    for(unsigned t=0;t<100;++t){s.step();for(unsigned i=0;i<10;++i)s.raw(a.address,publishRaw(1,++sequence,s.now+i-500,{0,0,0}));}
    CHECK(s.relay->stats().published-before==1000&&s.relay->stats().rateDropped==dropped);
}
static void playerCap(){
    RelayConfig c;c.maxPlayers=3;Sim s(c);
    auto& a=s.add(1,"A",{0,0,0});s.add(2,"B",{1,0,0});s.add(3,"C",{2,0,0});s.run(1000);
    auto& d=s.add(4,"D",{3,0,0});s.run(1000);
    CHECK(s.relay->players()==3&&!s.relay->known(4)&&!d.client->online()&&d.client->refusal()==bc::Refusal::Full&&!a.sees(4)&&d.client->nearby().empty());
    a.client->bye();a.silent=true;s.run(1000);CHECK(s.relay->known(4)&&d.client->online()&&d.client->refusal()==bc::Refusal::None&&d.sees(2)&&d.sees(3));
    for(auto bad:{0.,0.5,300.}){RelayConfig x;x.token="t";x.enterMetres=bad;bool refused=false;try{Relay r(x,[](const RelayAddress&,const uint8_t*,size_t){});}catch(const std::invalid_argument&){refused=true;}CHECK(refused);}
    {RelayConfig x;x.token="not a token";bool refused=false;try{Relay r(x,[](const RelayAddress&,const uint8_t*,size_t){});}catch(const std::invalid_argument&){refused=true;}CHECK(refused);}
    {RelayConfig x;x.maxPlayers=RelayPlayersMax+1;bool refused=false;try{Relay r(x,[](const RelayAddress&,const uint8_t*,size_t){});}catch(const std::invalid_argument&){refused=true;}CHECK(refused);}
}
static void helloFlood(){
    // HELLOs from addresses no player has are checked against the server's tokens (the world's lock in the server):
    // each address has a share (8 at once, 4 a second) and all of them together 400 at once, 200 a second (review X6).
    RelayConfig c;size_t asked=0;c.admit=[&asked](uint64_t,const std::string& t){++asked;return t=="group";};Sim s(c);
    auto& a=s.add(1,"Ann",{0,0,0});s.run(1000);CHECK(s.relay->known(1));
    const auto bad=s.relay->stats().badToken;asked=0;
    for(int i=0;i<20;++i)s.raw(Stranger,helloFrom(9,"wrong",{0,0,0}));
    CHECK(asked==8&&s.relay->stats().badToken==bad+8&&s.relay->stats().helloDropped==12);
    // Another address still has its share, and a player's own HELLOs are never counted.
    s.add(2,"Bob",{50,0,0});s.run(1000);CHECK(s.relay->known(2)&&a.sees(2)&&s.relay->stats().helloDropped==12);
    // A second later the flooding address has four more.
    asked=0;for(int i=0;i<10;++i)s.raw(Stranger,helloFrom(9,"wrong",{0,0,0}));CHECK(asked==4);
    // Many addresses at once: 400 are checked, the rest dropped until the shared bucket fills again.
    s.now+=10000;asked=0;
    for(uint32_t i=0;i<500;++i)s.raw(RelayAddress{0x0a000000u+i,7000},helloFrom(9,"wrong",{0,0,0}));
    CHECK(asked==400);
    // Loopback is never bounded: copies on one PC, tests and stand-ins all come from 127.x.
    s.now+=10000;asked=0;for(int i=0;i<20;++i)s.raw(RelayAddress{0x7f000001u,7001},helloFrom(9,"wrong",{0,0,0}));CHECK(asked==20);
}
static void lateHello(){
    // A HELLO that arrives after a later one says where the player was: it must not bring him back.
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{50,0,0});
    s.run(1000);CHECK(a.sees(2));auto old=b.sent.back();
    {bc::Message m;CHECK(bc::parse(old.data(),old.size(),m)==ds::relay::Error::None&&m.type==bc::Type::Hello&&m.hello.base.stream!=0);}
    s.move(b,{900,0,0});CHECK(!a.sees(2));auto events=a.events.size();
    s.raw(b.address,old);s.run(300);CHECK(!a.sees(2)&&!s.relay->areNear(1,2)&&a.events.size()==events);
}
static void restarts(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{50,0,0});auto& c=s.add(3,"Cy",{0,50,0});
    a.animated=true;
    s.run(1000);CHECK(a.sees(2)&&a.sees(3));
    // The server starts again and knows nobody: every player is told who is near once more, and updates flow again.
    s.config.seed=5000;s.start();s.run(1500);
    CHECK(s.relay->players()==3&&a.sees(2)&&a.sees(3)&&b.sees(1)&&b.sees(3)&&c.sees(1)&&c.sees(2));
    s.clear();s.run(1000);CHECK(b.entries(1)>0&&c.entries(1)>0);
    // A player's game starts again on the same address (a fixed port): it asks for everything, the others see no change.
    auto events=a.events.size();
    s.fresh(b);s.run(1500);
    CHECK(b.sees(1)&&b.sees(3)&&b.client->nearby().size()==2&&a.events.size()==events&&a.sees(2));
}
static void hundred(){
    RelayConfig config;config.maxPlayers=128;Sim s(config);const unsigned N=100;s.keep=false;
    for(unsigned i=0;i<N;++i)s.add(1000+i,"Sam "+std::to_string(i),{40.*i,0,0});
    auto verify=[&](const char* phase,double spacing){
        unsigned wrong=0,pairs=0;
        for(unsigned i=0;i<N;++i)for(unsigned j=0;j<N;++j){
            if(i==j)continue;
            bool expect=spacing*(i>j?i-j:j-i)<=150;pairs+=expect;
            if(s.peers[i]->sees(1000+j)!=expect||s.relay->areNear(1000+i,1000+j)!=expect||s.relay->shows(1000+i,1000+j)!=expect)++wrong;}
        if(wrong)std::fprintf(stderr,"relay oracle: %s: %u of the roster entries are wrong\n",phase,wrong),++failures;
        // Every player publishes: the updates each one gets come from the players near him and nobody else (far
        // players get nothing of each other, however much each sends).
        for(auto& p:s.peers){p->got.clear();p->animated=true;}
        s.keep=true;s.run(1000);s.keep=false;
        unsigned delivered=0;
        for(unsigned i=0;i<N;++i){
            auto from=s.peers[i]->sources();delivered+=unsigned(from.size());
            std::set<uint64_t> near;for(auto& n:s.peers[i]->client->nearby())near.insert(n.first);
            if(from!=near)++wrong;}
        for(auto& p:s.peers)p->animated=false,p->client->setLocal(standing(p->at),false,false,s.now,false);
        if(wrong||delivered!=pairs)std::fprintf(stderr,"relay oracle: %s: %u wrong deliveries, %u of %u delivered\n",phase,wrong,delivered,pairs),++failures;
    };
    // A line of players 40 m apart, on a link that loses three datagrams in ten each way: the roster still comes out right.
    s.lossPerMille=300;s.run(30000);s.lossPerMille=0;s.run(3000);
    CHECK(s.relay->players()==N);verify("line",40);
    // Everyone walks to one place (99 near each), then far apart (nobody near), still on the lossy link.
    for(auto& p:s.peers){p->at={5,0,5};p->client->setPosition(p->at);}
    s.lossPerMille=300;s.run(30000);s.lossPerMille=0;s.run(3000);verify("crowd",0);
    CHECK(s.peers[17]->client->nearby().size()==N-1&&s.peers[17]->client->nearby().at(1042)=="Sam 42"&&s.peers[17]->client->welcome().base.nearby==N-1);
    for(unsigned i=0;i<N;++i){s.peers[i]->at={1000.*i-50000,0,0};s.peers[i]->client->setPosition(s.peers[i]->at);}
    s.lossPerMille=300;s.run(30000);s.lossPerMille=0;s.run(3000);verify("apart",1000);
    CHECK(s.relay->players()==N&&s.relay->stats().timedOut==0);
    // Every ENTER had its LEAVE, in that order, for every player.
    unsigned unbalanced=0;
    for(auto& p:s.peers){std::set<uint64_t> in;for(auto& e:p->events){if(e.enter?!in.insert(e.id).second:!in.erase(e.id))++unbalanced;}unbalanced+=unsigned(in.size());}
    CHECK(unbalanced==0);
}
// Where each player is, for the server's collections (RelayConfig::spotted): only a player who says where he is.
static void spots(){
    RelayConfig config;std::map<uint64_t,std::array<double,3>> got;std::map<uint64_t,bool> yaw;
    config.spotted=[&](uint64_t id,uint32_t,const std::array<double,3>& at,bool haveYaw,double,const std::string&){got[id]=at;yaw[id]=haveYaw;};
    Sim s(config);auto& a=s.add(1,"Ann",{10,2,30});auto& b=s.add(2,"Bob",{0,0,0});b.client->clearPosition();
    (void)a;s.run(2500);
    CHECK(got.count(1)&&got[1]==(std::array<double,3>{10,2,30})&&!yaw[1]);
    CHECK(!got.count(2));
}
static void onlineNames(){
    RelayConfig config;std::vector<std::vector<std::string>> told;config.online=[&](std::vector<std::string> n){told.push_back(std::move(n));};
    Sim s(config);s.step();CHECK(told.size()==1&&told[0].empty());         // said once at the start, even with nobody on
    auto& b=s.add(2,"Bob",{0,0,0});s.add(1,"Ann",{9000,0,0});s.run(1500);    // near each other or not, everyone counts
    CHECK(told.back()==(std::vector<std::string>{"Ann","Bob"}));const size_t n=told.size();
    s.run(2000);CHECK(told.size()==n);                                       // nothing new, nothing said
    b.silent=true;s.run(s.config.timeoutMs+1000);CHECK(told.back()==(std::vector<std::string>{"Ann"}));
}
int main(){
    onlineNames();spots();nearAndFar();updates();silenceAndBye();rateCap();playerCap();helloFlood();lateHello();restarts();hundred();
    if(failures)return 1;
    std::puts("relay tests passed");return 0;
}
