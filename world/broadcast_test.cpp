// The relay's broadcast mode (relay.h, envelope version 2) with a clock of its own and a network in memory: real
// players' sides (core/broadcast_client.h Client, each on a clock of its own) and raw datagrams from players' addresses
// and from addresses that are not players. Every update of a player near, one in an interval beyond the full distance,
// animation only within its distance, a teleport always, the pulses of the samples left out carried by the next one;
// the shown state handed out on ENTER, on a change and on FETCH, and never older; FETCH for a player who is not near;
// a sender naming another player and a sender who never said HELLO; the order and the stamp of updates; players of
// two builds kept apart, and version 1 datagrams (the retired pairs mode) counted and dropped; FRAMEs within the budget and the flush time; 24 players in one place.
// How many one player sees: at most the cap, the nearest, kept while about as near (no flapping), friends first,
// only friends or nobody by choice (the server's record before the HELLO's), state handed out to whoever starts being
// shown, and nothing at all of the players near who are not shown; 100 players in one place with and without a cap.
// Bug marks: one line in the server's log, the mark to the players near who are shown the sender and to nobody else,
// one every 2 s and 30 an hour, nothing from an address that never said HELLO, in another's name, or refused by the keys.
#include "relay.h"
#include <tuple>
#include "../core/broadcast_client.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include "../common/test_support.h"
using namespace world;
namespace bc=ds::broadcast;
using ds::relay::Buffer;
static bc::BuildId buildOf(uint8_t seed){bc::BuildId b{};for(size_t i=0;i<b.size();++i)b[i]=uint8_t(seed+i);return b;}
static bc::Presence blockOf(const ds::State& s){ds::Packet q;q.kind=ds::Kind::Presence;q.state=s;auto b=ds::encode(q);return bc::presenceOf(b.data());}
static ds::State standing(std::array<double,3> at){ds::State s;s.position=at;s.action=3;return s;}
// A porter walking a 2 m circle around `centre` at 1.5 m/s.
static std::function<ds::State(double)> circle(std::array<double,3> centre){
    return [centre](double t){double a=t*0.75;ds::State s;s.position={centre[0]+2*std::cos(a),centre[1],centre[2]+2*std::sin(a)};
        s.velocity={-1.5*std::sin(a),0,1.5*std::cos(a)};s.yaw=0.5;s.action=3;s.phase=0.25;return s;};}
static double distance(const std::array<double,3>& a,const std::array<double,3>& b){return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);}
static const RelayAddress Stranger{0xc0a80063u,5555};

// One FRAME entry as it arrived, copied out of the datagram.
struct Seen {uint64_t source=0,stamp=0,serverTime=0;uint32_t sequence=0;uint8_t parts=0;uint16_t generation=0,flags=0;size_t frameSize=0,frameEntries=0;};
struct Sim {
    struct Peer {
        uint64_t id=0;RelayAddress address;int64_t skew=0;bool silent=false;
        std::unique_ptr<bc::Client> client;
        std::function<ds::State(double)> pose;bool jump=false;   // set: the porter moves, and his side publishes
        bool animate=false;unsigned pulses=0;std::vector<std::pair<uint64_t,unsigned>> pulsesSent;   // (time, pulse) offered and taken
        std::map<uint64_t,std::set<unsigned>> pulsesGot;   // per source: the pulses shown
        std::vector<Buffer> got;   // every datagram the relay sent this player
        uint64_t clock(uint64_t now) const {return uint64_t(int64_t(now)+skew);}
        bool sees(uint64_t other) const {return client->nearby().count(other)!=0;}
        std::vector<Seen> seen(uint64_t source=0) const {
            std::vector<Seen> out;
            for(auto& b:got){bc::Message m;if(bc::parse(b.data(),b.size(),m)!=ds::relay::Error::None||m.type!=bc::Type::Frame)continue;
                for(auto& u:m.frame.entries){if(source&&u.player!=source)continue;
                    Seen s;s.source=u.player;s.sequence=u.sequence;s.stamp=u.stamp;s.serverTime=m.frame.serverTime;s.parts=u.parts;s.generation=u.generation;
                    s.flags=u.presence?bc::presenceFlags(u.presence):0;s.frameSize=b.size();s.frameEntries=m.frame.entries.size();out.push_back(s);}}
            return out;}
        size_t count(bc::Type t,uint64_t source=0) const {
            size_t n=0;for(auto& b:got){bc::Message m;if(bc::parse(b.data(),b.size(),m)==ds::relay::Error::None&&m.type==t&&(!source||t!=bc::Type::Share||m.share.source==source))++n;}return n;}
    };
    RelayConfig config;std::unique_ptr<Relay> relay;std::vector<std::unique_ptr<Peer>> peers;std::map<RelayAddress,Peer*> byAddress;
    std::deque<std::pair<RelayAddress,Buffer>> up,down;std::map<RelayAddress,std::vector<Buffer>> stray;
    uint64_t now=100000,relaySent=0;
    explicit Sim(RelayConfig c={}):config(std::move(c)){
        if(config.token.empty())config.token="group";
        relay=std::make_unique<Relay>(config,[this](const RelayAddress& a,const uint8_t* d,size_t n){++relaySent;down.push_back({a,Buffer(d,d+n)});});}
    Peer& place(uint64_t id){
        auto p=std::make_unique<Peer>();auto* raw=p.get();p->id=id;
        p->address={0x0a000000u+uint32_t(peers.size())+1,uint16_t(40000+peers.size())};
        p->skew=int64_t((peers.size()*7919)%6000)-3000;   // every player's clock is its own
        byAddress[p->address]=raw;peers.push_back(std::move(p));return *raw;}
    bc::Client::Send sender(Peer* p){return [this,p](const uint8_t* d,size_t n){up.push_back({p->address,Buffer(d,d+n)});};}
    Peer& add(uint64_t id,const std::string& nickname,std::array<double,3> at,bc::BuildId build=buildOf(1),uint32_t game=ds::GameBuild,bc::Show show=bc::Show::Everyone){
        auto& p=place(id);bc::ClientConfig c;c.id=id;c.token="group";c.nickname=nickname;c.build=build;c.game=game;c.show=show;
        p.client=std::make_unique<bc::Client>(c,sender(&p));p.client->setPosition(at);return p;}
    void pump(){
        while(!up.empty()||!down.empty()){
            if(!up.empty()){auto d=std::move(up.front());up.pop_front();relay->receive(d.first,d.second.data(),d.second.size(),now);continue;}
            auto d=std::move(down.front());down.pop_front();
            auto it=byAddress.find(d.first);if(it==byAddress.end()){stray[d.first].push_back(d.second);continue;}
            auto& p=*it->second;p.got.push_back(d.second);
            p.client->receive(d.second.data(),d.second.size(),p.clock(now));
            p.client->takeEvents();}
    }
    void raw(const RelayAddress& from,const Buffer& b){relay->receive(from,b.data(),b.size(),now);pump();}
    void step(uint64_t ms=10){
        now+=ms;
        for(auto& p:peers){
            if(p->silent)continue;
            uint64_t t=p->clock(now);
            if(p->pose){auto s=p->pose(double(now)/1000.);p->client->setPosition(s.position);p->client->setLocal(s,true,false,t,p->jump);p->jump=false;}
            if(p->animate){
                // A pulse of its own in every sample offered, so that each one can be traced to the players who see it.
                ds::Animation a;a.held[0]=1;a.floats[0]=float(now%1000)/1000.f;unsigned k=p->pulses%256;a.rose[k/8]=uint8_t(1u<<(k%8));
                if(p->client->offerAnimation(a,t)){p->pulsesSent.push_back({now,k});++p->pulses;}}
            p->client->tick(t);}
        pump();relay->tick(now);pump();
        for(auto& p:peers)if(!p->silent)for(auto& near:p->client->nearby()){
            auto a=p->client->takeAnimation(near.first,p->clock(now));if(!a)continue;
            for(unsigned k=0;k<256;++k)if(a->animation.rose[k/8]&(1u<<(k%8)))p->pulsesGot[near.first].insert(k);}
    }
    void run(uint64_t ms){for(uint64_t t=0;t<ms;t+=10)step();}
    void clear(){for(auto& p:peers)p->got.clear();}
};
static Buffer publishRaw(uint64_t player,uint32_t sequence,uint64_t stamp,const ds::State& s){
    auto block=blockOf(s);bc::Update u;u.player=player;u.sequence=sequence;u.stamp=stamp;u.parts=bc::HasPresence;u.presence=block.data();return bc::encodePublish(u);}
static Buffer stateRaw(uint64_t player,bc::StateKind kind,uint32_t version,std::vector<uint8_t> bytes){
    bc::StatePost s;s.player=player;s.kind=kind;s.version=version;s.payload=bytes.data();s.size=bytes.size();return bc::encode(s);}
static Buffer fetchRaw(uint64_t player,uint64_t source){bc::Fetch f;f.player=player;f.source=source;return bc::encode(f);}
static bool hasSequence(const std::vector<Seen>& v,uint32_t sequence){for(auto& s:v)if(s.sequence==sequence)return true;return false;}

// Who gets what of a walking, animating player: B within the full distance, E beyond it but within the animation
// distance, C beyond both and still near, D far away.
static void interest(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& e=s.add(5,"Eve",{40,0,0});auto& c=s.add(3,"Cy",{100,0,0});auto& d=s.add(4,"Di",{1000,0,0});
    a.pose=circle({0,0,0});a.animate=true;
    s.run(1000);CHECK(a.sees(2)&&a.sees(3)&&a.sees(5)&&!a.sees(4)&&b.sees(1)&&c.sees(1)&&e.sees(1)&&!d.sees(1));
    CHECK(b.client->welcome().fullMetres==30&&b.client->welcome().animationMetres==50&&b.client->welcome().intervalMs==200&&b.client->welcome().budget==1200);
    s.clear();auto start=s.now;a.pulsesSent.clear();auto publishedBefore=s.relay->stats().published,thinnedBefore=s.relay->stats().thinned;for(auto* p:{&b,&c,&e})p->pulsesGot.clear();
    s.run(4000);
    auto toB=b.seen(1),toE=e.seen(1),toC=c.seen(1),toD=d.seen();
    auto published=s.relay->stats().published-publishedBefore,thinned=s.relay->stats().thinned-thinnedBefore;
    // B: every update (20 a second); E and C: one in 200 ms; D: nothing at all.
    CHECK(toB.size()>=75&&toB.size()<=82);
    for(auto* v:{&toE,&toC}){
        CHECK(v->size()>=17&&v->size()<=21);
        for(size_t i=1;i<v->size();++i)CHECK((*v)[i].stamp>=(*v)[i-1].stamp+190);}
    CHECK(toD.empty()&&d.got.size()<=d.count(bc::Type::Welcome)+d.count(bc::Type::Roster));
    CHECK(published>=75&&thinned*10>=published*14);   // E and C: three in four left out
    // Animation within 50 m only: B and E take samples, C takes presence alone.
    size_t bAnimated=0,eAnimated=0,cAnimated=0;
    for(auto& x:toB)bAnimated+=(x.parts&bc::HasAnimation)!=0;
    for(auto& x:toE)eAnimated+=(x.parts&bc::HasAnimation)!=0;
    for(auto& x:toC)cAnimated+=(x.parts&bc::HasAnimation)!=0;
    CHECK(bAnimated>=70&&eAnimated>=15&&cAnimated==0);
    CHECK(b.client->counters().animationsTaken>=70&&c.client->counters().animationsTaken==0&&c.client->counters().accepted>=17);
    // Every pulse A sent (bar the last second's, still behind the shown time) is shown by B and by E, although E was sent
    // one sample in four: the relay carried the others' pulses with the next one. C shows none.
    size_t due=0,atB=0,atE=0;
    for(auto& [t,k]:a.pulsesSent)if(t+1000<s.now&&t>start){++due;atB+=b.pulsesGot[1].count(k);atE+=e.pulsesGot[1].count(k);}
    CHECK(due>=50&&atB==due&&atE==due);CHECK(c.pulsesGot[1].empty());
    // All three show A where he is (at their own delay behind).
    for(auto* p:{&b,&e,&c}){auto r=p->client->render(1,p->clock(s.now));CHECK(r.visible&&distance(r.state.position,{0,0,0})<2.5);}
}

// A teleport goes to every player near at once, even beyond the full distance within the interval.
static void teleport(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& c=s.add(3,"Cy",{100,0,0});
    a.pose=circle({0,0,0});s.run(1500);CHECK(c.sees(1));
    // Right after C was sent an update, A jumps 90 m: within C's interval.
    s.clear();do s.step();while(c.seen(1).empty());
    auto jumpAt=s.now;a.pose=circle({0,0,90});a.jump=true;
    s.run(100);
    auto toC=c.seen(1);bool flagged=false;for(auto& x:toC)if(x.flags&ds::Teleport){flagged=true;CHECK(x.stamp<=jumpAt+60&&x.stamp+60>=jumpAt);}
    CHECK(flagged);
    // C's side takes it (a teleport is no impossible motion) and shows A at the new place within half a second.
    s.run(400);auto r=c.client->render(1,c.clock(s.now));CHECK(r.visible&&distance(r.state.position,{0,0,90})<2.5&&c.client->counters().rebased==0);
}

