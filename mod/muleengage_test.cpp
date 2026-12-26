// MULE engagement (muleengage.h): the state read from fields, the notice struct byte by byte, the sight rule step by step,
// the terrain line-of-sight hook, the keep-alive schedule, the hand-over decision, and the calls' guards on fake memory.
#include "muleengage.h"
#include "image.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include "../common/test_support.h"
using namespace mod::muleengage;
namespace {
constexpr uint64_t Image=0x140000000ULL,Heap=0x20000000ULL;
constexpr double Pi=3.14159265358979323846;
void states(){
    Fields f;CHECK(stateOf(f)==State::Calm);
    f.phase=0;f.combat=0;f.combatId=0;f.postureAlert=0;f.life=1;CHECK(stateOf(f)==State::Calm);
    f.phase=1;CHECK(stateOf(f)==State::Calm);   // returning
    for(int p:{2,3,4}){f.phase=p;CHECK(stateOf(f)==State::Suspicious);}
    f.phase=5;CHECK(stateOf(f)==State::Fighting);
    f=Fields{};f.phase=0;f.combat=1;CHECK(stateOf(f)==State::Fighting);
    f=Fields{};f.phase=0;f.combatId=3;CHECK(stateOf(f)==State::Fighting);
    f=Fields{};f.phase=0;f.combatId=-1;CHECK(stateOf(f)==State::Fighting);
    f=Fields{};f.postureAlert=1;CHECK(stateOf(f)==State::Suspicious);
    f=Fields{};f.phase=2;f.combat=1;CHECK(stateOf(f)==State::Fighting);   // fighting wins over suspicion
    f=Fields{};f.combat=NAN;f.combatId=INFINITY;CHECK(stateOf(f)==State::Calm);
    for(int life:{3,4,5}){f=Fields{};f.phase=5;f.combat=1;f.life=life;CHECK(stateOf(f)==State::Calm);}   // dead, down, removed
    for(int life:{1,2}){f=Fields{};f.phase=5;f.life=life;CHECK(stateOf(f)==State::Fighting);}
    CHECK(std::string(name(State::Calm))=="calm"&&std::string(name(State::Suspicious))=="suspicious"&&std::string(name(State::Fighting))=="fighting");
    CHECK(fromByte(0)==State::Calm&&fromByte(1)==State::Suspicious&&fromByte(2)==State::Fighting&&!fromByte(3)&&!fromByte(255));
}
template<class T> T at(const Notice& n,size_t o){T v;std::memcpy(&v,n.data()+o,sizeof v);return v;}
void notices(){
    const Vec3 p{1234.5,-678.25,90.125};
    for(Kind k:{PlayerVisual,InCombat}){
        const Notice n=buildNotice(k,p,Image);
        // The whole struct, field by field; every byte not named is 0.
        Notice want{};
        auto put=[&](size_t o,const void* v,size_t len){std::memcpy(want.data()+o,v,len);};
        const uint64_t vt=Image+0x3daa808,uid=~uint64_t(0);const uint32_t kind=k,key=0xffffffffu,target=k==PlayerVisual?0u:0x1fffffu;
        const float ratio=k==PlayerVisual?-1.0f:0.0f,one=1.0f;const uint8_t active=1;
        put(0x00,&vt,8);put(0x10,&uid,8);put(0x18,&kind,4);put(0x1c,&key,4);put(0x20,p.data(),24);put(0x44,&ratio,4);put(0x64,&one,4);put(0x68,&target,4);put(0x78,&active,1);
        CHECK(n==want);
        CHECK(at<uint8_t>(n,0x18)==k&&at<uint64_t>(n,0)==Image+0x3daa808&&at<double>(n,0x28)==-678.25&&n[0x78]==1&&at<float>(n,0x40)==0.0f);
    }
    CHECK(buildNotice(PlayerVisual,p,Image)!=buildNotice(InCombat,p,Image));
    CHECK(buildNotice(InCombat,p,Image)[0x68]==0xff&&buildNotice(InCombat,p,Image)[0x6a]==0x1f&&buildNotice(PlayerVisual,p,Image)[0x68]==0);
    CHECK(buildNotice(InCombat,p,Image+0x1000)!=buildNotice(InCombat,p,Image));   // the vtable is image-relative
}
// The member stands at the origin facing +x (heading 0); the porter at distance d, angle a degrees off its facing.
Input scene(double d,double angleDeg=0,PorterState ps={}){
    Input in;in.member={0,0,0};in.heading=0;const double a=angleDeg*Pi/180;in.porter={d*std::cos(a),d*std::sin(a),0};in.porterState=ps;return in;}
// Steps every stepMs for up to maxMs; the time of the first Noticed (or 0 when none) and how many.
struct Run {uint64_t at=0;int noticed=0,lost=0;double last=0;};
Run run(Sight& s,const Input& in,uint64_t maxMs,uint64_t stepMs=250,uint64_t from=0){
    Run r;for(uint64_t t=from;t<=from+maxMs;t+=stepMs){const Event e=s.step(in,t);
        if(e==Event::Noticed){if(!r.noticed)r.at=t-from;++r.noticed;}if(e==Event::Lost)++r.lost;r.last=s.suspicion();}
    return r;}
PorterState crouch(){PorterState p;p.crouching=true;return p;}
PorterState walk(){PorterState p;p.moving=true;return p;}
PorterState sprint(){PorterState p;p.moving=true;p.fast=true;return p;}
void sight(){
    // Standing, in front: instant at 4 m or less, about a second at 15 m, longer farther, none beyond 35 m.
    {Sight s;auto r=run(s,scene(3),0);CHECK(r.noticed==1&&r.at==0);}
    {Sight s;auto r=run(s,scene(4),0);CHECK(r.noticed==1&&r.at==0);}
    {Sight s;auto r=run(s,scene(4.5),500);CHECK(r.noticed==1&&r.at==500);}   // 15/4.5 = 3.3 per second: 0.3 s
    {Sight s;auto r=run(s,scene(10),2000);CHECK(r.noticed==1&&r.at==750);}   // 1.5 per second: 0.667 s, the step at 750 ms
    {Sight s;auto r=run(s,scene(15),2000);CHECK(r.noticed==1&&r.at==1000);}
    {Sight s;auto r=run(s,scene(25),4000);CHECK(r.noticed==1&&r.at==2000);}  // 0.5 per second
    {Sight s;auto r=run(s,scene(34),4000);CHECK(r.noticed==0&&r.last>0&&r.last<0.21);}
    {Sight s;auto r=run(s,scene(35.5),20000);CHECK(r.noticed==0&&r.last==0);}
    // The rate grows toward the member: a nearer Sam is noticed sooner.
    {Sight a,b;CHECK(run(a,scene(12),3000).at>run(b,scene(6),3000).at);}
    // The cone: 60 degrees either side; outside it nothing is seen at 10 m.
    {Sight s;CHECK(run(s,scene(10,59),2000).noticed==1);}
    {Sight s;CHECK(run(s,scene(10,-59),2000).noticed==1);}
    {Sight s;auto r=run(s,scene(10,61),20000);CHECK(r.noticed==0&&r.last==0);}
    {Sight s;auto r=run(s,scene(10,-120),20000);CHECK(r.noticed==0);}
    {Sight s;auto r=run(s,scene(10,180),20000);CHECK(r.noticed==0);}
    // The heading counts: the same porter 10 m east is behind a member facing west.
    {Input in=scene(10);in.heading=Pi;Sight s;CHECK(run(s,in,20000).noticed==0);in.heading=-2*Pi+0.1;Sight t;CHECK(run(t,in,2000).noticed==1);}
    // Hearing, behind the member: 6 m walking or running, 2 m crouching, 1 m standing still, 12 m in a vehicle.
    {Sight s;auto r=run(s,scene(5,180,walk()),2000);CHECK(r.noticed==1&&r.at==1000);}
    {Sight s;CHECK(run(s,scene(5.9,150,sprint()),2000).noticed==1);}
    {Sight s;CHECK(run(s,scene(6.5,180,walk()),20000).noticed==0);}
    {PorterState p=crouch();p.moving=true;Sight s;CHECK(run(s,scene(1.9,180,p),2000).noticed==1);Sight t;CHECK(run(t,scene(2.5,180,p),20000).noticed==0);}
    {Sight s;CHECK(run(s,scene(3,180,PorterState{}),20000).noticed==0);Sight t;CHECK(run(t,scene(0.9,180,PorterState{}),2000).noticed==1);}
    {PorterState p;p.inVehicle=true;Sight s;CHECK(run(s,scene(11,180,p),2000).noticed==1);Sight t;CHECK(run(t,scene(13,180,p),20000).noticed==0);}
    // Crouching halves the sight ranges: 7.5 m full, 17.5 m none, 2 m instant.
    {Sight s;CHECK(run(s,scene(2,0,crouch()),0).noticed==1);Sight t;CHECK(run(t,scene(3,0,crouch()),0).noticed==0);}
    {Sight s;auto r=run(s,scene(7.5,0,crouch()),2000);CHECK(r.noticed==1&&r.at==1000);}
    {Sight s;auto r=run(s,scene(10,0,crouch()),4000);CHECK(r.noticed==1&&r.at>1000);}   // 0.75 per second
    {Sight s;CHECK(run(s,scene(18,0,crouch()),20000).noticed==0);Sight t;CHECK(run(t,scene(18,0,PorterState{}),4000).noticed==1);}
    // A Sam that is down is neither seen nor heard.
    {PorterState p=walk();p.down=true;Sight s;CHECK(run(s,scene(1,0,p),20000).noticed==0);}
    // Terrain between: no sight (hearing stays).
    {Input in=scene(10);in.lineOfSight=false;Sight s;CHECK(run(s,in,20000).noticed==0);
     in.porterState=walk();in.lineOfSight=false;in.porter={5,0,0};Sight t;CHECK(run(t,in,2000).noticed==1);
     in=scene(10);in.lineOfSight=true;Sight u;CHECK(run(u,in,2000).noticed==1);in.lineOfSight=std::nullopt;Sight v;CHECK(run(v,in,2000).noticed==1);}
    // Noticed once. The suspicion stays at 1 while he is sensed, and fades over four seconds when not (never noticed).
    {Sight s;auto r=run(s,scene(3),5000);CHECK(r.noticed==1&&s.noticed()&&s.suspicion()==1.0);}
    {Sight s;Input in=scene(25);uint64_t t=0;for(;t<=1000;t+=250)s.step(in,t);CHECK(std::fabs(s.suspicion()-0.25*2)<1e-9);   // t=250..1000: 4 x 0.125
     Input far=scene(40);s.step(far,t);   // the step after the last: dt 250 of fade
     CHECK(std::fabs(s.suspicion()-(0.5-250.0/4000))<1e-9);
     for(t+=250;t<=1000+250+4000;t+=250){s.step(far,t);}CHECK(s.suspicion()==0&&!s.noticed());}
    {Sight s;Input in=scene(25);for(uint64_t t=0;t<=1000;t+=250)s.step(in,t);Input far=scene(40);const double before=s.suspicion();
     s.step(far,1250);s.step(far,2250);CHECK(std::fabs(s.suspicion()-(before-1250.0/4000))<1e-9);}   // 1000 ms more
    // A long gap in the steps counts for at most MaxStepMs.
    {Sight s;s.step(scene(34),0);s.step(scene(34),60000);CHECK(s.suspicion()<0.2&&!s.noticed());}
    // A hit by this porter: noticed at once, from anywhere, even when sight is off.
    {Sight s;Input in=scene(90,180);in.hit=true;CHECK(s.step(in,0)==Event::Noticed&&s.noticed()&&s.suspicion()==1.0);in.hit=true;CHECK(s.step(in,100)==Event::None);}
    {Options o;o.sees=false;Sight s(o);CHECK(run(s,scene(2),20000).noticed==0);Input in=scene(2);in.hit=true;CHECK(s.step(in,30000)==Event::Noticed);}
    // aware=alert: noticed at the first step, once.
    {Options o;o.alert=true;Sight s(o);CHECK(s.step(scene(80,180),0)==Event::Noticed&&s.step(scene(80,180),250)==Event::None);}
    // notice() from outside (a hand-over, a threat claim) and calm().
    {Sight s;CHECK(s.notice(0)==Event::Noticed&&s.noticed()&&s.notice(5)==Event::None);s.calm();CHECK(!s.noticed()&&s.suspicion()==0);}
    // Lost: noticed, then neither seen nor heard beyond 60 m for 20 s. Within 60 m, or sensed, never lost.
    {Sight s;s.notice(0);Input in=scene(70,180);uint64_t t=0;Event e=Event::None;for(;t<19750;t+=250)e=s.step(in,t);CHECK(e==Event::None&&s.noticed());
     e=s.step(in,20000);CHECK(e==Event::Lost&&!s.noticed()&&s.suspicion()==0);
     CHECK(s.step(in,20250)==Event::None);   // once
     CHECK(s.step(scene(3),20500)==Event::Noticed);}   // seen again: noticed again
    {Sight s;s.notice(0);Input in=scene(50,180);for(uint64_t t=0;t<=60000;t+=250)CHECK(s.step(in,t)!=Event::Lost);CHECK(s.noticed());}
    {Sight s;s.notice(0);Input far=scene(70,180);uint64_t t=0;for(;t<15000;t+=250)s.step(far,t);   // 15 s unseen far away
     s.step(scene(50,180),t);t+=250;for(;t<30000;t+=250)CHECK(s.step(far,t)!=Event::Lost);   // within 60 m once: the clock starts again
     CHECK(s.noticed());}
    {Sight s;s.notice(0);Input in=scene(70,0);in.porterState=walk();in.porter={70,0,0};   // 70 m in front but out of range: not sensed
     for(uint64_t t=0;t<19750;t+=250){s.step(in,t);}CHECK(s.step(in,20000)==Event::Lost);}
    {Sight s;s.notice(0);Input hear=scene(5,180,walk());   // heard: never lost
     for(uint64_t t=0;t<60000;t+=250)CHECK(s.step(hear,t)!=Event::Lost);}
}
void terrain(){
    auto flat=[](double,double,double)->std::optional<double>{return 0.0;};
    CHECK(terrainBlocks(flat,{0,0,0},{30,0,0})==std::optional<bool>(false));
    auto ridge=[](double x,double,double)->std::optional<double>{return std::fabs(x-15)<4?10.0:0.0;};
    CHECK(terrainBlocks(ridge,{0,0,0},{30,0,0})==std::optional<bool>(true));
    CHECK(terrainBlocks(ridge,{0,0,0},{12,0,0})==std::optional<bool>(false));   // the ridge is behind the porter
    auto slope=[](double x,double,double)->std::optional<double>{return x*0.1;};   // a hill up to him: its ground below his eyes line
    CHECK(terrainBlocks(slope,{0,0,0},{30,0,3})==std::optional<bool>(false));
    CHECK(terrainBlocks(slope,{0,0,0},{30,0,0.5})==std::optional<bool>(true));
    auto none=[](double,double,double)->std::optional<double>{return std::nullopt;};
    CHECK(terrainBlocks(none,{0,0,0},{30,0,0})==std::nullopt);
    CHECK(terrainBlocks(nullptr,{0,0,0},{30,0,0})==std::nullopt);
    CHECK(terrainBlocks(flat,{0,0,0},{NAN,0,0})==std::nullopt);
    int calls=0;auto count=[&](double,double,double)->std::optional<double>{++calls;return 0.0;};terrainBlocks(count,{0,0,0},{40,0,0});CHECK(calls==9);   // every 4 m, the ends not sampled
    calls=0;terrainBlocks(count,{0,0,0},{3,0,0});CHECK(calls==0);   // nothing between
    // The ground is read at the line's height (the hint): a high point above the eyes blocks only when the ground is above the line.
    double hinted=0;auto hint=[&](double,double,double z)->std::optional<double>{hinted=z;return 0.0;};terrainBlocks(hint,{0,0,10},{20,0,10});CHECK(std::fabs(hinted-11.6)<1e-9);
}
void keeper(){
    Keeper k;
    CHECK(!k.due(false,State::Calm,0)&&!k.due(false,State::Fighting,5000));
    // Noticed, not fighting: at once, then every second.
    CHECK(k.due(true,State::Calm,10000)&&!k.due(true,State::Calm,10200)&&!k.due(true,State::Calm,10999)&&k.due(true,State::Calm,11000)&&!k.due(true,State::Suspicious,11999)&&k.due(true,State::Suspicious,12000));
    // Fighting: every 3 s.
    CHECK(!k.due(true,State::Fighting,13000)&&!k.due(true,State::Fighting,14999)&&k.due(true,State::Fighting,15000)&&!k.due(true,State::Fighting,17999)&&k.due(true,State::Fighting,18000));
    // Back to not fighting: the second counts from the last injection.
    CHECK(!k.due(true,State::Calm,18999)&&k.due(true,State::Calm,19000));
    // Lost (not noticed): stops, and starts at once on the next notice.
    CHECK(!k.due(false,State::Calm,19200)&&k.due(true,State::Calm,19400));
    // A hand-over kick: at once, again after 200 ms, then the usual period.
    Keeper h;h.due(true,State::Fighting,0);h.kick(100);
    CHECK(h.due(true,State::Fighting,100)&&!h.due(true,State::Fighting,200)&&h.due(true,State::Fighting,300)&&!h.due(true,State::Fighting,1300)&&!h.due(true,State::Fighting,3299)&&h.due(true,State::Fighting,3300));
    Keeper r;r.due(true,State::Calm,0);r.reset();CHECK(r.due(true,State::Calm,10));
    Keeper c;c.kick(0);CHECK(!c.due(false,State::Calm,300)&&c.due(true,State::Calm,400));   // not noticed: the kick is forgotten
    CHECK(atWake(State::Fighting,false)==AtWake::Noticed&&atWake(State::Suspicious,false)==AtWake::Noticed&&atWake(State::Calm,false)==AtWake::Calm&&atWake(std::nullopt,false)==AtWake::Calm);
    CHECK(atWake(State::Calm,true)==AtWake::Noticed&&atWake(std::nullopt,true)==AtWake::Noticed);
}
void parsing(){
    auto p=parse("muleengage notice tag 12 member 3 S1","S1");
    CHECK(p&&p->verb==Ask::Notice&&p->tag==12&&p->member==3);
    p=parse("muleengage calm tag 16777215 member 255 S1","S1");CHECK(p&&p->verb==Ask::Calm&&p->tag==0xffffff&&p->member==255);
    p=parse("muleengage off S1","S1");CHECK(p&&p->verb==Ask::Off);
    p=parse("muleengage on S1","S1");CHECK(p&&p->verb==Ask::On);
    CHECK(!parse("muleengage notice tag 12 member 3 S1","S2")&&!parse("muleengage notice tag 12 member 3","S1")&&!parse("muleengage notice tag 12 member 3 S1",""));
    CHECK(!parse("muleengage notice tag 16777216 member 3 S1","S1")&&!parse("muleengage notice tag 1 member 256 S1","S1"));
    CHECK(!parse("muleengage notice tag x member 3 S1","S1")&&!parse("muleengage notice tag 1 member -1 S1","S1")&&!parse("muleengage notice tag 1 S1","S1"));
    CHECK(!parse("muleengage hug tag 1 member 1 S1","S1")&&!parse("muleengage maybe S1","S1")&&!parse("enemyhit notice tag 1 member 1 S1","S1"));
    CHECK(!parse("muleengage notice member 1 tag 1 S1","S1")&&!parse("muleengage notice tag 1 member 1 2 S1","S1"));
}
// Fake memory: the image's pinned prologues, an AI with a notice store, an actor.
struct World {
    std::map<uint64_t,std::vector<uint8_t>> mem;
    std::vector<std::pair<uint64_t,std::vector<uint8_t>>> added;std::vector<std::pair<uint64_t,uint64_t>> removed;unsigned pokes=0;bool plain=true;
    void put(uint64_t at,const void* v,size_t n){auto& m=mem[at&~0xfffffULL];if(m.empty())m.resize(0x100000);std::memcpy(m.data()+(at&0xfffff),v,n);}
    template<class T> void put(uint64_t at,T v){put(at,&v,sizeof v);}
    template<class T> T get(uint64_t at){T v{};auto it=mem.find(at&~0xfffffULL);if(it!=mem.end())std::memcpy(&v,it->second.data()+(at&0xfffff),sizeof v);return v;}
    mod::discovery::Sampler sampler(const mod::image::Map* map=nullptr){
        auto read=[this](uint64_t at,void* out,size_t n){
            auto it=mem.find(at&~0xfffffULL);if(it==mem.end()||(at&0xfffff)+n>0x100000)return false;
            std::memcpy(out,it->second.data()+(at&0xfffff),n);return true;};
        mod::discovery::Sampler s=map?mod::discovery::Sampler(read,mod::image::Base(Image,map)):mod::discovery::Sampler(read,Image);
        s.sections.push_back({Image,0x3b00000,true});return s;}   // the pinned code (codepins.h checks it lies in an executable section)
    static constexpr uint64_t Ai=Heap+0x10000,Store=Heap+0x20000,Vtable=Heap+0x30000,Actor=Heap+0x40000;
    World(){
        put(Image+AddNotice,AddPin,sizeof AddPin);put(Image+RemoveNotice,RemovePin,sizeof RemovePin);
        put<uint64_t>(Ai+AiNotices,Store);put<uint64_t>(Store,Vtable);put<uint64_t>(Vtable+StoreCreateSlot,Image+StoreCreate);
        put<int32_t>(Actor+ActorPhase,5);put<float>(Actor+ActorPhaseTimer,100.f);put<uint32_t>(Actor+ActorTarget,0);
    }
    Calls calls(){Calls c;
        c.add=[this](uint64_t n,const uint8_t* p){added.push_back({n,std::vector<uint8_t>(p,p+NoticeBytes)});};
        c.remove=[this](uint64_t n,uint64_t k){removed.push_back({n,k});};
        c.writable=[this](uint64_t,size_t){return plain;};
        c.poke=[this](uint64_t at,const void* from,size_t n){++pokes;put(at,from,n);};return c;}
};
void calls(){
    {World w;auto s=w.sampler();auto api=bind(s,w.calls());
     const Vec3 p{10,20,30};
     CHECK(api.inject(World::Ai,p).empty());
     CHECK(w.added.size()==2&&w.added[0].first==World::Store&&w.added[1].first==World::Store);
     if(w.added.size()==2){const Notice a=buildNotice(PlayerVisual,p,Image),b=buildNotice(InCombat,p,Image);
         CHECK(std::memcmp(w.added[0].second.data(),a.data(),NoticeBytes)==0&&std::memcmp(w.added[1].second.data(),b.data(),NoticeBytes)==0);}
     w.added.clear();
     // Refusals call nothing.
     CHECK(!api.inject(World::Ai,{NAN,0,0}).empty()&&!api.inject(0,p).empty()&&!api.inject(Heap+0x50000,p).empty());
     w.put<uint64_t>(World::Store,Heap+0x31000);   // a vtable without the pinned create function
     CHECK(!api.inject(World::Ai,p).empty()&&!api.calm(World::Ai,World::Actor).empty()&&w.added.empty()&&w.removed.empty());
     w.put<uint64_t>(World::Store,World::Vtable);w.put<uint64_t>(World::Ai+AiNotices,0);
     CHECK(!api.inject(World::Ai,p).empty()&&w.added.empty());}
    {World w;auto s=w.sampler();auto api=bind(s,w.calls());
     CHECK(api.calm(World::Ai,World::Actor).empty());
     CHECK(w.removed.size()==5);for(size_t i=0;i<w.removed.size()&&i<5;++i)CHECK(w.removed[i].first==World::Store&&w.removed[i].second==CalmKinds[i]);
     CHECK(w.get<int32_t>(World::Actor+ActorPhase)==0&&w.get<float>(World::Actor+ActorPhaseTimer)==0.f&&w.get<uint32_t>(World::Actor+ActorTarget)==NoActor&&w.pokes==3);
     w.plain=false;w.put<int32_t>(World::Actor+ActorPhase,5);w.pokes=0;w.removed.clear();   // not plain writable memory: the store only
     CHECK(api.calm(World::Ai,World::Actor).empty()&&w.removed.size()==5&&w.pokes==0&&w.get<int32_t>(World::Actor+ActorPhase)==5);
     CHECK(api.calm(World::Ai,0).empty());
     w.removed.clear();CHECK(api.drop(World::Ai,0x5a).empty()&&w.removed.size()==1&&w.removed[0].first==World::Store&&w.removed[0].second==0x5a&&!api.drop(0,0x5a).empty()&&w.removed.size()==1);}
    {World w;w.put<uint8_t>(Image+AddNotice+8,0x54);auto s=w.sampler();bool threw=false;try{bind(s,w.calls());}catch(const std::exception&){threw=true;}CHECK(threw);}
    {World w;w.put<uint8_t>(Image+RemoveNotice+16,0x21);auto s=w.sampler();bool threw=false;try{bind(s,w.calls());}catch(const std::exception&){threw=true;}CHECK(threw);}
    {World w;w.mem.erase((Image+AddNotice)&~0xfffffULL);auto s=w.sampler();bool threw=false;try{bind(s,w.calls());}catch(const std::exception&){threw=true;}CHECK(threw);}   // unreadable image
    {World w;auto s=w.sampler();Calls none;bool threw=false;try{bind(s,none);}catch(const std::exception&){threw=true;}CHECK(threw);}
#ifndef _WIN32
    {World w;auto s=w.sampler();bool threw=false;try{native(s);}catch(const std::exception&){threw=true;}CHECK(threw);}
#endif
}
}
// The Xbox app's build: its own AddNotice prologue, and no removal function (each caller has it inlined): the kind's list
// is walked instead, each active notice forgotten by the store and dropped by its id.
void xbox(){
    static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};
    static const mod::image::Map xmap{"xbox","00",runs,1};
    World w;
    const uint8_t add[]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0xda};
    const uint8_t list[]={0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x40,0x48};
    const uint8_t drop[]={0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0x05,1,2,3,4};
    const uint8_t none[sizeof RemovePin]={};
    w.put(Image+AddNotice,add,sizeof add);w.put(Image+KindList,list,sizeof list);w.put(Image+DropNotice,drop,sizeof drop);
    w.put(Image+RemoveNotice,none,sizeof none);
    {auto xs=w.sampler(&xmap);CHECK(check(xs).empty());auto s=w.sampler();CHECK(!check(s).empty());}
    {World v;v.put(Image+KindList,list,sizeof list);v.put(Image+DropNotice,drop,sizeof drop);auto xs=v.sampler(&xmap);CHECK(!check(xs).empty());}   // the pinned AddNotice
    {World v;v.put(Image+AddNotice,add,sizeof add);v.put(Image+KindList,list,sizeof list);auto xs=v.sampler(&xmap);CHECK(!check(xs).empty());}   // no drop
    // The walk: three notices of kind InCombat, the middle one inactive.
    constexpr uint64_t List=Heap+0x50000,Items=Heap+0x60000;
    w.put<int32_t>(List,3);w.put<uint64_t>(List+8,Items);
    for(uint64_t i=0;i<3;++i){w.put<uint8_t>(Items+i*NoticeBytes+NoticeFlags,i==1?0:1);w.put<uint64_t>(Items+i*NoticeBytes+NoticeId,11+i);}
    std::vector<uint64_t> forgot;std::vector<std::pair<uint64_t,uint64_t>> dropped;
    Walk k;k.list=[&](uint64_t lists,uint32_t kind){return lists==World::Store+NoticeLists&&kind==InCombat?List:0;};
    k.forget=[&](uint64_t n,uint64_t at){CHECK(n==World::Store);forgot.push_back(at);};
    k.drop=[&](uint64_t lists,uint64_t id){dropped.push_back({lists,id});};
    auto xs=w.sampler(&xmap);
    CHECK(removeKind(xs,World::Store,InCombat,k)==2);
    CHECK((forgot==std::vector<uint64_t>{Items,Items+2*NoticeBytes}));
    CHECK((dropped==std::vector<std::pair<uint64_t,uint64_t>>{{World::Store+NoticeLists,11},{World::Store+NoticeLists,13}}));
    CHECK(removeKind(xs,World::Store,PlayerVisual,k)==0&&dropped.size()==2);   // no list of that kind
    w.put<int32_t>(List,MaxKindNotices+1);CHECK(removeKind(xs,World::Store,InCombat,k)==0);
}
void knows(){   // what an AI knows is read out of its lists, the notices that are over left out
    World w;constexpr uint64_t Lists=Heap+0x30000,Items=Heap+0x31000,More=Heap+0x32000;
    auto s=w.sampler();CHECK(known(s,World::Store).empty()&&known(s,0).empty());
    w.put<int32_t>(World::Store+NoticeLists+ListCount,3);w.put<uint64_t>(World::Store+NoticeLists+ListItems,Lists);
    w.put<int32_t>(Lists,2);w.put<uint64_t>(Lists+8,Items);w.put<int32_t>(Lists+ListBytes,0);w.put<int32_t>(Lists+2*ListBytes,1);w.put<uint64_t>(Lists+2*ListBytes+8,More);
    auto one=[&](uint64_t at,uint8_t kind,uint8_t flags,uint32_t actor,double x){w.put<uint8_t>(at+NoticeKind,kind);w.put<uint8_t>(at+NoticeFlags,flags);w.put<uint32_t>(at+NoticeActor,actor);
        w.put<double>(at+NoticePlace,x);w.put<double>(at+NoticePlace+8,2);w.put<double>(at+NoticePlace+16,3);};
    one(Items,0x33,1,0,7);one(Items+NoticeBytes,0x33,0,0,8);one(More,0x5e,3,NoActor,9);
    const auto k=known(s,World::Store);
    CHECK(k.size()==2);if(k.size()==2)CHECK(k[0].kind==0x33&&k[0].actor==0&&k[0].at[0]==7&&k[0].at[2]==3&&k[1].kind==0x5e&&k[1].actor==NoActor);
    CHECK(known(s,World::Store,1).size()==1);
    w.put<int32_t>(World::Store+NoticeLists+ListCount,MaxLists+1);CHECK(known(s,World::Store).empty());
}
int main(){
    knows();states();notices();sight();terrain();keeper();parsing();calls();xbox();
    if(failures){std::fprintf(stderr,"%d failure(s)\n",failures);return 1;}
    std::puts("mule engage oracle ok");
    return 0;
}
