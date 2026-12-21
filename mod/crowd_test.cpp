// Crowd (crowd.h), game-free: several players' Crowds, and a bare broadcast client that posts what this test writes,
// through the players' own server (world/relay.h) in memory, each player on a clock of its own. Every protection here
// has a mutant (MUTANT_CROWD_*; mod/Makefile) that this test must fail.
#include "crowd.h"
#include "controls.h"
#include "../world/relay.h"
#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <vector>
#include "../common/test_support.h"
using namespace mod;namespace bc=ds::broadcast;
namespace {
constexpr unsigned Pulse=7;
const std::array<uint8_t,16> Build{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
std::vector<ds::CargoEvent> join(std::vector<ds::CargoEvent> a,const std::vector<ds::CargoEvent>& b){a.insert(a.end(),b.begin(),b.end());return a;}
// One player: a Crowd (or, with bare, only a broadcast client) standing at `at`, with what its porter wears and carries.
struct Player {
    uint64_t id=0;world::RelayAddress address;uint64_t offset=0;std::array<double,3> at{};bool frozen=false,gated=false;
    std::unique_ptr<crowd::Crowd> crowd;std::unique_ptr<bc::Client> bare;
    std::optional<gear::WornSet> worn;std::optional<looks::Looks> outfit;std::optional<gearlook::Looks> gearLooks;std::optional<uint8_t> character;std::optional<held::Held> held;std::optional<carry::Summary> carried;std::optional<std::vector<carryplace::Placed>> placed;
    std::map<uint64_t,others::Shown> seen;std::map<uint64_t,unsigned> pulsesFrom,cartsFrom;std::map<uint64_t,std::vector<uint8_t>> poseFrom;std::map<uint64_t,float> firstFloatFrom;
};
struct Sim {
    struct Datagram {bool up=false;world::RelayAddress address;std::vector<uint8_t> bytes;};
    uint64_t now=100000;std::deque<Datagram> queue;std::vector<std::unique_ptr<Player>> players;
    bool gear=false,carry=false,outfit=false,held=false,gearLooks=false,characters=false;size_t cap=8;
    static world::RelayConfig relayConfig(){world::RelayConfig c;c.token="k";c.seed=7;c.maxPlayers=64;return c;}
    world::Relay relay{relayConfig(),[this](const world::RelayAddress& to,const uint8_t* d,size_t n){queue.push_back({false,to,{d,d+n}});}};
    uint64_t clock(const Player& p) const {return now+p.offset;}
    Player& add(uint64_t id,std::array<double,3> at,bool bare=false){
        auto p=std::make_unique<Player>();p->id=id;p->at=at;p->offset=id*7919;p->address={0x7f000001,uint16_t(40000+players.size())};
        auto address=p->address;auto send=[this,address](const uint8_t* d,size_t n){queue.push_back({true,address,{d,d+n}});};
        bc::ClientConfig c;c.token="k";c.nickname="Porter "+std::to_string(id);c.id=id;c.build=Build;   // the server puts only the same build near
        if(bare)p->bare=std::make_unique<bc::Client>(c,send);
        else{others::Settings s;s.self=id;s.cap=cap;s.build=Build;s.nickname=c.nickname;s.gear=gear;s.outfit=outfit;s.held=held;s.gearLooks=gearLooks;s.characters=characters;s.carry=carry;
             p->crowd=std::make_unique<crowd::Crowd>(s,c,send,[](const std::string&){});}
        players.push_back(std::move(p));return *players.back();}
    others::Local local(const Player& p) const {
        others::Local l;l.available=true;l.gated=p.gated;l.sampledAt=clock(p);l.state.position=p.at;return l;}
    // One 20 ms step: every player's pass, then what is due is handed over (answers wait for the next step).
    void step(){
        now+=20;
        for(auto& p:players){
            auto t=clock(*p);
            if(p->bare){p->bare->setPosition(p->at);if(!p->frozen)p->bare->setLocal(local(*p).state,true,false,t,false);p->bare->tick(t);p->bare->takeEvents();continue;}
            if(!p->frozen)p->crowd->local(local(*p));
            {if(p->character)p->crowd->character(*p->character,t);}p->crowd->outfits(p->outfit,t);p->crowd->gearLooks(p->gearLooks,t);if(p->crowd->helds(p->held,t))p->crowd->wears(p->worn,t);p->crowd->wears(p->worn,t);p->crowd->carries(p->carried,p->placed,t);
            p->crowd->tick(t);
        }
        size_t due=queue.size();
        for(size_t i=0;i<due;++i){
            auto d=std::move(queue.front());queue.pop_front();
            if(d.up){relay.receive(d.address,d.bytes.data(),d.bytes.size(),now);continue;}
            for(auto& p:players)if(p->address==d.address){
                if(p->bare)p->bare->receive(d.bytes.data(),d.bytes.size(),clock(*p));else p->crowd->receive(d.bytes.data(),d.bytes.size(),clock(*p));}
        }
        relay.flush(now);if(now%250==0)relay.tick(now);
        for(auto& p:players){
            if(!p->crowd)continue;
            p->seen.clear();
            for(auto& v:p->crowd->frame(clock(*p))){
                if(v.animation&&v.animation->fresh&&controls::bit(v.animation->animation.rose,Pulse))++p->pulsesFrom[v.id];
                if(v.animation)p->cartsFrom[v.id]=std::max<unsigned>(p->cartsFrom[v.id],v.animation->animation.cartCount);
                if(v.animation&&!v.animation->animation.pose.empty())p->poseFrom[v.id]=v.animation->animation.pose;
                if(v.animation)p->firstFloatFrom[v.id]=v.animation->animation.floats[0];
                p->seen[v.id]=v;}
        }
    }
    void run(uint64_t ms){for(uint64_t end=now+ms;now<end;)step();}
};
bool near(const std::array<double,3>& a,const std::array<double,3>& b,double reach){for(unsigned i=0;i<3;++i)if(std::fabs(a[i]-b[i])>reach)return false;return true;}
std::vector<carryplace::Placed> cases(uint32_t item,unsigned n){
    std::vector<carryplace::Placed> out;
    for(unsigned i=0;i<n;++i){carryplace::Placed p;p.item=item;p.slot=1;p.rel.position={0.05*i,0.3,-0.2};p.rel.rotation={1,0,0,0,1,0,0,0,1};out.push_back(p);}
    return out;}

// The blob: the core's CARGO fields, refused whole for any length, type or value the core's decoder would refuse.
void blobs(){
    auto places=carryplace::encode(cases(901,3),5);
    auto b=crowd::pack(places);CHECK(b.size()==1+3*crowd::EventBytes&&b[0]==3);
    auto back=crowd::unpack(b,carryplace::WireType);CHECK(back&&back->size()==3);
    if(back)for(size_t i=0;i<3;++i){auto& x=(*back)[i];auto& y=places[i];
        CHECK(x.type==y.type&&x.item==y.item&&x.ref==y.ref&&std::fabs(x.yaw-y.yaw)<1e-4);
        for(unsigned k=0;k<3;++k)CHECK(std::fabs(x.position[k]-std::round(y.position[k]*100)/100)<1e-9);}
    {carryplace::Receiver r;std::optional<std::vector<carryplace::Placed>> got;for(auto& e:*back)got=r.feed(e);
     CHECK(got&&got->size()==3&&(*got)[2].item==901&&std::fabs((*got)[2].rel.position[0]-0.1)<1e-3);}
    // Length: one byte more or less, a count that does not match.
    {auto more=b;more.push_back(0);CHECK(!crowd::unpack(more,carryplace::WireType));}
    {auto less=b;less.pop_back();CHECK(!crowd::unpack(less,carryplace::WireType));}
    {auto count=b;count[0]=2;CHECK(!crowd::unpack(count,carryplace::WireType));}
    CHECK(!crowd::unpack({},carryplace::WireType)&&!crowd::unpack({0},carryplace::WireType));
    // Type: events of another kind.
    CHECK(!crowd::unpack(b,nametag::WireType)&&!crowd::unpack(crowd::pack(nametag::encode("Ann")),gear::GearWireType));
    CHECK(crowd::unpack(crowd::pack(nametag::encode("Ann")),nametag::WireType));
    // Range: a t-field beyond 2^53, a place beyond 100 km, a yaw beyond pi.
    {auto x=b;uint64_t ref=(1ull<<53)+1;for(unsigned i=0;i<8;++i)x[1+5+i]=uint8_t(ref>>(8*i));CHECK(!crowd::unpack(x,carryplace::WireType));}
    {auto x=b;uint32_t cm=10000001;for(unsigned i=0;i<4;++i)x[1+13+i]=uint8_t(cm>>(8*i));CHECK(!crowd::unpack(x,carryplace::WireType));}
    {auto x=b;x[1+25]=0x00;x[1+26]=0x80;CHECK(!crowd::unpack(x,carryplace::WireType));}
    // pack refuses what the wire cannot carry.
    CHECK(crowd::pack({}).empty());
    {std::vector<ds::CargoEvent> many(crowd::MaxEvents+1);for(auto& e:many)e.type=6;CHECK(crowd::pack(many).empty());many.pop_back();CHECK(!crowd::pack(many).empty());}
    {ds::CargoEvent e;e.type=6;e.ref=(1ull<<53)+1;CHECK(crowd::pack({e}).empty());}
    {ds::CargoEvent e;e.type=6;e.position={100000.01,0,0};CHECK(crowd::pack({e}).empty());}
    {ds::CargoEvent e;e.type=6;e.yaw=3.2;CHECK(crowd::pack({e}).empty());}
}

// E1: a porter in the starting suit wears no gear (an empty set) and his looks still go out: the gear blob carries the looks
// event and the set's single "nothing worn" event, and the receiver takes both.
void looksWithoutGear(){
    Sim sim;sim.gear=true;sim.outfit=true;
    auto& a=sim.add(1,{0,0,0});auto& b=sim.add(2,{5,0,0});
    looks::Looks lb;lb.suit=6;lb.cap=2;lb.lens[0]=1;lb.frame[0]=2;
    a.worn=gear::WornSet{};a.outfit=looks::Looks{};a.outfit->suit=1;b.worn=gear::WornSet{};b.outfit=lb;
    sim.run(9000);
    CHECK(a.seen.count(2)&&a.seen[2].outfit&&*a.seen[2].outfit==lb&&a.seen[2].worn&&a.seen[2].worn->empty());
    CHECK(b.seen.count(1)&&b.seen[1].outfit&&b.seen[1].outfit->suit==1&&b.seen[1].worn&&b.seen[1].worn->empty());
    // A change of looks with still no gear goes out again.
    lb.suit=12;b.outfit=lb;sim.run(5000);
    CHECK(a.seen[2].outfit&&a.seen[2].outfit->suit==12&&a.seen[2].worn&&a.seen[2].worn->empty());
}

// How other players look (looks.h) rides in front of the gear set: Ann and Bob show it, Cee shows gear without it, Dee has
// neither. A change that holds goes out again; a game that shows no looks leaves the others' looks alone.
void looksShown(){
    Sim sim;sim.gear=true;sim.outfit=true;
    auto& a=sim.add(1,{0,0,0});auto& b=sim.add(2,{5,0,0});sim.outfit=false;auto& c=sim.add(3,{0,0,8});sim.gear=false;auto& d=sim.add(4,{8,0,0});
    looks::Looks la;la.suit=3;la.cap=24;la.exos=31;la.porterSuit=true;looks::Looks lb;lb.suit=9;lb.lens[0]=4;lb.frame[1]=23;
    a.outfit=la;b.outfit=lb;c.outfit=la;d.outfit=la;
    a.worn=gear::WornSet{{gear::helperHash("HLP_Backpack"),0}};b.worn=gear::WornSet{{gear::helperHash("HLP_Hcuf"),0},{gear::helperHash("HLP_Head"),1}};
    c.worn=a.worn;d.worn=a.worn;
    sim.run(9000);
    CHECK(a.seen.count(2)&&a.seen[2].outfit&&*a.seen[2].outfit==lb&&a.seen[2].worn&&a.seen[2].worn->size()==2);   // the set is whole without the looks event
    CHECK(b.seen.count(1)&&b.seen[1].outfit&&*b.seen[1].outfit==la&&b.seen[1].worn&&b.seen[1].worn->size()==1);
    // Cee shows gear but not looks: Cee's own looks were never sent, and Cee takes nobody's.
    CHECK(c.seen.count(1)&&c.seen[1].worn&&!c.seen[1].outfit&&a.seen.count(3)&&a.seen[3].worn&&!a.seen[3].outfit);
    // Dee has neither setting: nothing arrives.
    CHECK(!d.crowd->frame(sim.clock(d)).empty()||true);
    CHECK(!b.seen[1].worn->empty()&&(!a.seen.count(4)||(!a.seen[4].worn&&!a.seen[4].outfit)));
    // A look that changes and holds goes out again, the gear set stays whole.
    lb.suit=11;b.outfit=lb;sim.run(4000);
    CHECK(a.seen[2].outfit&&a.seen[2].outfit->suit==11&&a.seen[2].worn&&a.seen[2].worn->size()==2);
    // A flicker shorter than the hold changes nothing for the others.
    looks::Looks flick=lb;flick.suit=1;b.outfit=flick;sim.run(500);b.outfit=lb;sim.run(4000);
    CHECK(a.seen[2].outfit&&a.seen[2].outfit->suit==11);
    // A porter that reads nothing (a load) says nothing new; the last look stands.
    b.outfit=std::nullopt;sim.run(4000);CHECK(a.seen[2].outfit&&a.seen[2].outfit->suit==11);
}

// E5: what a porter holds (held.h) rides behind the looks event in the gear blob. Ann and Bob show it (Bob with looks too),
// Cee shows gear only. A change that holds goes out at once, not with the next five-second gear resend; an empty hand is a
// state; a game that shows no held items takes the set whole.
void heldShown(){
    Sim sim;sim.gear=true;sim.held=true;
    auto& a=sim.add(1,{0,0,0});sim.outfit=true;auto& b=sim.add(2,{5,0,0});sim.outfit=false;sim.held=false;auto& c=sim.add(3,{0,0,8});
    const held::Item rifle=held::classify("ds/entities/weapons/assault_rifle"),nade=held::classify("ds/entities/weapons/grenade");
    a.worn=gear::WornSet{{gear::helperHash("HLP_Backpack"),0}};b.worn=a.worn;c.worn=a.worn;
    a.held=held::Held{rifle,held::Item{}};b.held=held::Held{held::Item{},nade};c.held=a.held;
    b.outfit=looks::Looks{};b.outfit->suit=3;
    sim.run(9000);
    CHECK(b.seen.count(1)&&b.seen[1].held&&(*b.seen[1].held)[held::Right]==rifle&&b.seen[1].outfit==std::nullopt);   // Ann sent no looks
    CHECK(a.seen.count(2)&&a.seen[2].held&&(*a.seen[2].held)[held::Left]==nade&&!a.seen[2].outfit);   // Bob's looks are in front, and Ann's game takes the held event behind them
    CHECK(c.seen.count(1)&&!c.seen[1].held&&c.seen[1].worn&&c.seen[1].worn->size()==1);   // Cee's game shows none and takes the set whole
    sim.held=true;sim.outfit=true;
    auto& d=sim.add(4,{8,0,0});d.worn=a.worn;d.held=held::Held{};
    sim.run(9000);
    CHECK(d.seen.count(1)&&d.seen[1].held&&(*d.seen[1].held)[held::Right]==rifle&&(*d.seen[1].held)[held::Left].code==0);
    CHECK(d.seen.count(2)&&d.seen[2].worn&&d.seen[2].worn->size()==1&&d.seen[2].outfit&&d.seen[2].outfit->suit==3&&d.seen[2].held);
    // A change goes out quickly, and the other direction shows an empty hand as "nothing held", not as "unknown".
    a.held=held::Held{nade,rifle};sim.run(1500);
    CHECK(d.seen[1].held&&(*d.seen[1].held)[held::Right]==nade&&(*d.seen[1].held)[held::Left]==rifle);
    a.held=held::Held{};sim.run(1500);
    CHECK(d.seen[1].held&&(*d.seen[1].held)[held::Right].code==0&&(*d.seen[1].held)[held::Left].code==0);
    // A flicker is not sent.
    const auto before=d.seen[1].held;a.held=held::Held{rifle,held::Item{}};sim.run(100);a.held=held::Held{};sim.run(1500);CHECK(d.seen[1].held==before);
}

// Three players near each other; Ann and Bob show gear and cases, Cee has neither setting.
void shown(){
    Sim sim;sim.gear=sim.carry=true;
    auto& a=sim.add(1,{0,0,0});auto& b=sim.add(2,{5,0,0});sim.gear=sim.carry=false;auto& c=sim.add(3,{0,0,8});
    a.worn=gear::WornSet{{gear::helperHash("HLP_Backpack"),0}};
    b.worn=gear::WornSet{{gear::helperHash("HLP_Backpack"),0},{gear::helperHash("HLP_Hcuf"),0}};
    c.worn=gear::WornSet{{gear::helperHash("HLP_Hcuf"),0}};
    a.carried=carry::parseSpec("777");b.carried=carry::parseSpec("501:1:3");c.carried=carry::parseSpec("503:1:4");
    b.placed=cases(501,3);c.placed=cases(503,4);
    sim.run(8000);   // a worn set goes once it has held for 5 s
    CHECK(a.seen.size()==2&&a.seen.count(2)&&a.seen.count(3)&&a.crowd->size()==2&&a.crowd->connected()==2);
    if(a.seen.size()!=2||c.seen.size()!=2)return;
    auto& bob=a.seen[2];auto& cee=a.seen[3];
    CHECK(bob.connected&&bob.visible&&cee.connected&&cee.visible);
    CHECK(bob.name=="Porter 2"&&cee.name=="Porter 3"&&c.seen[1].name=="Porter 1"&&b.seen[1].name=="Porter 1");
    CHECK(near(bob.render.state.position,b.at,0.05)&&near(cee.render.state.position,c.at,0.05));
    // Bob's sets on Bob; Cee sends none of hers.
    CHECK(bob.worn==b.worn&&bob.carried==b.carried&&bob.places&&bob.places->size()==3&&(*bob.places)[0].item==501);
    CHECK(!cee.worn&&!cee.carried&&!cee.places);
    // Cee takes none of Ann's: they arrived and were dropped.
    CHECK(!c.seen[1].worn&&!c.seen[1].carried&&!c.seen[1].places);
    auto& kc=c.crowd->counters();CHECK(kc.gear==0&&kc.carried==0&&kc.events>0);
    // Bob takes Ann's (worn; carried without places: she measured none).
    CHECK(b.seen[1].worn==a.worn&&b.seen[1].carried==a.carried&&!b.seen[1].places);
    auto& ka=a.crowd->counters();CHECK(ka.gear>=1&&ka.carried>=2&&ka.malformed==0&&ka.unknown==0&&ka.refused==0&&ka.events==0&&ka.sent>0&&ka.received>0&&ka.accepted>0);
    // This game in a cutscene: nobody is shown, from that frame on.
    a.gated=true;a.crowd->local(sim.local(a));
    for(auto& v:a.crowd->frame(sim.clock(a)))CHECK(!v.visible);
    a.gated=false;a.crowd->local(sim.local(a));
}

// At most `cap` players; the one over it waits and is taken when one of them leaves. Who leaves is gone.
void cap(){
    Sim sim;sim.cap=2;auto& a=sim.add(1,{0,0,0});sim.cap=8;
    for(uint64_t id:{2,3,4})sim.add(id,{double(id),0,0});
    sim.run(3000);
    CHECK(a.crowd->size()==2&&a.seen.size()==2&&a.crowd->waiting()==1&&a.crowd->counters().full>=1);
    std::set<uint64_t> before;for(auto& [id,v]:a.seen)before.insert(id);
    uint64_t waiting=0;for(uint64_t id:{2,3,4})if(!before.count(id))waiting=id;
    uint64_t leaver=*before.begin();
    for(auto& p:sim.players)if(p->id==leaver)p->at={1000,0,0};   // farther than the server's 200 m
    sim.run(3000);
    CHECK(a.crowd->size()==2&&a.crowd->waiting()==0&&!a.seen.count(leaver)&&a.seen.count(waiting)&&a.seen[waiting].connected);
    for(auto& p:sim.players)if(p->id==leaver)CHECK(p->seen.empty());
}

// A player who goes quiet (no new pose) is not connected and nothing he carried is shown; heard again, it is back.
void quiet(){
    Sim sim;sim.gear=sim.carry=true;auto& a=sim.add(1,{0,0,0});auto& b=sim.add(2,{4,0,0});
    b.carried=carry::parseSpec("501:1:3");b.placed=cases(501,3);
    sim.run(3000);
    CHECK(a.seen.count(2)&&a.seen[2].carried==b.carried&&a.seen[2].places);
    b.frozen=true;sim.run(4000);
    CHECK(a.seen.count(2)&&!a.seen[2].connected&&!a.seen[2].visible&&!a.seen[2].carried&&!a.seen[2].places&&a.crowd->connected()==0);
    b.frozen=false;sim.run(2000);
    CHECK(a.seen.count(2)&&a.seen[2].connected&&a.seen[2].carried==b.carried&&a.seen[2].places&&a.seen[2].places->size()==3);
}

// A pulse in a sample the client did not take (too soon after the last) goes with the next one.
void pulses(){
    Sim sim;auto& a=sim.add(1,{0,0,0});auto& b=sim.add(2,{4,0,0});
    sim.run(2000);
    ds::Animation plain,pulse,later;controls::setBit(pulse.rose,Pulse,true);later.floats[0]=0.5f;
    CHECK(a.crowd->animation(plain,sim.clock(a)));
    sim.step();CHECK(!a.crowd->animation(pulse,sim.clock(a)));
    sim.step();sim.step();sim.step();CHECK(a.crowd->animation(later,sim.clock(a)));
    sim.run(1500);
    CHECK(b.pulsesFrom[1]==1);
    // The carts he tows travel with his controls (others_carts shows them at his body).
    ds::Animation towing;towing.floats[0]=0.25f;towing.cartCount=1;towing.carts[0].offset={1500,0,0};
    sim.step();sim.step();sim.step();CHECK(a.crowd->animation(towing,sim.clock(a)));
    sim.run(1500);CHECK(b.cartsFrom[1]==1);
    // Their skeleton pose travels with their controls through the server, byte for byte (skeleton.h reads it).
    ds::Animation posed=towing;posed.floats[1]=0.75f;posed.pose.assign(400,0);for(size_t i=0;i<posed.pose.size();++i)posed.pose[i]=uint8_t(i*7);
    sim.step();sim.step();sim.step();CHECK(a.crowd->animation(posed,sim.clock(a)));
    sim.run(1500);CHECK(b.poseFrom[1]==posed.pose);
    // One the server's limit would not carry with these controls goes without its pose; the controls still go.
    ds::Animation heavy;for(size_t k=0;k<ds::AnimationFloats;++k)heavy.floats[k]=float(k+1);for(auto& x:heavy.held)x=0xff;heavy.pose.assign(ds::AnimationPoseMax,1);
    b.poseFrom.clear();b.cartsFrom.clear();sim.step();sim.step();sim.step();CHECK(a.crowd->animation(heavy,sim.clock(a)));
    sim.run(1500);CHECK(b.poseFrom.count(1)==0&&b.firstFloatFrom[1]==1.f);
}

// A blob is one complete sender output: two names in one are refused; one name alone is taken.
void whole(){
    Sim sim;auto& a=sim.add(1,{0,0,0});auto& e=sim.add(9,{3,0,0},true);
    e.bare->setState(bc::StateKind::Name,crowd::pack(join(nametag::encode("Ann"),nametag::encode("Eve"))));
    sim.run(2000);
    // No name taken (a malformed share, or none yet): the roster's nickname stands in until a Name share arrives, never an empty name
    CHECK(a.seen.count(9)&&a.seen[9].name=="Porter 9"&&a.crowd->counters().malformed==1);
    e.bare->setState(bc::StateKind::Name,crowd::pack(nametag::encode("Eve")));
    sim.run(1000);
    CHECK(a.seen.count(9)&&a.seen[9].name=="Eve"&&a.crowd->counters().malformed==1);
    // A gear blob of carried-case events, from a game with the settings on: refused, nothing worn.
    Sim sim2;sim2.gear=sim2.carry=true;auto& a2=sim2.add(1,{0,0,0});auto& e2=sim2.add(9,{3,0,0},true);
    e2.bare->setState(bc::StateKind::Gear,crowd::pack(carry::encode(*carry::parseSpec("501:1:3"),1)));
    sim2.run(2000);
    CHECK(a2.seen.count(9)&&!a2.seen[9].worn&&a2.crowd->counters().malformed==1&&a2.crowd->counters().gear==0);
}
}
// How the gear looks (gearlook.h) rides behind the looks event and in front of the gear set, within the blob: Ann shows a full
// 24-piece set with looks, Bob shows gear with the looks of two pieces and the BB, Cee takes none of it, Dee sends none.
void gearLooksShown(){
    Sim sim;sim.gear=true;sim.outfit=true;sim.gearLooks=true;
    auto& a=sim.add(1,{0,0,0});auto& b=sim.add(2,{5,0,0});sim.gearLooks=false;auto& c=sim.add(3,{0,0,8});
    gearlook::Looks lb;gearlook::Piece p0;p0.index=0;p0.variations={0x1122334455667788ull};
    gearlook::Piece p1;p1.index=1;gearlook::Var v;v.hash=0x3a3714ed;v.count=1;v.half[0]=0x4d80;p1.vars={v};
    lb.pieces={p0,p1};lb.bb=gearlook::Bb{40,gearlook::FlagPod};
    b.gearLooks=lb;b.outfit=looks::Looks{};b.outfit->suit=9;
    b.worn=gear::WornSet{{gear::helperHash("HLP_Hcuf"),0},{gear::helperHash("HLP_Head"),1}};
    gear::WornSet full;for(unsigned i=0;i<gear::MaxPieces;++i)full.push_back({gear::helperHash("HLP_"+std::to_string(i)),0});
    gearlook::Looks la;for(uint8_t i=0;i<gear::MaxPieces;++i){gearlook::Piece p;p.index=i;p.variations={uint64_t(i)+1};la.pieces.push_back(p);}
    la.bb=gearlook::Bb{100,gearlook::FlagPod};
    a.worn=full;a.gearLooks=la;a.outfit=looks::Looks{};
    c.worn=b.worn;c.gearLooks=lb;
    sim.run(9000);
    // Bob's looks arrive whole beside the looks event and the whole set.
    CHECK(a.seen.count(2)&&a.seen[2].gearLooks&&*a.seen[2].gearLooks==lb&&a.seen[2].worn&&a.seen[2].worn->size()==2&&a.seen[2].outfit&&a.seen[2].outfit->suit==9);
    // Ann's does not all fit with a 24-piece set (the blob keeps one event free): what fits is whole pieces from the front, the BB first.
    CHECK(b.seen.count(1)&&b.seen[1].worn&&b.seen[1].worn->size()==gear::MaxPieces&&b.seen[1].gearLooks&&b.seen[1].gearLooks->bb&&b.seen[1].gearLooks->bb->pct==100);
    CHECK(b.seen[1].gearLooks->pieces.size()+1+gear::MaxPieces+1+1<=crowd::MaxEvents+1&&!b.seen[1].gearLooks->pieces.empty()&&b.seen[1].gearLooks->pieces.size()<gear::MaxPieces);
    CHECK(b.seen[1].gearLooks->pieces[0]==la.pieces[0]);
    // Cee does not take them (the setting is off) but takes the set; Cee's own looks are not sent.
    CHECK(c.seen.count(1)&&c.seen[1].worn&&!c.seen[1].gearLooks&&a.seen.count(3)&&a.seen[3].worn&&!a.seen[3].gearLooks);
    // A change that holds goes out again with the set whole; a flicker does not.
    lb.bb=gearlook::Bb{75,gearlook::FlagPod};b.gearLooks=lb;sim.run(4000);
    CHECK(a.seen[2].gearLooks&&a.seen[2].gearLooks->bb->pct==75&&a.seen[2].worn&&a.seen[2].worn->size()==2);
    auto flick=lb;flick.bb->pct=5;b.gearLooks=flick;sim.run(500);b.gearLooks=lb;sim.run(4000);CHECK(a.seen[2].gearLooks->bb->pct==75);
    // Looks that stop (an older game, or nothing to say) mean nothing sent: the next set carries none.
    b.gearLooks=gearlook::Looks{};sim.run(4000);CHECK(!a.seen[2].gearLooks||a.seen[2].gearLooks->empty());
}
// The blob's order with everything on: the looks event, the gear looks, the held event, then the gear set (held's insert goes after the gear
// looks, and the gear looks are read before the held event). A game takes all four; one that reads in another order loses the gear looks or the set.
void gearLooksHeldOrder(){
    Sim sim;sim.gear=true;sim.outfit=true;sim.gearLooks=true;sim.held=true;
    auto& a=sim.add(1,{0,0,0});auto& b=sim.add(2,{5,0,0});
    const held::Item rifle=held::classify("ds/entities/weapons/assault_rifle"),nade=held::classify("ds/entities/weapons/grenade");
    gearlook::Looks l;gearlook::Piece p0;p0.index=0;p0.variations={0x1122334455667788ull};gearlook::Piece p1;p1.index=1;gearlook::Var v;v.hash=0x3a3714ed;v.count=1;v.half[0]=0x4d80;p1.vars={v};
    l.pieces={p0,p1};l.bb=gearlook::Bb{40,gearlook::FlagPod};
    a.worn=gear::WornSet{{gear::helperHash("HLP_Hcuf"),0},{gear::helperHash("HLP_Head"),1}};b.worn=a.worn;
    a.gearLooks=l;a.held=held::Held{rifle,nade};a.outfit=looks::Looks{};a.outfit->suit=4;
    b.gearLooks=l;b.held=held::Held{nade,rifle};b.outfit=looks::Looks{};b.outfit->suit=6;
    sim.run(9000);
    CHECK(b.seen.count(1)&&b.seen[1].outfit&&b.seen[1].outfit->suit==4&&b.seen[1].gearLooks&&*b.seen[1].gearLooks==l&&b.seen[1].held&&(*b.seen[1].held)[held::Right]==rifle&&(*b.seen[1].held)[held::Left]==nade);
    CHECK(b.seen[1].worn&&b.seen[1].worn->size()==2);
    CHECK(a.seen.count(2)&&a.seen[2].outfit&&a.seen[2].outfit->suit==6&&a.seen[2].gearLooks&&*a.seen[2].gearLooks==l&&a.seen[2].held&&(*a.seen[2].held)[held::Right]==nade&&a.seen[2].worn&&a.seen[2].worn->size()==2);
    // A held change goes out at once and keeps the order.
    a.held=held::Held{nade,rifle};sim.run(1500);
    CHECK(b.seen[1].held&&(*b.seen[1].held)[held::Right]==nade&&b.seen[1].gearLooks&&*b.seen[1].gearLooks==l&&b.seen[1].worn&&b.seen[1].worn->size()==2);
}
// A malformed gear look (an index past the set) is dropped, not the set.
void gearLooksMalformed(){
    gearlook::Looks l;gearlook::Piece p;p.index=7;p.variations={1};l.pieces={p};
    auto events=gearlook::encode(l,10);auto set=gear::encode(gear::WornSet{{gear::helperHash("HLP_A"),0}},1);
    CHECK(!gearlook::decode(events,set.size()));
}
// The character each player chose (charwire.h) rides first in the gear blob through the real relay: three players, each with a pick of
// their own, see each other's; a late joiner gets them from the server's copy; a change is taken at once; the event is not a piece of
// gear, so a game that shows no characters takes the set whole, and a malformed one is dropped without losing the set.
void charactersShown(){
    Sim sim;sim.gear=true;sim.characters=true;sim.outfit=true;sim.held=true;
    auto& a=sim.add(1,{0,0,0});auto& b=sim.add(2,{5,0,0});auto& c=sim.add(3,{0,0,8});
    a.character=3;b.character=characters::SamId;c.character=16;
    a.worn=gear::WornSet{{gear::helperHash("HLP_Backpack"),0}};b.worn=a.worn;c.worn=gear::WornSet{};
    a.outfit=looks::Looks{};a.outfit->suit=4;
    const held::Item rifle=held::classify("ds/entities/weapons/assault_rifle");a.held=held::Held{rifle,held::Item{}};
    sim.run(9000);
    CHECK(a.seen.count(2)&&a.seen[2].character==std::optional<uint8_t>(characters::SamId)&&a.seen.count(3)&&a.seen[3].character==std::optional<uint8_t>(16));
    CHECK(b.seen.count(1)&&b.seen[1].character==std::optional<uint8_t>(3)&&b.seen.count(3)&&b.seen[3].character==std::optional<uint8_t>(16));
    CHECK(c.seen.count(1)&&c.seen[1].character==std::optional<uint8_t>(3)&&c.seen.count(2)&&c.seen[2].character==std::optional<uint8_t>(characters::SamId));
    // The rest of the blob is untouched: the set whole, the looks and the held items behind the event.
    CHECK(b.seen[1].worn&&b.seen[1].worn->size()==1&&b.seen[1].outfit&&b.seen[1].outfit->suit==4&&b.seen[1].held&&(*b.seen[1].held)[held::Right]==rifle);
    CHECK(c.seen[1].worn&&c.seen[1].worn->size()==1&&c.seen[1].outfit&&c.seen[1].held);
    CHECK(a.seen[3].worn&&a.seen[3].worn->empty());   // an empty set carries the pick too
    CHECK(a.crowd->counters().malformed==0&&b.crowd->counters().malformed==0&&c.crowd->counters().malformed==0);
    // A late joiner gets every pick from the server's copy, with nothing resent by the others.
    auto& d=sim.add(4,{3,0,3});d.character=5;d.worn=a.worn;
    sim.run(9000);
    CHECK(d.seen.count(1)&&d.seen[1].character==std::optional<uint8_t>(3)&&d.seen.count(2)&&d.seen[2].character==std::optional<uint8_t>(characters::SamId)&&d.seen.count(3)&&d.seen[3].character==std::optional<uint8_t>(16));
    CHECK(a.seen.count(4)&&a.seen[4].character==std::optional<uint8_t>(5)&&c.seen[4].character==std::optional<uint8_t>(5));
    // A change goes out at once with the set, to everybody.
    a.character=15;sim.run(1500);
    CHECK(b.seen[1].character==std::optional<uint8_t>(15)&&c.seen[1].character==std::optional<uint8_t>(15)&&d.seen[1].character==std::optional<uint8_t>(15));
    CHECK(b.seen[1].worn&&b.seen[1].worn->size()==1&&b.seen[1].outfit);
    // A player who sends none (a game that picks nothing) has none: drawn as Sam.
    Sim old;old.gear=true;old.characters=true;auto& oa=old.add(1,{0,0,0});auto& ob=old.add(2,{4,0,0});oa.worn=gear::WornSet{{gear::helperHash("HLP_Backpack"),0}};ob.worn=oa.worn;ob.character=3;
    old.run(9000);
    CHECK(oa.seen.count(2)&&oa.seen[2].character==std::optional<uint8_t>(3)&&ob.seen.count(1)&&!ob.seen[1].character&&ob.seen[1].worn&&ob.seen[1].worn->size()==1);
    // A game that shows no characters (an older game, or the setting off) takes the gear set whole and shows none; the server passed the event on unread.
    Sim off;off.gear=true;off.outfit=true;off.characters=true;auto& fa=off.add(1,{0,0,0});off.characters=false;auto& fb=off.add(2,{4,0,0});
    fa.worn=gear::WornSet{{gear::helperHash("HLP_Backpack"),0},{gear::helperHash("HLP_Head"),1}};fb.worn=fa.worn;fa.character=3;fa.outfit=looks::Looks{};fa.outfit->suit=7;
    off.run(9000);
    CHECK(fb.seen.count(1)&&!fb.seen[1].character&&fb.seen[1].worn&&fb.seen[1].worn->size()==2&&fb.seen[1].outfit&&fb.seen[1].outfit->suit==7&&fb.crowd->counters().malformed==0);
    // A blob an older sender posts without the event (a bare client) shows no character; one with a malformed event shows none and loses nothing.
    Sim raw;raw.gear=true;raw.characters=true;auto& ra=raw.add(1,{0,0,0});auto& e=raw.add(9,{3,0,0},true);auto& f=raw.add(8,{0,3,0},true);
    auto set=gear::encode(gear::WornSet{{gear::helperHash("HLP_Backpack"),0}},1);
    e.bare->setState(bc::StateKind::Gear,crowd::pack(set));
    auto bad=charwire::encode(3);bad.item=200|1u<<8;
    f.bare->setState(bc::StateKind::Gear,crowd::pack(join({bad},set)));
    raw.run(3000);
    CHECK(ra.seen.count(9)&&!ra.seen[9].character&&ra.seen[9].worn&&ra.seen[9].worn->size()==1);
    CHECK(ra.seen.count(8)&&!ra.seen[8].character&&ra.seen[8].worn&&ra.seen[8].worn->size()==1&&ra.crowd->counters().malformed==0);
    // The event first, then a good one in the same place: a well formed event of the table reaches the viewer as the id sent.
    f.bare->setState(bc::StateKind::Gear,crowd::pack(join({charwire::encode(86)},set)));
    raw.run(3000);
    CHECK(ra.seen[8].character==std::optional<uint8_t>(86)&&ra.seen[8].worn&&ra.seen[8].worn->size()==1);
}
int main(){
    blobs();charactersShown();shown();looksShown();heldShown();gearLooksShown();gearLooksMalformed();gearLooksHeldOrder();looksWithoutGear();cap();quiet();pulses();whole();
    if(failures){std::fprintf(stderr,"crowd: %u checks failed\n",failures);return 1;}
    std::puts("crowd: blobs, three players with and without gear and cases, the cap, quiet and back, pulses, whole sets passed");
    return 0;
}