// The state a player shows: handed out on ENTER (before anyone asks), on a change, again on FETCH; never older.
static void shownState(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{500,0,0});auto& c=s.add(3,"Cy",{1000,0,0});
    s.run(1000);
    CHECK(a.client->setState(bc::StateKind::Name,{'A','n','n'})&&a.client->setState(bc::StateKind::Gear,{1,2,3}));
    s.run(1000);CHECK(s.relay->stats().states==2&&!b.sees(1)&&b.count(bc::Type::Share)==0);
    // B comes near: A's name and gear arrive with the ENTER, before B could see a gap and ask.
    b.client->setPosition({20,0,0});
    while(!b.sees(1))s.step();
    CHECK(b.client->state(1,bc::StateKind::Name)&&*b.client->state(1,bc::StateKind::Name)==std::vector<uint8_t>({'A','n','n'}));
    CHECK(b.client->state(1,bc::StateKind::Gear)&&b.client->state(1,bc::StateKind::Carry)==nullptr);
    CHECK(b.client->counters().fetches==0&&s.relay->stats().fetches==0);
    // A walks while his gear changes: every change reaches B at once, and the updates already queued for B with the
    // older generation are no reason to ask again.
    a.pose=circle({0,0,0});s.run(500);
    for(uint8_t i=0;i<6;++i){
        CHECK(a.client->setState(bc::StateKind::Gear,{1,2,3,i}));s.step();
        CHECK(*b.client->state(1,bc::StateKind::Gear)==std::vector<uint8_t>({1,2,3,i}));s.run(i%2?30:70);}
    s.run(1000);CHECK(b.client->counters().fetches==0&&s.relay->stats().fetches==0&&b.client->generation(1)==8);
    // An older version from A's own address: refused, B keeps the newer bytes.
    auto stale=s.relay->stats().staleStates;
    s.raw(a.address,stateRaw(1,bc::StateKind::Gear,2,{9}));CHECK(s.relay->stats().staleStates==stale+1&&*b.client->state(1,bc::StateKind::Gear)==std::vector<uint8_t>({1,2,3,5}));
    s.raw(a.address,stateRaw(1,bc::StateKind::Gear,a.client->versions()[1],{9}));CHECK(s.relay->stats().staleStates==stale+2&&*b.client->state(1,bc::StateKind::Gear)==std::vector<uint8_t>({1,2,3,5}));
    // FETCH for a player near: every kind (the empty ones too), at most once in 250 ms.
    s.clear();auto fetches=s.relay->stats().fetches;
    s.raw(b.address,fetchRaw(2,1));CHECK(b.count(bc::Type::Share,1)==4&&s.relay->stats().fetches==fetches+1);
    s.raw(b.address,fetchRaw(2,1));CHECK(b.count(bc::Type::Share,1)==4);
    s.step(250);s.raw(b.address,fetchRaw(2,1));CHECK(b.count(bc::Type::Share,1)==8);
    // FETCH for a player who is not near: nothing.
    s.clear();auto notNear=s.relay->stats().notNear,sent=s.relaySent;
    s.raw(c.address,fetchRaw(3,1));s.raw(c.address,fetchRaw(3,99));s.raw(b.address,fetchRaw(2,3));
    CHECK(c.count(bc::Type::Share)==0&&b.count(bc::Type::Share)==0&&s.relaySent==sent&&s.relay->stats().notNear==notNear+3);
    // B's game starts again on the same address: it knows nobody, and is handed A's state again with the new ENTER.
    {bc::ClientConfig config;config.id=2;config.token="group";config.nickname="Bob";config.build=buildOf(1);
     b.client=std::make_unique<bc::Client>(config,s.sender(&b));b.client->setPosition({20,0,0});}
    while(!b.sees(1))s.step();
    CHECK(b.client->state(1,bc::StateKind::Name)&&*b.client->state(1,bc::StateKind::Gear)==std::vector<uint8_t>({1,2,3,5})&&b.client->counters().fetches==0);
    // A's game starts again: what it showed is gone; B learns that from the next update's generation.
    {bc::ClientConfig config;config.id=1;config.token="group";config.nickname="Ann";config.build=buildOf(1);
     a.client=std::make_unique<bc::Client>(config,s.sender(&a));a.client->setPosition({0,0,0});}
    s.run(2000);CHECK(b.sees(1)&&b.client->state(1,bc::StateKind::Name)==nullptr&&b.client->state(1,bc::StateKind::Gear)==nullptr&&b.client->counters().fetches>=1);
}

// A PUBLISH, STATE or FETCH is the player's whose address it came from, never the one it names; from an address that
// never said HELLO it is nothing.
static void senders(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{1000,0,0});
    s.run(1000);CHECK(a.client->setState(bc::StateKind::Name,{'A'}));s.run(100);CHECK(b.sees(1)&&!c.sees(1));
    s.clear();auto spoofed=s.relay->stats().spoofed;
    // C names A: an update, a state and a FETCH in B's name.
    s.raw(c.address,publishRaw(1,0x10000000u,s.now,standing({0,0,0})));s.step(30);
    s.raw(c.address,stateRaw(1,bc::StateKind::Name,1000,{'X'}));
    s.raw(c.address,fetchRaw(2,1));
    CHECK(s.relay->stats().spoofed==spoofed+3);
    CHECK(!hasSequence(b.seen(1),0x10000000u)&&b.count(bc::Type::Share)==0&&*b.client->state(1,bc::StateKind::Name)==std::vector<uint8_t>({'A'}));
    // An address that never said HELLO: counted, and nothing goes out.
    auto unknown=s.relay->stats().unknownSource,sent=s.relaySent;
    s.raw(Stranger,publishRaw(1,0x20000000u,s.now,standing({0,0,0})));s.raw(Stranger,stateRaw(1,bc::StateKind::Name,2000,{'Y'}));s.raw(Stranger,fetchRaw(1,2));
    s.step(30);
    CHECK(s.relay->stats().unknownSource==unknown+3&&s.stray.empty()&&!hasSequence(b.seen(1),0x20000000u)&&*b.client->state(1,bc::StateKind::Name)==std::vector<uint8_t>({'A'}));
    (void)sent;
    // Messages meant for players, sent to the server: counted as malformed, never answered.
    auto malformed=s.relay->stats().malformed;sent=s.relaySent;
    {bc::Welcome w;w.base.id=1;s.raw(a.address,bc::encode(w));Buffer f;bc::beginFrame(f);auto block=blockOf(standing({0,0,0}));bc::Update u;u.player=1;u.parts=bc::HasPresence;u.presence=block.data();
     bc::appendEntry(f,u);bc::finishFrame(f,1);s.raw(a.address,f);s.raw(a.address,Buffer(40,0));}
    CHECK(s.relay->stats().malformed==malformed+3&&s.relaySent==sent);
}

// The order and the stamp of a player's updates: repeats, older ones and stamps outside the window go nowhere.
static void orderAndStamp(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});
    s.run(1000);CHECK(b.sees(1));s.clear();
    uint64_t last=0;   // the stamp of the last update taken
    auto send=[&](uint32_t sequence,uint64_t stamp){s.raw(a.address,publishRaw(1,sequence,stamp,standing({0,0,0})));s.step(30);};
    auto taken=[&](uint32_t sequence,int64_t stamp){last=uint64_t(int64_t(s.now)+stamp);send(sequence,last);};
    taken(1,0);s.run(3000);
    send(2,s.now-2100);taken(3,-1900);send(4,s.now+600);taken(5,400);   // the window: 2 s behind and 0.5 s ahead of the server's clock
    send(5,last+1);send(4,last+2);send(6,last);send(0,last+3);           // a repeat, an older one, one whose stamp is no later, sequence 0
    send(0x80000006u,last+4);                                            // half the sequence space away: earlier, not later
    std::vector<uint32_t> got;for(auto& x:b.seen(1))got.push_back(x.sequence);
    CHECK(got==std::vector<uint32_t>({1,3,5}));
    CHECK(s.relay->stats().badStamps==2&&s.relay->stats().staleUpdates==5);
    // The sequence wraps: each step less than half the space is later, past 0xffffffff too.
    s.run(600);taken(0x70000000u,0);taken(0xe0000000u,0);taken(0xffffffffu,0);taken(0,0);taken(1,0);
    got.clear();for(auto& x:b.seen(1))got.push_back(x.sequence);CHECK(got==std::vector<uint32_t>({1,3,5,0x70000000u,0xe0000000u,0xffffffffu,0,1}));
}

// Broadcast players of two builds, or of another game, in one place: never near each other; and the retired version 1.
static void modesAndBuilds(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{5,0,0},buildOf(2));auto& c=s.add(3,"Cy",{0,0,5});
    auto& g=s.add(4,"Gus",{5,5,0},buildOf(1),ds::GameBuild+1);
    s.run(1500);
    CHECK(a.client->online()&&b.client->online()&&c.client->online()&&g.client->online());
    CHECK(a.sees(3)&&c.sees(1)&&!a.sees(2)&&!a.sees(4)&&!b.sees(1)&&!g.sees(1));
    CHECK(!s.relay->areNear(1,2)&&!s.relay->areNear(1,4)&&s.relay->areNear(1,3));
    // WELCOME counts the players in reach whom another build keeps apart.
    CHECK(a.client->welcome().otherBuild==2&&a.client->welcome().base.nearby==1&&b.client->welcome().otherBuild==3);
    // Nothing crosses: a broadcast player's update reaches C only.
    s.clear();a.pose=circle({0,0,0});s.run(500);
    CHECK(!c.seen(1).empty()&&b.seen().empty()&&g.seen().empty());
    // A player of version 1 (the retired pairs mode) gets nothing and is counted: its HELLO and its DATA, from an
    // address that is no player's and from a broadcast player's own address, are dropped without an answer.
    {
        auto wrong=s.relay->stats().wrongMode,sent=s.relaySent;const RelayAddress pairs{0xc0a80070u,6000};
        ds::relay::Hello h;h.id=9;h.token="group";h.nickname="Pat";h.sequence=1;h.havePosition=true;h.position={0,5,0};
        s.raw(pairs,ds::relay::encode(h));s.raw(pairs,ds::relay::encode(h));
        Buffer d=ds::relay::encode(h);d[6]=5;   // a DATA of the old mode
        s.raw(pairs,d);s.raw(a.address,d);
        CHECK(s.relay->stats().wrongMode==wrong+4&&s.relaySent==sent&&s.stray.empty()&&!s.relay->known(9)&&s.relay->players()==4&&!a.sees(9));
        s.raw(a.address,ds::relay::encode(h));CHECK(s.relay->known(1)&&s.relay->stats().wrongMode==wrong+5);
    }
    // A server that pins the build refuses the others with their own reason.
    RelayConfig pinned;pinned.pinBuild=true;pinned.game=ds::GameBuild;pinned.build=buildOf(1);Sim t(pinned);
    auto& x=t.add(1,"Ann",{0,0,0});auto& y=t.add(2,"Bob",{5,0,0},buildOf(2));auto& z=t.add(3,"Cy",{0,5,0},buildOf(1),ds::GameBuild+1);t.run(1500);
    CHECK(x.client->online()&&!y.client->online()&&y.client->refusal()==bc::Refusal::Build&&!z.client->online()&&z.client->refusal()==bc::Refusal::Build);
    CHECK(t.relay->players()==1&&t.relay->known(1)&&!t.relay->known(2));
}

// FRAMEs: within the budget, each entry sent within the flush time, several entries to a datagram.
static void batching(){
    RelayConfig config;config.budget=400;Sim s(config);
    auto& r=s.add(1,"Ray",{0,0,0});
    for(unsigned i=0;i<12;++i){std::array<double,3> at{15*std::cos(i*0.5),0,15*std::sin(i*0.5)};s.add(100+i,"Sam"+std::to_string(i),at).pose=circle(at);}
    s.run(1500);CHECK(r.client->nearby().size()==12);
    s.clear();s.run(2000);
    auto all=r.seen();size_t frames=r.count(bc::Type::Frame),largest=0;
    for(auto& x:all){largest=std::max(largest,x.frameSize);CHECK(x.serverTime+5>=x.stamp&&x.serverTime<=x.stamp+config.flushMs+10);}
    CHECK(largest<=400&&largest>=300);
    std::printf("broadcast relay: 12 players near one, a 400-byte budget: %zu entries in %zu frames, largest %zu bytes\n",all.size(),frames,largest);
    CHECK(frames>0&&all.size()>=12*36&&double(all.size())/double(frames)>=3.5);
    for(unsigned i=0;i<12;++i)CHECK(r.seen(100+i).size()>=36);
    CHECK(s.relay->stats().frameBytes/std::max<uint64_t>(1,s.relay->stats().frames)<=400);
    // Out of range: refused when the relay is made.
    for(size_t budget:{size_t(255),size_t(1201)}){RelayConfig x;x.token="t";x.budget=budget;bool refused=false;try{Relay bad(x,[](const RelayAddress&,const uint8_t*,size_t){});}catch(const std::invalid_argument&){refused=true;}CHECK(refused);}
}

// 24 players in one place, all walking and animating: every pair sees each other, every FRAME fits a datagram.
static void crowd(){
    Sim s;const unsigned N=24;
    for(unsigned i=0;i<N;++i){double a=i*2*3.14159265/N;std::array<double,3> at{12*std::cos(a),0,12*std::sin(a)};auto& p=s.add(1000+i,"Sam"+std::to_string(i),at);p.pose=circle(at);p.animate=true;}
    s.run(2000);s.clear();auto bytes=s.relay->stats().frameBytes;s.run(2000);
    unsigned wrong=0;size_t largest=0,frames=0,entries=0;
    for(unsigned i=0;i<N;++i){
        auto& p=*s.peers[i];if(p.client->nearby().size()!=N-1)++wrong;
        for(auto& x:p.seen()){largest=std::max(largest,x.frameSize);++entries;if(x.source==p.id||!p.sees(x.source))++wrong;}
        frames+=p.count(bc::Type::Frame);
        for(unsigned j=0;j<N;++j)if(j!=i&&(!p.client->render(1000+j,p.clock(s.now)).visible||p.seen(1000+j).size()<36))++wrong;}
    CHECK(wrong==0&&largest<=bc::MaxDatagram&&frames>0&&double(entries)/double(frames)>=4);
    std::printf("broadcast relay: %u players in one place, 2 s: %zu entries in %zu frames (%.1f a frame, largest %zu bytes), %.0f bytes a second to each player\n",
                N,entries,frames,double(entries)/double(frames),largest,double(s.relay->stats().frameBytes-bytes)/double(N)/2.);
}

static std::set<uint64_t> ids(const std::map<uint64_t,std::string>& near){std::set<uint64_t> out;for(auto& e:near)out.insert(e.first);return out;}
static std::function<ds::State(double)> still(std::array<double,3> at){return [at](double){return standing(at);};}

// At most the cap, the nearest; nothing at all of the others near; a slot that is freed goes to the next nearest.
static void nearCap(){
    RelayConfig config;config.nearCap=4;Sim s(config);
    auto& r=s.add(1,"Ray",{0,0,0});
    // Ten walking, animating players 5 to 50 m away, the nearest with the highest ids (nearest is no id order).
    for(unsigned i=0;i<10;++i){std::array<double,3> at{5.+5*i,0,0};auto& p=s.add(200-i,"Sam"+std::to_string(i),at);p.pose=circle(at);p.animate=true;
        CHECK(p.client->setState(bc::StateKind::Name,{uint8_t('a'+i)}));}
    s.run(1500);
    const std::set<uint64_t> nearest{200,199,198,197};
    CHECK(ids(r.client->nearby())==nearest&&s.relay->shown(1)==4&&r.client->welcome().base.nearby==4);
    for(unsigned i=0;i<10;++i)CHECK(s.relay->areNear(1,200-i)&&s.relay->shows(1,200-i)==(i<4));
    // Everyone else near is shown his own four nearest, Ray among them only for those he is one of the four.
    CHECK(s.peers[1]->sees(1)&&!s.peers[10]->sees(1)&&s.peers[10]->client->nearby().size()==4);
    s.clear();auto unshown=s.relay->stats().unshown;s.run(2000);
    // Every update and the animation of the four, nothing of the six: no entry, no SHARE, no ROSTER naming them.
    for(unsigned i=0;i<10;++i){auto got=r.seen(200-i);if(i<4)CHECK(got.size()>=36);else CHECK(got.empty()&&r.count(bc::Type::Share,200-i)==0);}
    CHECK(s.relay->stats().unshown>=unshown+6*36&&r.client->counters().unknown==0);
    for(unsigned i=0;i<4;++i)CHECK(!r.pulsesGot[200-i].empty());
    // A state change of a player not shown is not sent to him; one of a player shown is.
    s.clear();CHECK(s.peers[10]->client->setState(bc::StateKind::Gear,{9})&&s.peers[1]->client->setState(bc::StateKind::Gear,{8}));s.run(100);
    CHECK(r.count(bc::Type::Share,191)==0&&r.count(bc::Type::Share,200)==1);
    // FETCH for a player near who is not shown: nothing.
    auto notNear=s.relay->stats().notNear;s.clear();s.raw(r.address,fetchRaw(1,191));CHECK(r.count(bc::Type::Share)==0&&s.relay->stats().notNear==notNear+1);
    // The nearest leaves: the fifth nearest takes the slot, with his name handed out at once (no FETCH).
    auto fetches=r.client->counters().fetches;
    s.peers[1]->client->bye();s.peers[1]->silent=true;s.run(200);
    CHECK(ids(r.client->nearby())==(std::set<uint64_t>{199,198,197,196})&&r.client->state(196,bc::StateKind::Name)&&*r.client->state(196,bc::StateKind::Name)==std::vector<uint8_t>({'e'}));
    CHECK(r.client->counters().fetches==fetches);
    // Without a cap he is shown all nine.
    RelayConfig open;Sim u(open);auto& o=u.add(1,"Ray",{0,0,0});for(unsigned i=0;i<9;++i)u.add(200-i,"Sam",{5.+5*i,0,0});u.run(1500);CHECK(o.client->nearby().size()==9);
    for(size_t bad:{size_t(1025)}){RelayConfig x;x.token="t";x.nearCap=bad;bool refused=false;try{Relay r2(x,[](const RelayAddress&,const uint8_t*,size_t){});}catch(const std::invalid_argument&){refused=true;}CHECK(refused);}
    for(double bad:{-1.,1001.}){RelayConfig x;x.token="t";x.nearMargin=bad;bool refused=false;try{Relay r2(x,[](const RelayAddress&,const uint8_t*,size_t){});}catch(const std::invalid_argument&){refused=true;}CHECK(refused);}
}

// Two players about as far away: the one shown stays while the other swings 2 m nearer and farther; one who comes
// clearly nearer (more than the margin) takes the place, and that is one LEAVE and one ENTER.
static void nearHysteresis(){
    RelayConfig config;config.nearCap=1;config.nearMargin=10;Sim s(config);
    auto& r=s.add(1,"Ray",{0,0,0});auto& x=s.add(2,"Xan",{30,0,0});x.pose=still({30,0,0});
    s.run(1000);CHECK(ids(r.client->nearby())==std::set<uint64_t>{2});
    auto& y=s.add(3,"Yul",{0,0,33});y.pose=[](double t){return standing({0,0,30+3*std::sin(t*2.)});};
    std::set<uint64_t> last=ids(r.client->nearby());unsigned changes=0;
    for(int i=0;i<600;++i){s.step();auto now=ids(r.client->nearby());if(now!=last){++changes;last=now;}}
    CHECK(changes==0&&last==std::set<uint64_t>{2});
    // Yul comes to 15 m: more than 10 m nearer than Xan, he is shown instead.
    y.pose=still({0,0,15});s.run(1500);CHECK(ids(r.client->nearby())==std::set<uint64_t>{3});
    // And Xan, back at 25 m (10 m farther, not more), does not take it back.
    x.pose=still({25,0,0});s.run(1500);CHECK(ids(r.client->nearby())==std::set<uint64_t>{3});
}

// Who a player sees, by his choice: the server's record of it first, else his HELLO's. Friends first within the cap,
// only friends, nobody. The choice is his own view: the others still see him.
static void showChoice(){
    std::map<uint64_t,RelayViewer> viewers;
    RelayConfig config;config.nearCap=2;config.viewer=[&](uint64_t id){auto it=viewers.find(id);return it==viewers.end()?RelayViewer{}:it->second;};
    Sim s(config);
    // Ray asks his game for friends only; his friends on the server are Fay (100 m) and Fil (120 m); three strangers stand
    // near; the server gives him a cap of 3 (so a third would fit).
    viewers[1].friends={7,8};viewers[1].cap=3;
    auto& r=s.add(1,"Ray",{0,0,0},buildOf(1),ds::GameBuild,bc::Show::Friends);
    auto walker=[&](uint64_t id,const std::string& name,std::array<double,3> at)->Sim::Peer&{auto& p=s.add(id,name,at);p.pose=circle(at);return p;};
    auto& fay=walker(7,"Fay",{100,0,0});walker(8,"Fil",{120,0,0});auto& a=walker(4,"Ann",{5,0,0});walker(5,"Bob",{6,0,0});walker(6,"Cy",{7,0,0});
    s.run(1500);CHECK(ids(r.client->nearby())==(std::set<uint64_t>{7,8}));
    s.clear();s.run(1000);for(uint64_t id:{4,5,6})CHECK(r.seen(id).empty());CHECK(r.seen(7).size()>=4);
    // The others still see him (his choice is what he sees, not who sees him).
    CHECK(a.sees(1)||s.relay->shows(4,1));CHECK(fay.sees(1));
    viewers[1].cap=-1;   // the relay's cap of 2 from here on
    // Everyone within the cap of 2: a friend first (Fay), then the nearest stranger (Ann).
    viewers[1].chosen=true;viewers[1].show=bc::Show::Everyone;viewers[1].friends={7};s.run(1500);CHECK(ids(r.client->nearby())==(std::set<uint64_t>{7,4}));
    // Nobody: his roster empties and nothing more comes, entries or state.
    viewers[1].show=bc::Show::Nobody;s.run(1000);CHECK(r.client->nearby().empty());
    s.clear();CHECK(a.client->setState(bc::StateKind::Gear,{1}));s.run(1000);
    CHECK(r.seen().empty()&&r.count(bc::Type::Share)==0&&r.count(bc::Type::Roster)==0);
    // The server's record of nothing chosen: his game's choice (friends) applies again.
    viewers[1].chosen=false;viewers[1].friends={7,8};s.run(1500);CHECK(ids(r.client->nearby())==(std::set<uint64_t>{7,8}));
    // A game that asks for nobody, with nothing on the server: nobody; the server's everyone over it: the two nearest.
    std::map<uint64_t,RelayViewer>().swap(viewers);
    Sim t(config);auto& q=t.add(1,"Quin",{0,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);t.add(4,"Ann",{5,0,0});t.add(5,"Bob",{6,0,0});t.add(6,"Cy",{7,0,0});
    t.run(1500);CHECK(q.client->nearby().empty()&&t.relay->areNear(1,4));
    viewers[1].chosen=true;viewers[1].show=bc::Show::Everyone;t.run(1500);CHECK(ids(q.client->nearby())==(std::set<uint64_t>{4,5}));
}

// 100 players in one place, each walking and sending presence 20 times a second: what one of them receives with a cap
// of 16 and without one.
static void hundred(){
    auto measure=[](size_t cap,size_t& shown,double& datagrams,double& bytes){
        RelayConfig config;config.nearCap=cap;config.maxPlayers=128;Sim s(config);const unsigned N=100;
        for(unsigned i=0;i<N;++i){double a=i*2*3.14159265/N;std::array<double,3> at{(5+i%10)*std::cos(a),0,(5+i%10)*std::sin(a)};s.add(1000+i,"Sam",at).pose=circle(at);}
        s.run(2000);s.clear();std::vector<uint64_t> unknown;for(auto& p:s.peers)unknown.push_back(p->client->counters().unknown);
        s.run(2000);
        shown=0;double d=0,b=0;size_t k=0;
        size_t least=N,most=0;
        for(auto& p:s.peers){size_t n=p->client->nearby().size();least=std::min(least,n);most=std::max(most,n);for(auto& g:p->got){d+=1;b+=double(g.size());}
            if(p->client->counters().unknown!=unknown[k++])most=N;}   // an entry from a player who is not shown: not bounded
        shown=least==most?least:0;datagrams=d/N/2;bytes=b/N/2;};
    size_t shown16=0,shownAll=0;double d16=0,b16=0,dAll=0,bAll=0;
    measure(16,shown16,d16,b16);measure(0,shownAll,dAll,bAll);
    std::printf("broadcast relay: 100 players in one place, each receives %.0f datagrams and %.0f bytes a second with a cap of 16 (%zu shown), %.0f and %.0f without one (%zu shown)\n",
                d16,b16,shown16,dAll,bAll,shownAll);
    CHECK(shown16==16&&shownAll==99&&b16*4<bAll&&b16<16*20*(bc::EntryHeader+bc::PresenceBytes)*1.3);
}

static Buffer markRaw(uint64_t player,uint32_t mark){bc::Mark k;k.player=player;k.mark=mark;return bc::encodeMark(k);}
static void marks(){
    Sim s;std::vector<std::string> lines;
    s.relay->log=[&](const std::string& l){if(l.rfind("bugmark ",0)==0)lines.push_back(l);};s.relay->utc=[]{return uint64_t(1763000000123ull);};
    // Bob near and shown Ann; Cy near but shown nobody (his choice); Di far away.
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);auto& d=s.add(4,"Di",{1000,0,0});
    s.run(1000);CHECK(b.sees(1)&&s.relay->shows(2,1)&&s.relay->areNear(3,1)&&!s.relay->shows(3,1)&&!s.relay->areNear(4,1));
    s.clear();
    auto marked=[&](Sim::Peer& p){return p.count(bc::Type::Marked);};
    uint64_t first=s.now;
    CHECK(a.client->mark(0x00100001u,a.clock(s.now)));s.step(10);
    CHECK(lines.size()==1&&lines[0]=="bugmark 1048577 from 0000000000000001 (Ann) at 1763000000123");
    auto got=b.client->takeMarks();CHECK(got.size()==1&&got[0].source==1&&got[0].name=="Ann"&&got[0].mark==0x00100001u);
    CHECK(marked(b)==1&&marked(a)==0&&marked(c)==0&&marked(d)==0&&c.client->takeMarks().empty()&&d.client->takeMarks().empty());
    CHECK(s.relay->stats().marks==1&&s.relay->stats().marksSent==1);
    // The rate: a second mark within 2 s is dropped (the server's own check, the game's skipped); then one every 2 s
    // until 30 in the hour; the first an hour old, one more.
    s.now=first+1000;s.raw(a.address,markRaw(1,0x00100002u));
    CHECK(lines.size()==1&&marked(b)==1&&s.relay->stats().marksRefused==1);
    for(unsigned i=1;i<=34;++i){s.step(first+2000*i-s.now);s.raw(a.address,markRaw(1,0x00100010u+i));}
    CHECK(lines.size()==bc::MarksPerHour&&marked(b)==bc::MarksPerHour&&s.relay->stats().marksRefused==6);
    while(s.now+2000<first+bc::MarkHourMs)s.step(2000);
    s.step(first+bc::MarkHourMs+20-s.now);s.raw(a.address,markRaw(1,0x00100100u));   // the first was taken at first+10
    CHECK(lines.size()==bc::MarksPerHour+1&&lines.back().rfind("bugmark 1048832 from 0000000000000001 (Ann)",0)==0);
    CHECK(marked(c)==0&&marked(d)==0&&b.sees(1));
    // Not from an address that never said HELLO, and not in another player's name.
    auto unknown=s.relay->stats().unknownSource,spoofed=s.relay->stats().spoofed;size_t toBob=marked(b);
    s.step(2500);s.raw(Stranger,markRaw(1,77));s.raw(c.address,markRaw(1,78));s.raw(d.address,markRaw(2,79));
    CHECK(s.relay->stats().unknownSource==unknown+1&&s.relay->stats().spoofed==spoofed+2&&lines.size()==bc::MarksPerHour+1&&marked(b)==toBob&&s.stray.empty());
    // Di's own mark: logged under his id, and passed to nobody (nobody near).
    CHECK(d.client->mark(5,d.clock(s.now)));s.step(10);
    CHECK(lines.size()==bc::MarksPerHour+2&&lines.back()=="bugmark 5 from 0000000000000004 (Di) at 1763000000123"&&marked(a)==0&&marked(b)==toBob&&marked(c)==0);
    // Player keys: a HELLO the server's keys refuse makes no player; his marks go nowhere.
    RelayConfig keyed;keyed.admit=[](uint64_t id,const std::string&){return id!=9;};
    Sim k(keyed);std::vector<std::string> keyedLines;k.relay->log=[&](const std::string& l){if(l.rfind("bugmark ",0)==0)keyedLines.push_back(l);};
    auto& ann=k.add(1,"Ann",{0,0,0});auto& eve=k.add(9,"Eve",{5,0,0});k.run(1000);
    CHECK(!k.relay->known(9)&&!eve.client->online()&&!eve.client->mark(3,eve.clock(k.now)));
    k.raw(eve.address,markRaw(9,4));k.raw(eve.address,markRaw(1,4));k.step(10);
    CHECK(keyedLines.empty()&&ann.count(bc::Type::Marked)==0&&ann.client->takeMarks().empty());
}

// Where each player is, for the server's collections (RelayConfig::spotted): a broadcast player with his facing from
// his presence, a player of the other mode without one; about once a second each.
static void spots(){
    RelayConfig config;std::map<uint64_t,std::vector<std::tuple<std::array<double,3>,bool,double,uint64_t>>> got;Sim* sim=nullptr;
    size_t travelSamples=0;config.travelled=[&](uint64_t id,uint32_t,const std::array<double,3>& at,uint16_t flags,uint64_t){if(id==1){++travelSamples;CHECK(flags==ds::Sprint&&distance(at,{50,3,-20})<0.02);}};
    config.spotted=[&](uint64_t id,uint32_t,const std::array<double,3>& at,bool haveYaw,double yaw,const std::string&){got[id].emplace_back(at,haveYaw,yaw,sim->now);};
    Sim s(config);sim=&s;auto& a=s.add(1,"Ann",{50,0,-20});a.pose=[](double){ds::State x;x.position={50,3,-20};x.yaw=-2.25;x.action=3;x.flags=ds::Sprint;return x;};
    s.add(2,"Bob",{1060,0,-20});   // far from the others, publishes nothing: reported without a facing
    // A broadcast player publishes only while another is near him: alone, his place is known and his facing is not.
    s.run(2000);
    if(!got[1].empty())CHECK(!std::get<1>(got[1].back()));
    s.add(3,"Cy",{55,0,-20});s.run(3000);
    CHECK(travelSamples>0);
    CHECK(got[1].size()>=4&&got[1].size()<=6&&got[2].size()>=4&&got[2].size()<=6);
    if(!got[1].empty()){auto& [at,haveYaw,yaw,when]=got[1].back();(void)when;CHECK(haveYaw&&std::abs(yaw+2.25)<0.001&&distance(at,{50,3,-20})<0.02);}
    if(!got[2].empty()){auto& [at,haveYaw,yaw,when]=got[2].back();(void)yaw;(void)when;CHECK(!haveYaw&&distance(at,{1060,0,-20})<0.02);}
    for(auto& [id,list]:got)for(size_t i=1;i<list.size();++i)CHECK(std::get<3>(list[i])>=std::get<3>(list[i-1])+1000);
}
static Buffer signalRaw(uint64_t player,bc::SignalKind kind,uint32_t serial,uint64_t target,std::array<double,3> place){
    bc::Signal k;k.player=player;k.kind=kind;k.serial=serial;k.target=target;k.place=place;return bc::encodeSignal(k);}
// Pings and likes: a ping to the players near who are shown the sender, only near where the server has him; a like to
// the one player it names, while he is near, shown the sender and within reach; one every 500 ms and 20 a minute;
// nothing from an address that never said HELLO or in another's name.
static void signalsRelay(){
    // The server's statistics (stats.h) hear of each like the relay accepted, and of nothing else.
    std::vector<std::tuple<uint64_t,uint64_t,uint32_t>> liked;RelayConfig config;
    config.liked=[&](uint64_t from,uint64_t to,uint32_t serial){liked.emplace_back(from,to,serial);};
    Sim s(config);
    // Bob near and shown Ann; Cy near but shown nobody; Di far away; Ed near and shown, but 80 m from Ann.
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);
    auto& d=s.add(4,"Di",{1000,0,0});auto& e=s.add(5,"Ed",{0,0,80});
    s.run(1000);CHECK(b.sees(1)&&e.sees(1)&&s.relay->shows(2,1)&&s.relay->shows(5,1)&&s.relay->areNear(3,1)&&!s.relay->shows(3,1)&&!s.relay->areNear(4,1));
    s.clear();
    auto got=[&](Sim::Peer& p){return p.count(bc::Type::Signalled);};
    const uint64_t first=s.now;
    // A ping: to Bob and Ed, with Ann as its source and her place; not to Cy (not shown her), Di (far) or Ann herself.
    CHECK(a.client->signal(bc::SignalKind::Ping,1,0,{3,1,4},a.clock(s.now)));s.step(10);
    CHECK(got(b)==1&&got(e)==1&&got(a)==0&&got(c)==0&&got(d)==0&&s.relay->stats().signals==1&&s.relay->stats().signalsSent==2);
    {auto n=b.client->takeSignals();CHECK(n.size()==1&&n[0].source==1&&n[0].name=="Ann"&&n[0].kind==bc::SignalKind::Ping&&n[0].serial==1&&n[0].place[0]==3&&n[0].place[2]==4);}
    CHECK(e.client->takeSignals().size()==1);
    // A ping 400 m from where the server has her is refused.
    s.step(600);s.raw(a.address,signalRaw(1,bc::SignalKind::Ping,2,0,{400,0,0}));
    CHECK(got(b)==1&&s.relay->stats().signalsRefused==1);
    // A like for Bob: to Bob only, with the server's place of Ann.
    s.step(600);s.raw(a.address,signalRaw(1,bc::SignalKind::Like,3,2,{9,9,9}));
    CHECK(got(b)==2&&got(e)==1&&got(c)==0);
    {auto n=b.client->takeSignals();CHECK(n.size()==1&&n[0].kind==bc::SignalKind::Like&&n[0].serial==3&&n[0].place[0]==0&&n[0].place[2]==0);}
    // Not for Ed (80 m away), Cy (not shown her), Di (far) or an unknown player.
    auto refused=s.relay->stats().signalsRefused;
    for(uint64_t target:{5ull,3ull,4ull,77ull}){s.step(600);s.raw(a.address,signalRaw(1,bc::SignalKind::Like,uint32_t(10+target),target,{0,0,0}));}
    CHECK(s.relay->stats().signalsRefused==refused+4&&got(e)==1&&got(c)==0&&got(d)==0&&got(b)==2);
    // The rate: within 500 ms of the last one taken, refused; then one every 500 ms until 20 in the minute.
    s.step(600);CHECK(a.client->signal(bc::SignalKind::Ping,30,0,{0,0,0},a.clock(s.now)));s.step(10);
    s.now+=100;s.raw(a.address,signalRaw(1,bc::SignalKind::Ping,31,0,{0,0,0}));
    CHECK(got(b)==3&&s.relay->stats().signals==3);
    for(unsigned i=0;i<30;++i){s.step(500);s.raw(a.address,signalRaw(1,bc::SignalKind::Ping,40+i,0,{0,0,0}));}
    CHECK(s.relay->stats().signals==bc::SignalsPerMinute&&got(b)==bc::SignalsPerMinute);
    while(s.now<first+bc::SignalMinuteMs+20000)s.step(1000);
    s.raw(a.address,signalRaw(1,bc::SignalKind::Ping,90,0,{0,0,0}));CHECK(s.relay->stats().signals==bc::SignalsPerMinute+1);
    // Not from an address that never said HELLO, and not in another player's name.
    auto unknown=s.relay->stats().unknownSource,spoofed=s.relay->stats().spoofed;size_t toBob=got(b);
    s.step(600);s.raw(Stranger,signalRaw(1,bc::SignalKind::Ping,91,0,{0,0,0}));s.raw(c.address,signalRaw(1,bc::SignalKind::Ping,92,0,{0,0,0}));
    s.raw(d.address,signalRaw(2,bc::SignalKind::Like,93,1,{0,0,0}));
    CHECK(s.relay->stats().unknownSource==unknown+1&&s.relay->stats().spoofed==spoofed+2&&got(b)==toBob&&got(a)==0);
    CHECK(liked.size()==1&&liked[0]==std::make_tuple(uint64_t(1),uint64_t(2),uint32_t(3)));
    // Quick chat: broadcast to the players near who are shown the sender (Bob and Ed), stamped with her place; not Cy, Di or Ann.
    b.client->takeSignals();e.client->takeSignals();size_t toEd=got(e);
    s.step(600);CHECK(a.client->signal(bc::SignalKind::QuickChat,94,5,{9,9,9},a.clock(s.now)));s.step(10);
    CHECK(got(b)==toBob+1&&got(e)==toEd+1&&got(c)==0&&got(d)==0&&got(a)==0);
    {auto n=b.client->takeSignals();CHECK(n.size()==1&&n[0].source==1&&n[0].name=="Ann"&&n[0].kind==bc::SignalKind::QuickChat&&n[0].serial==94&&n[0].target==5&&n[0].place[0]==0&&n[0].place[2]==0);}
    {auto n=e.client->takeSignals();CHECK(n.size()==1&&n[0].kind==bc::SignalKind::QuickChat&&n[0].target==5);}
}

// Cases changed (CasesChanged, kind 80; docs/design/case-ledger.md "The poke"): to the players near who are shown the sender
// and within 50 m of where the server has her, stamped with that place; its own rate, 4 in any second and 120 a minute,
// apart from the pings' (a ping beside a burst of pokes is taken, and pokes do not use the pings' budget).
static void casePokeRelay(){
    Sim s;
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);
    auto& d=s.add(4,"Di",{1000,0,0});auto& e=s.add(5,"Ed",{0,0,80});auto& f=s.add(6,"Fay",{0,0,45});
    s.run(1000);CHECK(b.sees(1)&&e.sees(1)&&f.sees(1)&&s.relay->shows(2,1)&&s.relay->shows(5,1)&&s.relay->shows(6,1)&&!s.relay->shows(3,1)&&!s.relay->areNear(4,1));
    s.clear();for(auto* p:{&a,&b,&c,&d,&e,&f})p->client->takeSignals();
    auto got=[&](Sim::Peer& p){return p.count(bc::Type::Signalled);};
    // Bob (10 m) and Fay (45 m) are told, with Ann as source and the server's place of her; not Cy (not shown her), Di (far),
    // Ed (80 m) or Ann herself.
    CHECK(a.client->signal(bc::SignalKind::CasesChanged,1,0,{900,0,0},a.clock(s.now)));s.step(10);
    CHECK(got(b)==1&&got(f)==1&&got(a)==0&&got(c)==0&&got(d)==0&&got(e)==0);
    {auto n=b.client->takeSignals();CHECK(n.size()==1&&n[0].source==1&&n[0].name=="Ann"&&n[0].kind==bc::SignalKind::CasesChanged&&n[0].serial==1&&n[0].target==0&&n[0].place[0]==0&&n[0].place[2]==0);}
    CHECK(s.relay->stats().casePokes==1&&s.relay->stats().casePokesSent==2&&s.relay->stats().casePokesRefused==0&&s.relay->stats().signalsSent==2);
    // A like's target field makes it invalid on the wire: a poke naming somebody is dropped by the sender's client.
    CHECK(!a.client->signal(bc::SignalKind::CasesChanged,2,2,{0,0,0},a.clock(s.now)));
    // The rate, at the server: 4 in any second (the raw sender is not held by its client), then a fifth within the second is refused.
    for(unsigned i=2;i<=4;++i){s.step(100);s.raw(a.address,signalRaw(1,bc::SignalKind::CasesChanged,i,0,{0,0,0}));}
    CHECK(s.relay->stats().casePokes==4&&got(b)==4);
    s.step(100);s.raw(a.address,signalRaw(1,bc::SignalKind::CasesChanged,5,0,{0,0,0}));
    CHECK(s.relay->stats().casePokes==4&&s.relay->stats().casePokesRefused==1&&s.relay->stats().signalsRefused==1&&got(b)==4);
    // The pings' budget is untouched (a ping right after the burst is taken) and a poke is taken again once the second ends.
    CHECK(a.client->signal(bc::SignalKind::Ping,6,0,{0,0,0},a.clock(s.now)));s.step(10);CHECK(got(b)==5);
    s.step(700);s.raw(a.address,signalRaw(1,bc::SignalKind::CasesChanged,7,0,{0,0,0}));
    CHECK(s.relay->stats().casePokes==5&&got(b)==6);
    // 120 a minute: three a second for 40 s would be 120 more; only the minute's budget is left, then refused until it frees.
    const uint64_t start=s.now;unsigned taken=0;
    while(s.now<start+50000){s.step(300);const auto before=s.relay->stats().casePokes;s.raw(a.address,signalRaw(1,bc::SignalKind::CasesChanged,100+taken,0,{0,0,0}));if(s.relay->stats().casePokes>before)++taken;}
    CHECK(s.relay->stats().casePokes==bc::CasePokesPerMinute);
    CHECK(s.relay->stats().casePokesRefused>1);
    // Ann's ping budget is unspent by all of it (the pings' own limit is 20 a minute).
    s.step(500);CHECK(a.client->signal(bc::SignalKind::Ping,9,0,{0,0,0},a.clock(s.now)));s.step(10);
    CHECK(s.relay->stats().signals==s.relay->stats().casePokes+2);
    // After a minute from the first, pokes are taken again.
    while(s.now<start+70000)s.step(1000);
    const auto before=s.relay->stats().casePokes;s.raw(a.address,signalRaw(1,bc::SignalKind::CasesChanged,900,0,{0,0,0}));
    CHECK(s.relay->stats().casePokes==before+1);
    // The sender's client keeps the same rate: a fifth in a second is held at the sender and sends nothing.
    Sim t;auto& x=t.add(1,"Xan",{0,0,0});t.add(2,"Yul",{5,0,0});t.run(1000);
    unsigned sent=0;for(unsigned i=0;i<6;++i){if(x.client->signal(bc::SignalKind::CasesChanged,10+i,0,{0,0,0},x.clock(t.now)))++sent;t.step(100);}
    CHECK(sent==bc::CasePokesPerSecond);
}
// Blood for a downed or caught player: BloodGive to the one player it names only within RescueReachMetres of him (a like
// would reach 50 m), its answer BloodGiven back under the like's rule.
static void rescueRelay(){
    Sim s;
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{5,0,0});auto& e=s.add(5,"Ed",{0,0,20});
    s.run(1000);CHECK(s.relay->shows(2,1)&&s.relay->shows(5,1)&&s.relay->shows(1,2));
    s.clear();
    auto got=[&](Sim::Peer& p){return p.count(bc::Type::Signalled);};
    CHECK(a.client->signal(bc::SignalKind::BloodGive,7,2,{0,0,0},a.clock(s.now)));s.step(10);
    CHECK(got(b)==1&&got(e)==0&&got(a)==0);
    {auto n=b.client->takeSignals();CHECK(n.size()==1&&n[0].source==1&&n[0].kind==bc::SignalKind::BloodGive&&n[0].serial==7);}
    auto refused=s.relay->stats().signalsRefused;
    s.step(600);CHECK(a.client->signal(bc::SignalKind::BloodGive,8,5,{0,0,0},a.clock(s.now)));s.step(10);   // Ed: 20 m away
    CHECK(got(e)==0&&s.relay->stats().signalsRefused==refused+1);
    s.step(600);CHECK(a.client->signal(bc::SignalKind::Like,9,5,{0,0,0},a.clock(s.now)));s.step(10);         // a like reaches him
    CHECK(got(e)==1);
    s.step(600);CHECK(b.client->signal(bc::SignalKind::BloodGiven,0x19000007,1,{5,0,0},b.clock(s.now)));s.step(10);
    CHECK(got(a)==1);
    {auto n=a.client->takeSignals();CHECK(n.size()==1&&n[0].source==2&&n[0].kind==bc::SignalKind::BloodGiven&&n[0].serial==0x19000007);}
    for(auto kind:{bc::SignalKind::PullFree,bc::SignalKind::PullOrBlood}){
        s.step(600);s.clear();CHECK(a.client->signal(kind,100+uint8_t(kind),2,{0,0,0},a.clock(s.now)));s.step(10);
        CHECK(got(b)==1&&got(e)==0&&got(a)==0);
        s.step(600);s.clear();auto old=s.relay->stats().signalsRefused;
        CHECK(a.client->signal(kind,200+uint8_t(kind),5,{0,0,0},a.clock(s.now)));s.step(10);
        CHECK(got(e)==0&&s.relay->stats().signalsRefused==old+1);
    }
}

// Odradek scans: a scan goes where a ping goes (the players near who are shown the sender), with its marks unchanged,
// under the signals' rate; never to a player it does not reach, and not taken as a like.
static void scansRelay(){
    Sim s;
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);
    auto& d=s.add(4,"Di",{1000,0,0});auto& e=s.add(5,"Ed",{0,0,80});
    s.run(1000);CHECK(b.sees(1)&&e.sees(1)&&s.relay->shows(2,1)&&!s.relay->shows(3,1)&&!s.relay->areNear(4,1));
    s.clear();
    std::vector<bc::ScanMark> marks(3);
    marks[0].kind=bc::ScanMarkKind::Bt;marks[0].place={30,1,4};marks[0].id[0]=0xab;marks[0].id[15]=0xcd;
    marks[1].kind=bc::ScanMarkKind::Bt;marks[1].place={-40,0,9};marks[1].id[3]=7;
    marks[2].kind=bc::ScanMarkKind::Cargo;marks[2].place={5,0,-12.5};marks[2].id[0]=0x44;
    CHECK(a.client->scan(1,{3,1,4},120,marks,a.clock(s.now)));s.step(10);
    CHECK(b.count(bc::Type::Signalled)==1&&e.count(bc::Type::Signalled)==1&&c.count(bc::Type::Signalled)==0&&d.count(bc::Type::Signalled)==0&&a.count(bc::Type::Signalled)==0);
    for(auto* p:{&b,&e}){
        CHECK(p->client->takeSignals().empty());   // not a ping, and never a like
        auto n=p->client->takeScans();
        CHECK(n.size()==1&&n[0].source==1&&n[0].name=="Ann"&&n[0].serial==1&&n[0].range==120&&n[0].place[0]==3&&n[0].marks.size()==3);
        if(n.size()==1&&n[0].marks.size()==3){auto& m=n[0].marks;
            CHECK(m[0].kind==bc::ScanMarkKind::Bt&&m[0].id[0]==0xab&&m[0].id[15]==0xcd&&m[0].place[0]==30&&m[1].place[0]==-40&&m[1].id[3]==7);
            CHECK(m[2].kind==bc::ScanMarkKind::Cargo&&m[2].place[2]==-12.5&&m[2].id[0]==0x44);}}
    // Under the signals' rate: within 500 ms of the last one, not sent.
    CHECK(!a.client->scan(2,{3,1,4},120,{},a.clock(s.now)+100));
    // A scan 400 m from where the server has her is refused, as a ping would be.
    s.step(600);{bc::Signal k;k.player=1;k.kind=bc::SignalKind::Scan;k.serial=3;k.place={400,0,0};k.range=100;s.raw(a.address,bc::encodeSignal(k));}
    CHECK(b.count(bc::Type::Signalled)==1&&s.relay->stats().signalsRefused==1);
}

// Carrying another player: an ask to the one player it names only within CarryReachMetres of him (a like would reach
// 50 m); the answer, the end and the carrier's hold under the like's rule.
static void carryRelay(){
    Sim s;
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{5,0,0});auto& e=s.add(5,"Ed",{0,0,20});
    s.run(1000);CHECK(s.relay->shows(2,1)&&s.relay->shows(5,1)&&s.relay->shows(1,2));
    s.clear();
    auto got=[&](Sim::Peer& p){return p.count(bc::Type::Signalled);};
    CHECK(a.client->signal(bc::SignalKind::CarryAsk,7,2,{0,0,0},a.clock(s.now)));s.step(10);
    CHECK(got(b)==1&&got(e)==0&&got(a)==0);
    {auto n=b.client->takeSignals();CHECK(n.size()==1&&n[0].source==1&&n[0].kind==bc::SignalKind::CarryAsk&&n[0].serial==7);}
    auto refused=s.relay->stats().signalsRefused;
    s.step(600);CHECK(a.client->signal(bc::SignalKind::CarryAsk,8,5,{0,0,0},a.clock(s.now)));s.step(10);   // Ed: 20 m away
    CHECK(got(e)==0&&s.relay->stats().signalsRefused==refused+1);
    s.step(600);CHECK(a.client->signal(bc::SignalKind::CarryHold,9,5,{0,0,0},a.clock(s.now)));s.step(10);   // a hold reaches him
    CHECK(got(e)==1);
    s.step(600);CHECK(b.client->signal(bc::SignalKind::CarryAccept,7,1,{5,0,0},b.clock(s.now)));s.step(10);
    s.step(600);CHECK(b.client->signal(bc::SignalKind::CarryEnd,0x01000007,1,{5,0,0},b.clock(s.now)));s.step(10);
    CHECK(got(a)==2);
    {auto n=a.client->takeSignals();CHECK(n.size()==2&&n[0].source==2&&n[0].kind==bc::SignalKind::CarryAccept&&n[1].kind==bc::SignalKind::CarryEnd&&n[1].serial==0x01000007);}
}

// MULE positions (core/broadcast.h types 106, 107): a STEER to the players near who are shown the sender and to nobody
// else, one every SteerEveryMs, only under the rule and within reach of where the relay has him; and the bytes it costs.
static bc::SteerGroup steerGroup(int32_t x,int32_t y,unsigned poses){
    bc::SteerGroup g;g.x=x;g.y=y;g.distance=600;
    for(unsigned i=0;i<poses;++i){bc::SteerPose p;p.key=100+i+20*uint64_t(x+50)+2000*uint64_t(y+50);p.position={x*128.+10+i,y*128.+20,1.5};p.heading=0;p.flags=1;g.poses.push_back(p);}
    return g;}
static Buffer steerRaw(uint64_t player,std::vector<bc::SteerGroup> groups){bc::Steer k;k.player=player;k.sequence=1;k.groups=std::move(groups);return bc::encodeSteer(k);}
static void steers(){
    bool rule=true;RelayConfig config;config.steer=[&]{return rule;};Sim s(config);
    // Bob near and shown Ann; Cy near but shown nobody (his choice); Di far away. The core's axes: x, up, then the game's y.
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);auto& d=s.add(4,"Di",{1000,0,0});
    s.run(1000);CHECK(b.sees(1)&&s.relay->shows(2,1)&&s.relay->areNear(3,1)&&!s.relay->shows(3,1)&&!s.relay->areNear(4,1));
    s.clear();
    auto steered=[&](Sim::Peer& p){return p.count(bc::Type::Steered);};
    std::vector<bc::SteerGroup> groups={steerGroup(0,0,3),steerGroup(0,1,2)};
    CHECK(a.client->steer(groups,a.clock(s.now)));s.step(10);
    auto got=b.client->takeSteers();
    CHECK(got.size()==1&&got[0].source==1&&got[0].name=="Ann"&&got[0].groups==groups);
    CHECK(steered(b)==1&&steered(a)==0&&steered(c)==0&&steered(d)==0&&c.client->takeSteers().empty()&&d.client->takeSteers().empty());
    CHECK(s.relay->stats().steers==1&&s.relay->stats().steersSent==1&&s.relay->stats().steerBytesIn==bc::steerSize({1,1,groups})&&s.relay->stats().steerBytesOut==bc::steerSize({1,1,groups}));
    // The rate: another within SteerEveryMs is dropped by the server (the game's own check skipped), the next one taken.
    uint64_t first=s.now;s.now=first+bc::SteerEveryMs-50;s.raw(a.address,steerRaw(1,groups));
    CHECK(steered(b)==1&&s.relay->stats().steersRefused==1);
    s.now=first+bc::SteerEveryMs;s.raw(a.address,steerRaw(1,groups));CHECK(steered(b)==2&&s.relay->stats().steers==2);
    // Reach: a cell whose centre is beyond SteerReachMetres from where the server has Ann (cell 2,0: centre 320 m away).
    s.now+=bc::SteerEveryMs;s.raw(a.address,steerRaw(1,{steerGroup(0,0,1),steerGroup(2,0,1)}));CHECK(steered(b)==2&&s.relay->stats().steersRefused==2);
    s.now+=bc::SteerEveryMs;s.raw(a.address,steerRaw(1,{steerGroup(-3,-1,1)}));CHECK(steered(b)==2&&s.relay->stats().steersRefused==3);   // centre (-320,-64): 326 m
    // The rule: off, nothing goes; on again, it does.
    rule=false;s.now+=bc::SteerEveryMs;s.raw(a.address,steerRaw(1,groups));CHECK(steered(b)==2&&s.relay->stats().steersRefused==4);
    rule=true;s.now+=bc::SteerEveryMs;s.raw(a.address,steerRaw(1,groups));CHECK(steered(b)==3);
    // Senders: a stranger's address, and one player in another's name, are not taken.
    auto unknown=s.relay->stats().unknownSource,spoofed=s.relay->stats().spoofed;
    s.now+=bc::SteerEveryMs;s.raw(Stranger,steerRaw(1,groups));s.raw(c.address,steerRaw(1,groups));s.raw(d.address,steerRaw(2,groups));
    CHECK(s.relay->stats().unknownSource==unknown+1&&s.relay->stats().spoofed==spoofed+2&&steered(b)==3&&steered(a)==0&&s.stray.empty());
    // Bob's own goes to Ann (shown him), not to Cy or Di.
    s.now+=bc::SteerEveryMs;CHECK(b.client->steer({steerGroup(0,0,1)},b.clock(s.now)));s.step(10);
    CHECK(steered(a)==1&&steered(c)==0&&steered(d)==0&&a.client->takeSteers().size()==1);
}
// Enemy animation (core/broadcast.h types 116, 117): an ACT to the players near who are shown the sender and to nobody
// else, one every ActEveryMs, only under the `enemies` rule and with a place for the sender; the payload is never read.
static Buffer actRaw(uint64_t player,uint32_t sequence,const std::vector<uint8_t>& payload){
    bc::Act k;k.player=player;k.sequence=sequence;k.payload=payload.data();k.size=payload.size();return bc::encodeAct(k);}
static void acts(){
    bool rule=true;RelayConfig config;config.steer=[&]{return rule;};Sim s(config);
    // Bob near and shown Ann; Cy near but shown nobody (his choice); Di far away.
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);auto& d=s.add(4,"Di",{1000,0,0});
    s.run(1000);CHECK(b.sees(1)&&s.relay->shows(2,1)&&s.relay->areNear(3,1)&&!s.relay->shows(3,1)&&!s.relay->areNear(4,1));
    s.clear();
    auto acted=[&](Sim::Peer& p){return p.count(bc::Type::Acted);};
    std::vector<uint8_t> pay(bc::ActMax);for(size_t i=0;i<pay.size();++i)pay[i]=uint8_t(i*13+5);   // nothing the relay could parse
    std::vector<uint8_t> small(pay.begin(),pay.begin()+37);
    CHECK(a.client->act(small.data(),small.size(),a.clock(s.now)));s.step(10);
    auto got=b.client->takeActs();
    CHECK(got.size()==1&&got[0].player==1&&got[0].sequence==1&&got[0].payload==small);
    CHECK(acted(b)==1&&acted(a)==0&&acted(c)==0&&acted(d)==0&&c.client->takeActs().empty()&&d.client->takeActs().empty());
    CHECK(s.relay->stats().acts==1&&s.relay->stats().actsSent==1&&s.relay->stats().actBytesIn==bc::ActHeader+37&&s.relay->stats().actBytesOut==bc::ActHeader+37&&s.relay->stats().actsRefused==0);
    // The rate: another within ActEveryMs is dropped by the server (the game's own check skipped), the next one taken.
    uint64_t first=s.now;s.now=first+bc::ActEveryMs-5;s.raw(a.address,actRaw(1,2,small));
    CHECK(acted(b)==1&&s.relay->stats().actsRefused==1);
    s.now=first+bc::ActEveryMs;s.raw(a.address,actRaw(1,2,small));CHECK(acted(b)==2&&s.relay->stats().acts==2);
    // The largest payload goes through whole.
    s.now+=bc::ActEveryMs;s.raw(a.address,actRaw(1,3,pay));
    got=b.client->takeActs();CHECK(got.size()==2&&got[1].sequence==3&&got[1].payload==pay&&s.relay->stats().actBytesOut==3*bc::ActHeader+2*37+bc::ActMax);
    // The rule: off, nothing goes; on again, it does.
    rule=false;s.now+=bc::ActEveryMs;s.raw(a.address,actRaw(1,4,small));CHECK(acted(b)==3&&s.relay->stats().actsRefused==2);
    rule=true;s.now+=bc::ActEveryMs;s.raw(a.address,actRaw(1,5,small));CHECK(acted(b)==4&&b.client->takeActs().size()==1);
    // Senders: a stranger's address, and one player in another's name, are not taken.
    auto unknown=s.relay->stats().unknownSource,spoofed=s.relay->stats().spoofed;
    s.now+=bc::ActEveryMs;s.raw(Stranger,actRaw(1,6,small));s.raw(c.address,actRaw(1,6,small));s.raw(d.address,actRaw(2,6,small));
    CHECK(s.relay->stats().unknownSource==unknown+1&&s.relay->stats().spoofed==spoofed+2&&acted(b)==4&&acted(a)==0&&s.stray.empty());
    // Bob's own goes to Ann (shown him), not to Cy or Di.
    s.now+=bc::ActEveryMs;CHECK(b.client->act(small.data(),small.size(),b.clock(s.now)));s.step(10);
    CHECK(acted(a)==1&&acted(c)==0&&acted(d)==0&&a.client->takeActs().size()==1);
    // A malformed one (size 0, ActMax+1, a reserved byte) is dropped as malformed, never forwarded.
    auto bad=actRaw(2,9,small);auto malformed=s.relay->stats().malformed;s.now+=bc::ActEveryMs;
    {auto v=bad;v[22]=1;s.raw(b.address,v);v=bad;v.resize(bc::ActHeader);v[20]=0;v[21]=0;s.raw(b.address,v);
     v=actRaw(2,9,pay);v.push_back(0);v[20]=uint8_t((bc::ActMax+1)&255);v[21]=uint8_t((bc::ActMax+1)>>8);s.raw(b.address,v);}
    CHECK(s.relay->stats().malformed==malformed+3&&acted(a)==1);
}
// Shots (core/broadcast.h types 118, 119): a SHOT goes to the players near who are shown the sender and to nobody else, one every
// relayActEveryMs, with a place for the sender and no rule of the server's; the payload is never read.
static Buffer shotRaw(uint64_t player,uint32_t sequence,const std::vector<uint8_t>& payload){
    bc::Act k;k.player=player;k.sequence=sequence;k.payload=payload.data();k.size=payload.size();return bc::encodeShot(k);}
static void shots(){
    bool rule=false;RelayConfig config;config.steer=[&]{return rule;};Sim s(config);   // the `enemies` rule is off: shots are not under it
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);auto& d=s.add(4,"Di",{1000,0,0});
    s.run(1000);CHECK(b.sees(1)&&s.relay->shows(2,1)&&s.relay->areNear(3,1)&&!s.relay->shows(3,1)&&!s.relay->areNear(4,1));
    s.clear();
    auto shotted=[&](Sim::Peer& p){return p.count(bc::Type::Shotted);};
    std::vector<uint8_t> pay(bc::ShotMax);for(size_t i=0;i<pay.size();++i)pay[i]=uint8_t(i*17+9);
    std::vector<uint8_t> small(pay.begin(),pay.begin()+54);
    CHECK(a.client->shot(small.data(),small.size(),a.clock(s.now)));s.step(10);
    auto got=b.client->takeShots();
    CHECK(got.size()==1&&got[0].player==1&&got[0].sequence==1&&got[0].payload==small);
    CHECK(shotted(b)==1&&shotted(a)==0&&shotted(c)==0&&shotted(d)==0&&c.client->takeShots().empty()&&d.client->takeShots().empty());
    CHECK(s.relay->stats().shots==1&&s.relay->stats().shotsSent==1&&s.relay->stats().shotBytesIn==bc::ShotHeader+54&&s.relay->stats().shotBytesOut==bc::ShotHeader+54&&s.relay->stats().shotsRefused==0);
    CHECK(s.relay->stats().acts==0&&b.client->takeActs().empty());   // a shot is not an ACT
    uint64_t first=s.now;s.now=first+bc::ShotEveryMs-5;s.raw(a.address,shotRaw(1,2,small));
    CHECK(shotted(b)==1&&s.relay->stats().shotsRefused==1);
    s.now=first+bc::ShotEveryMs;s.raw(a.address,shotRaw(1,2,small));CHECK(shotted(b)==2&&s.relay->stats().shots==2);
    s.now+=bc::ShotEveryMs;s.raw(a.address,shotRaw(1,3,pay));
    got=b.client->takeShots();CHECK(got.size()==2&&got[1].sequence==3&&got[1].payload==pay);
    auto unknown=s.relay->stats().unknownSource,spoofed=s.relay->stats().spoofed;
    s.now+=bc::ShotEveryMs;s.raw(Stranger,shotRaw(1,6,small));s.raw(c.address,shotRaw(1,6,small));s.raw(d.address,shotRaw(2,6,small));
    CHECK(s.relay->stats().unknownSource==unknown+1&&s.relay->stats().spoofed==spoofed+2&&shotted(b)==3&&shotted(a)==0);
    s.now+=bc::ShotEveryMs;CHECK(b.client->shot(small.data(),small.size(),b.clock(s.now)));s.step(10);
    CHECK(shotted(a)==1&&shotted(c)==0&&shotted(d)==0&&a.client->takeShots().size()==1);
    // The rate is each player's own, and one player's ACT does not spend his shot's turn.
    s.now+=bc::ShotEveryMs;CHECK(a.client->act(small.data(),small.size(),a.clock(s.now)));
    s.now+=1;s.raw(a.address,shotRaw(1,8,small));CHECK(shotted(b)==4);
}
// No place for the sender: a SHOT before the relay has any presence of him is refused (and counted), never sent on.
static void shotsNoPlace(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});
    s.run(1000);s.clear();
    auto& e=s.place(5);{bc::ClientConfig c;c.id=5;c.token="group";c.nickname="Eve";c.build=buildOf(1);c.game=ds::GameBuild;e.client=std::make_unique<bc::Client>(c,s.sender(&e));}
    s.step(300);CHECK(e.client->online());
    std::vector<uint8_t> small(40,7);
    s.raw(e.address,shotRaw(5,1,small));
    CHECK(s.relay->stats().shotsRefused==1&&s.relay->stats().shots==0&&b.client->takeShots().empty()&&a.client->takeShots().empty());
}
// Driven vehicles (core/broadcast.h types 122, 123): a DRIVE goes to the players near who are shown the sender and to nobody else, at the
// rate of four fifths of DriveEveryMs, with a place for the sender and no rule of the server's; the payload is never read.
static Buffer driveRaw(uint64_t player,uint32_t sequence,const std::vector<uint8_t>& payload){
    bc::Act k;k.player=player;k.sequence=sequence;k.payload=payload.data();k.size=payload.size();return bc::encodeDrive(k);}
static void drives(){
    bool rule=false;RelayConfig config;config.steer=[&]{return rule;};Sim s(config);   // the `enemies` rule is off: drives are not under it
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);auto& d=s.add(4,"Di",{1000,0,0});
    s.run(1000);CHECK(b.sees(1)&&s.relay->shows(2,1)&&s.relay->areNear(3,1)&&!s.relay->shows(3,1)&&!s.relay->areNear(4,1));
    s.clear();
    auto driven=[&](Sim::Peer& p){return p.count(bc::Type::Driven);};
    std::vector<uint8_t> pay(bc::DriveMax);for(size_t i=0;i<pay.size();++i)pay[i]=uint8_t(i*19+7);
    std::vector<uint8_t> small(pay.begin(),pay.begin()+80);
    CHECK(a.client->drive(small.data(),small.size(),a.clock(s.now)));s.step(10);
    auto got=b.client->takeDrives();
    CHECK(got.size()==1&&got[0].player==1&&got[0].sequence==1&&got[0].payload==small);
    CHECK(driven(b)==1&&driven(a)==0&&driven(c)==0&&driven(d)==0&&c.client->takeDrives().empty()&&d.client->takeDrives().empty());
    CHECK(s.relay->stats().drives==1&&s.relay->stats().drivesSent==1&&s.relay->stats().driveBytesIn==bc::DriveHeader+80&&s.relay->stats().driveBytesOut==bc::DriveHeader+80&&s.relay->stats().drivesRefused==0);
    CHECK(s.relay->stats().acts==0&&b.client->takeActs().empty());   // a drive is not an ACT
    uint64_t first=s.now;s.now=first+bc::DriveEveryMs*4/5-5;s.raw(a.address,driveRaw(1,2,small));
    CHECK(driven(b)==1&&s.relay->stats().drivesRefused==1);
    s.now=first+bc::DriveEveryMs*4/5;s.raw(a.address,driveRaw(1,2,small));CHECK(driven(b)==2&&s.relay->stats().drives==2);
    s.now+=bc::DriveEveryMs;s.raw(a.address,driveRaw(1,3,pay));
    got=b.client->takeDrives();CHECK(got.size()==2&&got[1].sequence==3&&got[1].payload==pay);
    auto unknown=s.relay->stats().unknownSource,spoofed=s.relay->stats().spoofed;
    s.now+=bc::DriveEveryMs;s.raw(Stranger,driveRaw(1,6,small));s.raw(c.address,driveRaw(1,6,small));s.raw(d.address,driveRaw(2,6,small));
    CHECK(s.relay->stats().unknownSource==unknown+1&&s.relay->stats().spoofed==spoofed+2&&driven(b)==3&&driven(a)==0);
    s.now+=bc::DriveEveryMs;CHECK(b.client->drive(small.data(),small.size(),b.clock(s.now)));s.step(10);
    CHECK(driven(a)==1&&driven(c)==0&&driven(d)==0&&a.client->takeDrives().size()==1);
}
// No place for the sender: a DRIVE before the relay has any presence of him is refused (and counted), never sent on.
static void drivesNoPlace(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});
    s.run(1000);s.clear();
    auto& e=s.place(5);{bc::ClientConfig c;c.id=5;c.token="group";c.nickname="Eve";c.build=buildOf(1);c.game=ds::GameBuild;e.client=std::make_unique<bc::Client>(c,s.sender(&e));}
    s.step(300);CHECK(e.client->online());
    std::vector<uint8_t> small(40,7);
    s.raw(e.address,driveRaw(5,1,small));
    CHECK(s.relay->stats().drivesRefused==1&&s.relay->stats().drives==0&&b.client->takeDrives().empty()&&a.client->takeDrives().empty());
}
// No place for the sender: an ACT before the relay has any presence of him is refused (and counted), never sent on.
static void actsNoPlace(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});
    s.run(1000);s.clear();
    auto& e=s.place(5);{bc::ClientConfig c;c.id=5;c.token="group";c.nickname="Eve";c.build=buildOf(1);c.game=ds::GameBuild;e.client=std::make_unique<bc::Client>(c,s.sender(&e));}   // no position given: the relay has no place for her
    s.step(300);CHECK(e.client->online());
    std::vector<uint8_t> small(8,7);
    s.raw(e.address,actRaw(5,1,small));
    CHECK(s.relay->stats().actsSent==0&&s.relay->stats().acts==0&&s.relay->stats().actsRefused==1&&b.client->takeActs().empty()&&a.client->takeActs().empty());
}
// Sound and voice (core/broadcast.h types 120, 121): a SOUND to the players near who are shown the sender and to nobody else, one every
// relayActEveryMs (the relay's one ACT timer), with a place for the sender and under no rule; the payload is never read.
static Buffer soundRaw(uint64_t player,uint32_t sequence,const std::vector<uint8_t>& payload){
    bc::Act k;k.player=player;k.sequence=sequence;k.payload=payload.data();k.size=payload.size();return bc::encodeSound(k);}
static void sounds(){
    Sim s;
    // Bob near and shown Ann; Cy near but shown nobody (his choice); Di far away.
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);auto& d=s.add(4,"Di",{1000,0,0});
    s.run(1000);CHECK(b.sees(1)&&s.relay->shows(2,1)&&s.relay->areNear(3,1)&&!s.relay->shows(3,1)&&!s.relay->areNear(4,1));
    s.clear();
    auto sounded=[&](Sim::Peer& p){return p.count(bc::Type::Sounded);};
    std::vector<uint8_t> pay(bc::SoundMax);for(size_t i=0;i<pay.size();++i)pay[i]=uint8_t(i*13+5);   // nothing the relay could parse
    std::vector<uint8_t> small(pay.begin(),pay.begin()+37);
    CHECK(a.client->sound(small.data(),small.size(),a.clock(s.now)));s.step(10);
    auto got=b.client->takeSounds();
    CHECK(got.size()==1&&got[0].player==1&&got[0].sequence==1&&got[0].payload==small);
    CHECK(sounded(b)==1&&sounded(a)==0&&sounded(c)==0&&sounded(d)==0&&c.client->takeSounds().empty()&&d.client->takeSounds().empty());   // the interest cull: only the near, shown player
    CHECK(s.relay->stats().sounds==1&&s.relay->stats().soundsSent==1&&s.relay->stats().soundBytesIn==bc::SoundHeader+37&&s.relay->stats().soundBytesOut==bc::SoundHeader+37&&s.relay->stats().soundsRefused==0);
    // The rate: another within the timer is dropped by the server (the game's own check skipped), the next one taken.
    uint64_t first=s.now;s.now=first+bc::ActEveryMs-5;s.raw(a.address,soundRaw(1,2,small));
    CHECK(sounded(b)==1&&s.relay->stats().soundsRefused==1);
    s.now=first+bc::ActEveryMs;s.raw(a.address,soundRaw(1,2,small));CHECK(sounded(b)==2&&s.relay->stats().sounds==2);
    // The largest payload goes through whole.
    s.now+=bc::ActEveryMs;s.raw(a.address,soundRaw(1,3,pay));
    got=b.client->takeSounds();CHECK(got.size()==2&&got[1].sequence==3&&got[1].payload==pay&&s.relay->stats().soundBytesOut==3*bc::SoundHeader+2*37+bc::SoundMax);
    // Senders: a stranger's address, and one player in another's name, are not taken.
    auto unknown=s.relay->stats().unknownSource,spoofed=s.relay->stats().spoofed;
    s.now+=bc::ActEveryMs;s.raw(Stranger,soundRaw(1,6,small));s.raw(c.address,soundRaw(1,6,small));s.raw(d.address,soundRaw(2,6,small));
    CHECK(s.relay->stats().unknownSource==unknown+1&&s.relay->stats().spoofed==spoofed+2&&sounded(b)==3&&sounded(a)==0&&s.stray.empty());
    // Bob's own goes to Ann (shown him), not to Cy or Di.
    s.now+=bc::ActEveryMs;CHECK(b.client->sound(small.data(),small.size(),b.clock(s.now)));s.step(10);
    CHECK(sounded(a)==1&&sounded(c)==0&&sounded(d)==0&&a.client->takeSounds().size()==1);
    // A malformed one (size 0, SoundMax+1, a reserved byte) is dropped as malformed, never forwarded.
    auto bad=soundRaw(2,9,small);auto malformed=s.relay->stats().malformed;s.now+=bc::ActEveryMs;
    {auto v=bad;v[22]=1;s.raw(b.address,v);v=bad;v.resize(bc::SoundHeader);v[20]=0;v[21]=0;s.raw(b.address,v);
     v=soundRaw(2,9,pay);v.push_back(0);v[20]=uint8_t((bc::SoundMax+1)&255);v[21]=uint8_t((bc::SoundMax+1)>>8);s.raw(b.address,v);}
    CHECK(s.relay->stats().malformed==malformed+3&&sounded(a)==1);
}
// No place for the sender: a SOUND before the relay has any presence of him is refused (and counted), never sent on.
static void soundsNoPlace(){
    Sim s;auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});
    s.run(1000);s.clear();
    auto& e=s.place(5);{bc::ClientConfig c;c.id=5;c.token="group";c.nickname="Eve";c.build=buildOf(1);c.game=ds::GameBuild;e.client=std::make_unique<bc::Client>(c,s.sender(&e));}   // no position given: the relay has no place for her
    s.step(300);CHECK(e.client->online());
    std::vector<uint8_t> small(8,7);
    s.raw(e.address,soundRaw(5,1,small));
    CHECK(s.relay->stats().soundsSent==0&&s.relay->stats().sounds==0&&s.relay->stats().soundsRefused==1&&b.client->takeSounds().empty()&&a.client->takeSounds().empty());
}
// The budget: ten players around one camp, one of them its authority with twelve MULEs, two STEERs a second for 10 s.
static void steerBudget(){
    Sim s;const unsigned N=10;
    for(unsigned i=0;i<N;++i){auto& p=s.add(1+i,"P"+std::to_string(i),{60+5.*i,0,60});p.pose=circle({60+5.*i,0,60});}
    s.run(2000);
    std::vector<bc::SteerGroup> groups={steerGroup(0,0,12)};auto& a=*s.peers[0];
    auto beforeOut=s.relay->stats().steerBytesOut;auto beforeFrames=s.relay->stats().frameBytes;
    for(unsigned t=0;t<10000;t+=10){if(t%500==0)CHECK(a.client->steer(groups,a.clock(s.now)));s.step(10);}
    double toEach=double(s.relay->stats().steerBytesOut-beforeOut)/double(N-1)/10.,frames=double(s.relay->stats().frameBytes-beforeFrames)/double(N)/10.;
    double fromIt=double(a.client->counters().steerBytes)/10.;
    std::printf("broadcast relay: MULE positions, 10 players at one camp, 12 MULEs from one authority: %.0f bytes a second up from it, %.0f to each other player (presence frames %.0f)\n",fromIt,toEach,frames);
    CHECK(s.relay->stats().steers==20&&s.relay->stats().steersSent==20*(N-1));
    CHECK(fromIt<=2*bc::steerSize({1,1,groups})+1&&toEach<=2*bc::steerSize({1,1,groups})+1&&toEach<700);
}

// A route challenge started together (../docs/ROUTES.md, "Starting together"): Ann's RaceStart comes back as RaceGo to her
// and, at the same moment, to Bob (10 m) and Ed (80 m), shown her; not to Cy (near, not shown her), Fay (150 m: shown her,
// beyond RaceReachMetres) or Di (far). A second start within RaceEveryMs, one from far from where the server has her and
// a RaceGo sent by a player are refused; the client takes the answer to its own start.
static void raceRelay(){
    Sim s;
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);
    auto& d=s.add(4,"Di",{3000,0,0});auto& e=s.add(5,"Ed",{0,0,80});auto& f=s.add(6,"Fay",{0,0,150});
    s.run(1000);CHECK(s.relay->shows(2,1)&&s.relay->shows(5,1)&&s.relay->shows(6,1)&&!s.relay->shows(3,1)&&!s.relay->areNear(4,1));
    s.clear();
    auto got=[&](Sim::Peer& p){return p.count(bc::Type::Signalled);};
    CHECK(a.client->signal(bc::SignalKind::RaceStart,0xabcd1234u,0,{1,0,2},a.clock(s.now)));s.step(10);
    CHECK(got(a)==1&&got(b)==1&&got(e)==1&&got(c)==0&&got(d)==0&&got(f)==0&&s.relay->stats().races==1);
    {auto n=a.client->takeSignals();CHECK(n.size()==1&&n[0].source==1&&n[0].kind==bc::SignalKind::RaceGo&&n[0].serial==0xabcd1234u);}
    {auto n=b.client->takeSignals();CHECK(n.size()==1&&n[0].source==1&&n[0].name=="Ann"&&n[0].kind==bc::SignalKind::RaceGo&&n[0].serial==0xabcd1234u);}
    auto refused=s.relay->stats().signalsRefused;
    s.step(600);s.raw(a.address,signalRaw(1,bc::SignalKind::RaceStart,7,0,{0,0,0}));   // within RaceEveryMs
    s.step(600);s.raw(b.address,signalRaw(2,bc::SignalKind::RaceStart,8,0,{900,0,0}));   // far from where Bob is
    s.step(600);s.raw(b.address,signalRaw(2,bc::SignalKind::RaceGo,9,0,{10,0,0}));       // the server's answer, from a player
    CHECK(s.relay->stats().signalsRefused==refused+3&&got(a)==1&&got(b)==1&&s.relay->stats().races==1);
    s.step(bc::RaceEveryMs);s.raw(a.address,signalRaw(1,bc::SignalKind::RaceStart,10,0,{0,0,0}));
    CHECK(s.relay->stats().races==2&&got(a)==2&&got(b)==2);
    // On the wire: a start names nobody (a target is refused); kinds above the ones known are refused.
    bc::Signal k;k.player=1;k.kind=bc::SignalKind::RaceStart;k.serial=1;k.target=2;CHECK(!bc::detail::signalValid(k));
    k.target=0;CHECK(bc::detail::signalValid(k));
    auto raw=signalRaw(1,bc::SignalKind::RaceStart,1,0,{0,0,0});raw[16]=113;bc::Message m;CHECK(bc::parse(raw.data(),raw.size(),m)==bc::Error::Range);
}

// Jobs (../docs/reference/features/jobs.md, "Interfaces as built"): a convoy is joined only by a JobJoin naming it (at the
// countdown), in the group of a member near. Ann, Bob and Di join convoy 77 at the start; Di then goes 3 km away. Ann's
// JobEvent reaches Bob (near, shown her) and Di (a member, far), not Cy (near, not shown her), nor Ed (who joined convoy
// 77 of the same job from 3 km: his own group), nor Gus (far, who only named 77 in a JobEvent); neither Ed's nor Gus's
// events reach the convoy. Her JobJoin reaches Bob only. After Di's JobLeave her events stop reaching him. Job signals
// have their own rate: a second one within JobEveryMs (the player's spacing, brought closer on the way) is taken, a ninth
// within JobBurstMs is refused, a ping beside it is not.
// The rule open_play: a wish to play a job reaches every player of the server, however far, and the job list is told; without the rule only those near.
static void wishForEveryone(){
    for(const bool open:{true,false}){
        RelayConfig c;std::vector<std::string> told;c.askEveryone=[open]{return open;};c.asked=[&](uint64_t id,const std::string& name,uint32_t digest,uint8_t mode){told.push_back(std::to_string(id)+name+std::to_string(digest)+"/"+std::to_string(mode));};
        Sim s(c);auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& f=s.add(3,"Fay",{9000,0,0});s.run(1500);for(auto* p:{&a,&b,&f})p->client->takeSignals();
        CHECK(a.client->signal(bc::SignalKind::JobJoin,7,bc::jobTarget(0,2,1,0),{0,0,0},a.clock(s.now)));s.step(20);
        const auto near=b.client->takeSignals(),far=f.client->takeSignals();
        CHECK(near.size()==1&&near[0].name=="Ann"&&far.size()==size_t(open)&&told==(open?std::vector<std::string>{"1Ann7/2"}:std::vector<std::string>{}));
        if(open)CHECK(far[0].source==1&&far[0].kind==bc::SignalKind::JobJoin&&far[0].serial==7);
        s.step(3000);CHECK(a.client->signal(bc::SignalKind::JobJoin,7,bc::jobTarget(0,2,1,0),{0,0,0},a.clock(s.now)));s.step(20);CHECK(f.client->takeSignals().empty());   // not more than one every ten seconds
        s.step(8000);CHECK(a.client->signal(bc::SignalKind::JobJoin,7,bc::jobTarget(0,2,1,0),{0,0,0},a.clock(s.now)));s.step(20);CHECK(f.client->takeSignals().size()==size_t(open));}
}
// A run under way on a server open to everyone: who joins it from far away is of the same group, both hear each other, and the list is told of it.
// Without the rule he is alone with the convoy's number, as before.
static void runUnderWay(){
    {   // A wish withdrawn: everyone hears it at once, however soon after it, and the list too.
        RelayConfig c;std::vector<uint64_t> gone;c.askEveryone=[]{return true;};c.askedNoMore=[&](uint64_t id,uint32_t digest){gone.push_back(id*100+digest);};
        Sim s(c);auto& a=s.add(1,"Ann",{0,0,0});auto& f=s.add(3,"Fay",{9000,0,0});s.run(1500);f.client->takeSignals();
        CHECK(a.client->signal(bc::SignalKind::JobJoin,7,bc::jobTarget(0,2,1,0),{0,0,0},a.clock(s.now)));s.step(1000);CHECK(f.client->takeSignals().size()==1&&gone.empty());
        CHECK(a.client->signal(bc::SignalKind::JobJoin,7,bc::jobTarget(0,2,bc::JobStateNone,0),{0,0,0},a.clock(s.now)));s.step(1000);const auto n=f.client->takeSignals();CHECK(n.size()==1&&bc::jobArg(n[0].target)==0&&gone==std::vector<uint64_t>{107});}
    for(const bool open:{true,false}){
        RelayConfig c;std::vector<std::string> told;c.askEveryone=[open]{return open;};c.running=[&](uint64_t id,const std::string& name,uint32_t digest,uint8_t mode,uint32_t team){told.push_back(std::to_string(id)+name+std::to_string(digest)+"/"+std::to_string(mode)+"/"+std::to_string(team));};
        std::vector<std::string> out;c.ranOut=[&](uint64_t id,uint32_t digest,uint32_t team){out.push_back(std::to_string(id)+"/"+std::to_string(digest)+"/"+std::to_string(team));};
        Sim s(c);auto& a=s.add(1,"Ann",{0,0,0});auto& f=s.add(3,"Fay",{9000,0,0});auto& x=s.add(4,"Xi",{9000,0,20});s.run(1500);
        CHECK(a.client->signal(bc::SignalKind::JobJoin,7,bc::jobTarget(77,2,bc::JobStateHeld,0),{0,0,0},a.clock(s.now)));s.step(1000);CHECK(told.empty());
        CHECK(a.client->signal(bc::SignalKind::JobJoin,7,bc::jobTarget(77,2,bc::JobStateRunning,0),{0,0,0},a.clock(s.now)));s.step(1000);CHECK(told==(open?std::vector<std::string>{"1Ann7/2/77"}:std::vector<std::string>{}));
        for(auto* p:{&a,&f,&x})p->client->takeSignals();
        CHECK(f.client->signal(bc::SignalKind::JobJoin,7,bc::jobTarget(77,2,bc::JobStateHeld,0),{9000,0,0},f.clock(s.now)));s.step(1000);
        CHECK(a.client->takeSignals().size()==size_t(open));                                     // Ann hears that he comes
        CHECK(a.client->signal(bc::SignalKind::JobEvent,7,bc::jobTarget(77,16,5,3),{0,0,0},a.clock(s.now)));s.step(1000);CHECK(f.client->takeSignals().size()==size_t(open));
        CHECK(f.client->signal(bc::SignalKind::JobEvent,7,bc::jobTarget(77,1,0,1),{9000,0,0},f.clock(s.now)));s.step(1000);CHECK(a.client->takeSignals().size()==size_t(open));
        bool stranger=false;for(auto& k:x.client->takeSignals())stranger|=k.source==1;CHECK(!stranger);
        // Through with it: the list hears that at once, once, and not from one who was not in it.
        CHECK(out.empty()&&x.client->signal(bc::SignalKind::JobLeave,7,bc::jobTarget(77,3,0,0),{9000,0,20},x.clock(s.now)));s.step(1000);CHECK(out.empty());
        for(int i=0;i<2;++i){CHECK(a.client->signal(bc::SignalKind::JobLeave,7,bc::jobTarget(77,3,0,0),{0,0,0},a.clock(s.now)));s.step(1000);}CHECK(out==std::vector<std::string>{"1/7/77"});}
}
static void jobRelay(){
    Sim s;
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{10,0,0});auto& c=s.add(3,"Cy",{20,0,0},buildOf(1),ds::GameBuild,bc::Show::Nobody);
    auto& d=s.add(4,"Di",{30,0,0});auto& e=s.add(5,"Ed",{0,0,3000});auto& g=s.add(6,"Gus",{3000,0,3000});
    d.pose=circle({30,0,0});
    s.run(1000);CHECK(s.relay->shows(2,1)&&!s.relay->shows(3,1)&&s.relay->areNear(4,1)&&!s.relay->areNear(5,1));
    const uint32_t job=0xabcd1234u;
    CHECK(a.client->signal(bc::SignalKind::JobJoin,job,bc::jobTarget(77,1,3,0),{1,0,0},a.clock(s.now)));
    CHECK(b.client->signal(bc::SignalKind::JobJoin,job,bc::jobTarget(77,1,3,0),{10,0,0},b.clock(s.now)));
    CHECK(d.client->signal(bc::SignalKind::JobJoin,job,bc::jobTarget(77,1,3,0),{30,0,0},d.clock(s.now)));
    CHECK(e.client->signal(bc::SignalKind::JobJoin,job,bc::jobTarget(77,1,3,0),{0,0,3000},e.clock(s.now)));
    CHECK(g.client->signal(bc::SignalKind::JobEvent,job,bc::jobTarget(77,1,0,1),{3000,0,3000},g.clock(s.now)));s.step(10);
    d.pose=circle({3000,0,0});s.run(1500);CHECK(!s.relay->areNear(4,1));
    s.clear();for(auto* p:{&a,&b,&c,&d,&e,&g})p->client->takeSignals();
    auto got=[&](Sim::Peer& p){return p.count(bc::Type::Signalled);};
    const auto before=s.relay->stats().jobSignals;
    CHECK(a.client->signal(bc::SignalKind::JobEvent,job,bc::jobTarget(77,2,3,1),{1,0,0},a.clock(s.now)));s.step(10);
    CHECK(got(b)==1&&got(d)==1&&got(c)==0&&got(e)==0&&got(g)==0&&got(a)==0&&s.relay->stats().jobSignals==before+1);
    {auto n=d.client->takeSignals();CHECK(n.size()==1&&n[0].source==1&&n[0].kind==bc::SignalKind::JobEvent&&bc::jobTeam(n[0].target)==77&&bc::jobArg(n[0].target)==3);}
    // Naming the convoy is not joining it: Ed's (another group) and Gus's (no JobJoin) events reach nobody of it.
    CHECK(e.client->signal(bc::SignalKind::JobEvent,job,bc::jobTarget(77,2,9,1),{0,0,3000},e.clock(s.now)));
    CHECK(g.client->signal(bc::SignalKind::JobEvent,job,bc::jobTarget(77,2,9,2),{3000,0,3000},g.clock(s.now)));s.step(10);
    CHECK(got(a)==0&&got(b)==1&&got(d)==1);
    auto refused=s.relay->stats().signalsRefused;
    s.raw(a.address,signalRaw(1,bc::SignalKind::JobEvent,job,bc::jobTarget(77,2,4,2),{1,0,0}));s.step(10);   // within JobEveryMs
    CHECK(s.relay->stats().signalsRefused==refused&&got(b)==2&&got(d)==2);
    for(uint16_t q=3;q<=9;++q){s.raw(a.address,signalRaw(1,bc::SignalKind::JobEvent,job,bc::jobTarget(77,2,4,q),{1,0,0}));s.step(10);}
    CHECK(s.relay->stats().signalsRefused==refused+1&&got(b)==8);   // the ninth within JobBurstMs
    CHECK(a.client->signal(bc::SignalKind::Ping,5,0,{1,0,0},a.clock(s.now)));s.step(10);CHECK(got(b)==9);       // a ping is not held by it
    s.step(bc::JobBurstMs);CHECK(a.client->signal(bc::SignalKind::JobJoin,job,bc::jobTarget(77,1,2,0),{1,0,0},a.clock(s.now)));s.step(10);
    CHECK(got(b)==10&&got(d)==8);
    s.step(300);CHECK(d.client->signal(bc::SignalKind::JobLeave,job,bc::jobTarget(77,1,0,0),{3000,0,0},d.clock(s.now)));s.step(10);
    CHECK(got(a)==1&&got(b)==11);   // his leave reaches his convoy
    s.step(300);CHECK(a.client->signal(bc::SignalKind::JobEvent,job,bc::jobTarget(77,2,5,3),{1,0,0},a.clock(s.now)));s.step(10);
    CHECK(got(b)==12&&got(d)==8);
    s.step(300);s.raw(a.address,signalRaw(1,bc::SignalKind::JobEvent,job,bc::jobTarget(77,2,6,4),{900,0,0}));s.step(10);   // far from where she is
    CHECK(got(b)==12);
}
// Hostile mode (core/broadcast.h HostileHit 116, HostileAck 117): Ann shoves Bob (2 m, the same hostile convoy) only while
// the policy `hostile` is on, at most one every HostileEveryMs; never Ed (the same convoy, 20 m away), Fay (1 m away, a
// race of another convoy) or Cy (her friend, 2 m away) unless `friendly_fire` is on. Bob's answer reaches her.
static void hostileRelay(){
    bool hostile=false,friendly=false,action=true;RelayConfig cfg;cfg.hostileAction=[&](uint32_t,bool,bool){return action;};cfg.hostile=[&]{return hostile;};cfg.friendlyFire=[&]{return friendly;};
    cfg.viewer=[](uint64_t id){RelayViewer v;if(id==1)v.friends={3};return v;};
    Sim s(cfg);
    auto& a=s.add(1,"Ann",{0,0,0});auto& b=s.add(2,"Bob",{2,0,0});auto& c=s.add(3,"Cy",{-2,0,0});auto& e=s.add(5,"Ed",{20,0,0});auto& f=s.add(6,"Fay",{0,0,1});
    s.run(1000);CHECK(s.relay->shows(2,1)&&s.relay->shows(3,1)&&s.relay->shows(5,1)&&s.relay->shows(6,1));
    const uint32_t job=0xabcd1234u;
    for(auto* p:{&a,&b,&c,&e})CHECK(p->client->signal(bc::SignalKind::JobJoin,job,bc::jobTarget(77,bc::JobModeHostile,4,0),{0,0,0},p->clock(s.now)));
    CHECK(f.client->signal(bc::SignalKind::JobJoin,job,bc::jobTarget(78,2,4,0),{0,0,1},f.clock(s.now)));
    s.step(10);s.clear();for(auto* p:{&a,&b,&c,&e,&f})p->client->takeSignals();
    auto got=[&](Sim::Peer& p){size_t n=0;for(auto& k:p.client->takeSignals())n+=bc::hostileKind(k.kind)?1:0;return n;};
    auto shove=[&](uint64_t who,uint8_t seq){s.step(1100);CHECK(a.client->signal(bc::SignalKind::HostileHit,bc::hostileSerial(77,seq),who,{0,0,0},a.clock(s.now)));s.step(10);};
    shove(2,1);CHECK(got(b)==0&&s.relay->stats().hostileRefused==1);                  // the policy is off
    hostile=true;shove(2,2);CHECK(got(b)==1&&s.relay->stats().hostileHits==1);
    s.raw(a.address,signalRaw(1,bc::SignalKind::HostileHit,bc::hostileSerial(77,3),2,{0,0,0}));s.step(10);CHECK(got(b)==0);   // within HostileEveryMs
    shove(5,4);CHECK(got(e)==0);                                                       // 20 m away
    shove(6,5);CHECK(got(f)==0);                                                       // another convoy, a race
    shove(3,6);CHECK(got(c)==0);                                                       // her friend
    friendly=true;shove(3,7);CHECK(got(c)==1);
    s.step(1100);CHECK(b.client->signal(bc::SignalKind::HostileAck,bc::hostileSerial(77,2),1,{2,0,0},b.clock(s.now)));s.step(10);CHECK(got(a)==1);
    CHECK(s.relay->stats().hostileHits==2&&s.relay->stats().hostileAcks==1);
    action=false;s.step(1100);CHECK(a.client->signal(bc::SignalKind::HostileBattery,bc::hostileSerial(77,9),2,{0,0,0},a.clock(s.now)));s.step(10);CHECK(got(b)==0);
    action=true;s.step(1100);CHECK(a.client->signal(bc::SignalKind::HostileBattery,bc::hostileSerial(77,10),2,{0,0,0},a.clock(s.now)));s.step(10);CHECK(got(b)==1);
    bc::Signal k;k.player=1;k.kind=bc::SignalKind::HostileHit;k.serial=0x100;k.target=2;CHECK(!bc::detail::signalValid(k));   // sequence 0
}
// A race's rivals first (relay.cpp select): with a cap of 2, Ray is shown his two nearest; once he and the farthest of
// six (Uma, 40 m) say one convoy of one job, Uma takes a slot from the nearest strangers; after her JobLeave she is not
// held any more.
static void nearConvoy(){
    RelayConfig config;config.nearCap=2;Sim s(config);
    auto& r=s.add(1,"Ray",{0,0,0});for(unsigned i=0;i<6;++i)s.add(100+i,"Sam",{5.+7*i,0,0});
    s.run(1500);CHECK(s.relay->shows(1,100)&&s.relay->shows(1,101)&&!s.relay->shows(1,105));
    auto& u=*s.peers[6];const uint32_t job=0x1234u;
    CHECK(r.client->signal(bc::SignalKind::JobJoin,job,bc::jobTarget(91,2,4,0),{0,0,0},r.clock(s.now)));
    CHECK(u.client->signal(bc::SignalKind::JobJoin,job,bc::jobTarget(91,2,4,0),{40,0,0},u.clock(s.now)));s.run(500);
    CHECK(s.relay->shows(1,105)&&s.relay->shown(1)==2);
    CHECK(u.client->signal(bc::SignalKind::JobLeave,job,bc::jobTarget(91,3,0,0),{40,0,0},u.clock(s.now)));s.run(500);
    CHECK(!s.relay->shows(1,105)&&s.relay->shows(1,100)&&s.relay->shows(1,101));
}

int main(){
    marks();signalsRelay();casePokeRelay();rescueRelay();scansRelay();carryRelay();raceRelay();wishForEveryone();runUnderWay();jobRelay();hostileRelay();spots();steers();acts();actsNoPlace();shots();shotsNoPlace();sounds();soundsNoPlace();drives();drivesNoPlace();steerBudget();
    interest();teleport();shownState();senders();orderAndStamp();modesAndBuilds();batching();crowd();
    nearCap();nearConvoy();nearHysteresis();showChoice();hundred();
    if(failures)return 1;
    std::puts("broadcast relay tests passed");return 0;
}
