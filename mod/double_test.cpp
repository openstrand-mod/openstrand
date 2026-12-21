#include "double.h"
#include "../core/core.h"
#include "fake_memory.h"
#include <cmath>
#include <cstring>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <vector>
#include "../common/test_support.h"
using namespace mod::puppet;
// The game's side: one parked double owned by one player entity.
struct Scene {
    Anchor anchor;uint64_t twin=0x7000,found=0x7000,flags=FlagSleeping|0x551;mod::Pose pose;
    bool ignorePlace=false,ignoreWake=false,alterLocal=false;Transform mover{{0,0,0},{1,0,0,0,1,0,0,0,1}};double speed=-1;unsigned animations=0;uint32_t actions=0xffffffff;uint64_t network=0x500,upgradedFor=0;unsigned downgrades=0;bool effectsShown=true;unsigned effectCalls=0;
    std::vector<std::string> calls,events;
    Scene(){anchor.entity=0x1000;anchor.pose.available=anchor.pose.coherent=true;anchor.pose.position={10,20,30};anchor.pose.rotation={1,0,0,0,1,0,0,0,1};
        flags&=~FlagVisible;pose.available=pose.coherent=true;pose.rotation={1,0,0,0,1,0,0,0,1};}
    void call(const char* name,uint64_t e){CHECK(e==twin);calls.push_back(name);if(alterLocal)anchor.entity=0x999;}
    DoubleApi api(){return {[this]{return anchor;},[this](uint64_t p){return p==anchor.entity?found:0;},[this](uint64_t){return flags;},[this](uint64_t){return pose;},
        [this](uint64_t e,bool b){call(b?"sleep":"wake",e);if(!ignoreWake)flags=b?flags|FlagSleeping:flags&~FlagSleeping;},
        [this](uint64_t e,bool b){call(b?"show":"hide",e);flags=b?flags|FlagVisible:flags&~FlagVisible;},
        [this](uint64_t e,const Transform& t){call("place",e);if(!ignorePlace)pose.position=t.position;},
        [this](uint64_t e,const Transform& t){CHECK(e==twin);mover=t;},
        [this](uint64_t e,double v,uint32_t f){CHECK(e==twin);speed=v;actions=f;++animations;},
        [this](uint64_t e,uint64_t player){CHECK(e==twin);upgradedFor=player;auto old=network;network=0x600;return old;},
        [this](uint64_t e,uint64_t original){CHECK(e==twin&&original==0x500);network=original;++downgrades;},
        [this](uint64_t e,bool show){CHECK(e==twin);effectsShown=show;++effectCalls;}};}
    // One engine frame: an awake double is put where its FixedPositionMover says.
    void frame(){if(!(flags&FlagSleeping))pose.position=mover.position;}
    Double make(){Double d(api(),[this](const std::string& row){events.push_back(row);});return d;}
    bool last(const char* event) const {return !events.empty()&&events.back().find(std::string("\"")+event+"\"")!=std::string::npos;}
};
Transform at(double x){return {{x,2,3},{1,0,0,0,1,0,0,0,1}};}
using Calls=std::vector<std::string>;
void lifecycle(){
    Scene s;auto d=s.make();auto t=at(5);
    d.tick(true,&t);CHECK(s.calls.empty());                       // off until enabled
    d.enable();d.tick(false,&t);CHECK(s.calls.empty());           // only on the permitted game thread
    d.tick(true,nullptr);CHECK(s.calls.empty());                  // nothing to show
    d.tick(true,&t);CHECK((s.calls==Calls{"place","show","wake"}));CHECK(d.stage()==Double::Stage::Driving&&s.last("acquired"));
    auto u=at(6);s.frame();d.tick(true,&u);CHECK(s.calls.size()==3&&s.mover.position[0]==6);   // no teleport while driving
    s.frame();CHECK(s.pose.position[0]==6);
    d.tick(true,nullptr);CHECK((Calls(s.calls.begin()+3,s.calls.end())==Calls{"place","hide","sleep"}));
    CHECK(d.stage()==Double::Stage::Parked&&s.pose.position[0]==0&&(s.flags&FlagSleeping)&&!(s.flags&FlagVisible)&&s.last("released"));
    d.tick(true,&t);CHECK(d.stage()==Double::Stage::Driving&&s.calls.size()==9);   // can be taken again
}
void mover(){
    Scene s;auto d=s.make();d.enable();auto t=at(5);d.tick(true,&t);CHECK(s.mover.position[0]==5);
    for(double x:{6.,7.,8.}){s.frame();auto u=at(x);d.tick(true,&u);CHECK(d.stage()==Double::Stage::Driving&&s.mover.position[0]==x);}
    d.tick(true,nullptr);CHECK(s.mover.position[0]==0&&d.stage()==Double::Stage::Parked);s.frame();CHECK(s.pose.position[0]==0);
}
void animation(){
    Scene s;auto d=s.make();d.enable();auto t=at(5);d.tick(true,&t,2.5);CHECK(s.speed==2.5&&s.animations==1);
    auto near=[](double a,double b){return std::fabs(a-b)<1e-9;};
    auto u=at(6);d.tick(true,&u,0);CHECK(near(s.speed,1.5));s.frame();d.tick(true,&u,NAN);CHECK(near(s.speed,.9));   // smoothed, NaN counts as 0
    s.frame();d.tick(true,&u,1e9);CHECK(near(s.speed,.6*.9+.4*20));                                                 // capped at 20
    s.frame();d.tick(true,&u,3);CHECK(near(s.speed,.6*(.6*.9+8)+1.2));s.frame();d.tick(true,nullptr,3);CHECK(s.speed==0&&d.stage()==Double::Stage::Parked);   // stands again when released
}
void network(){
    {Scene s;auto d=s.make();d.enable();auto t=at(5);d.tick(true,&t);CHECK(s.network==0x500&&!s.upgradedFor);}   // off by default
    for(int ending=0;ending<3;++ending){
        Scene s;auto d=s.make();d.enable();d.walk(true);auto t=at(5);d.tick(true,&t);
        CHECK(s.upgradedFor==s.anchor.entity&&s.network==0x600&&d.stage()==Double::Stage::Driving);
        if(ending==0){d.tick(true,nullptr);CHECK(s.network==0x500&&s.downgrades==1);}             // release
        if(ending==1){s.pose.position[0]=40;auto u=at(6);d.tick(true,&u);CHECK(s.network==0x500&&d.stage()==Double::Stage::Yielded&&s.mover.position[0]==0);}   // game takes it
        if(ending==2){s.anchor.entity=0x2000;s.found=0x7000;d.tick(true,&t);CHECK(s.downgrades==0);}   // world gone: nothing to restore
    }
}
void refusedUpgrade(){
    Scene s;auto api=s.api();api.upgrade=[](uint64_t,uint64_t)->uint64_t{throw std::runtime_error("layout");};
    Double d(api,[&](const std::string& r){s.events.push_back(r);});d.enable();d.walk(true);auto t=at(5);d.tick(true,&t);
    CHECK(d.stage()==Double::Stage::Driving);d.tick(true,nullptr);CHECK(s.downgrades==0&&d.stage()==Double::Stage::Parked);
}
void actions(){
    Scene s;auto d=s.make();d.enable();auto t=at(5);d.tick(true,&t,3,FlagSprintBit|FlagCrouchBit|0x20|JumpBit|(1u<<27));
    CHECK(s.actions==(FlagSprintBit|FlagCrouchBit|JumpBit));               // only the replayed bits pass
    s.frame();auto u=at(6);d.tick(true,&u,3,FlagCrouchBit);CHECK(s.actions==FlagCrouchBit);
    d.tick(true,nullptr,3,FlagSprintBit);CHECK(s.actions==0&&s.speed==0);  // released standing
    // Steering reaches the body only while the partner rides.
    {Scene v;auto api=v.api();std::vector<float> steered;api.steer=[&](uint64_t,float d){steered.push_back(d);};
     Double e(api,[&](const std::string& r){v.events.push_back(r);});e.enable();auto w=at(5);
     e.steering(12.5);e.tick(true,&w,3,FlagSprintBit);CHECK(steered.empty());
     v.frame();auto w2=at(6);e.tick(true,&w2,0,2u<<VehicleShift);CHECK(!steered.empty()&&steered.back()==12.5f);
     e.steering(NAN);v.frame();auto w3=at(7);e.tick(true,&w3,0,2u<<VehicleShift);CHECK(!steered.empty()&&steered.back()==0.f);}
    // The partner's vehicle kind passes to the body (riding pose); kinds map to the game's Vehicle_Type values.
    {Scene v;auto e=v.make();e.enable();auto w=at(5);e.tick(true,&w,3,FlagSprintBit|(2u<<VehicleShift));CHECK(v.actions==(FlagSprintBit|(2u<<VehicleShift)));}
    CHECK(vehicleAnimationType(0)<0&&vehicleAnimationType(1)==0&&vehicleAnimationType(2)==1&&vehicleAnimationType(3)==3&&vehicleAnimationType(4)<0);
    // Reading the porter's own variables: entity 0x6000 -> components -> manager -> named slots.
    fakemem::Fake f;auto B=f.base;
    f.put<uint32_t>(0x6090,2);f.put<uint64_t>(0x6098,B+0x7000);f.put<uint64_t>(0x7000,B+0x7100);f.put<uint64_t>(0x7008,B+0x7200);
    f.put<uint64_t>(0x7100,B+0x1f00);f.put<uint64_t>(0x7200,B+0x1f40);f.put<uint64_t>(0x7248,B+0x6000);   // second is the animator
    f.put<uint32_t>(0x7250,3);f.put<uint64_t>(0x7258,B+0x8000);
    const char* names[]={"Speed","Sprint","Is_Crouch","Is_Jump"};
    f.put<uint32_t>(0x7250,4);
    for(unsigned i=0;i<4;++i){f.put<uint64_t>(0x8000+48*i,B+0x9000+32*i);memcpy(f.data.data()+0x9000+32*i,names[i],strlen(names[i])+1);}
    auto sm=f.sampler();ActionCache c;
    CHECK(readActions(sm,B+0x6000,B+0x1f40,c)==0&&c.index[0]==1&&c.index[1]==2&&c.index[2]==3&&c.index[3]==-1);
    f.data[0x8000+48+0x20]=1;CHECK(readActions(sm,B+0x6000,B+0x1f40,c)==FlagSprintBit);
    f.data[0x8000+96+0x20]=1;f.data[0x8000+144+0x20]=1;CHECK(readActions(sm,B+0x6000,B+0x1f40,c)==(FlagSprintBit|FlagCrouchBit|JumpBit));
    {   // one float control by name: the slot's value at +0x20; absent names and other entities give nothing
        FloatVariable v;float speed=3.5f;memcpy(f.data.data()+0x8000+0x20,&speed,4);
        auto got=readFloatVariable(sm,B+0x6000,B+0x1f40,"Speed",v);CHECK(got&&*got==3.5f&&v.index==0);
        FloatVariable w;CHECK(!readFloatVariable(sm,B+0x6000,B+0x1f40,"Turn_Heading",w));
        FloatVariable x;CHECK(!readFloatVariable(sm,B+0x6000,B+0x1f00,"Speed",x));}
    CHECK(readActions(sm,B+0x6000,B+0x1f00,c)==0);                         // wrong animator vtable: nothing
    f.put<uint64_t>(0x7248,B+0x6100);ActionCache d2;CHECK(readActions(sm,B+0x6000,B+0x1f40,d2)==0);   // not owned by this entity
}
void effects(){
    for(int ending=0;ending<3;++ending){
        Scene s;auto d=s.make();d.enable();auto t=at(5);d.tick(true,&t);CHECK(!s.effectsShown&&s.effectCalls==1);
        s.frame();auto u=at(6);d.tick(true,&u);CHECK(!s.effectsShown&&s.effectCalls==2);   // re-hidden every driving tick
        if(ending==0){s.frame();d.tick(true,nullptr);}
        if(ending==1){s.pose.position[0]=40;d.tick(true,&u);}
        if(ending==2){s.anchor.entity=0x2000;s.found=0x7000;d.tick(true,&t);CHECK(!s.effectsShown&&s.effectCalls==2);continue;}   // gone with the world
        CHECK(s.effectsShown&&s.effectCalls==3);
    }
}
void cargoCommand(){
    CHECK(parseCargoCommand("create 519 S1\n","S1")==519u);
    CHECK(parseCargoCommand("give 7 S1\n","S1","give")==7u);CHECK(parseCargoCommand("give 125983117 S1\n","S1","give")==125983117u);CHECK(!parseCargoCommand("give 7 S1\n","S1"));CHECK(!parseCargoCommand("create 7 S1\n","S1","give"));
    for(const char* bad:{"create 519 S2\n","create 519\n","create -1 S1\n","create 4294967296 S1\n","create 5x S1\n","delete 519 S1\n","create 519 S1 x\n",""})
        CHECK(!parseCargoCommand(bad,"S1"));
    CHECK(parseCargoCommand("delete 519 S1\n","S1","delete")==519u);CHECK(!parseCargoCommand("create 519 S1\n","S1","delete"));
    CHECK(parseCargoCommand("construct 26 S1\n","S1","construct")==26u);
    CHECK(parseCargoCommand("list 0 S1\n","S1","list")==0u);CHECK(!parseCargoCommand("list 0 S2\n","S1","list"));
}
// Making a body takes two ticks (OwnBody::tick): the creation, parked at once, then the dress. make2: both; the second's body.
uint64_t make2(OwnBody& o,const Anchor& porter,bool event=false){CHECK(o.tick(porter,event)==0&&o.body()==0);return o.tick(porter,event);}
void ownBody(){
    struct World{uint64_t made=0,parked=0;unsigned creates=0,parks=0,removes=0;bool refuse=false,dead=false;uint64_t resource=0x500;};
    auto w=std::make_shared<World>();
    OwnBodyApi api;api.resource=[w](uint64_t){return w->resource;};
    api.create=[w](uint64_t r,const Transform&){CHECK(r==0x500);++w->creates;if(w->refuse)return uint64_t(0);w->dead=false;return w->made=0x9000+w->creates;};
    api.alive=[w](uint64_t b){return b==w->made&&!w->dead;};api.park=[w](uint64_t b){++w->parks;w->parked=b;};api.remove=[w](uint64_t){++w->removes;};
    auto dressed=std::make_shared<unsigned>(0);api.dress=[w,dressed](uint64_t b){CHECK(b==w->made&&w->parked==b);++*dressed;return true;};   // after parking: never seen undressed
    std::vector<std::string> rows;OwnBody o(api,[&](const std::string& r){rows.push_back(r);});
    Anchor porter;porter.entity=0x100;porter.pose.available=true;porter.pose.coherent=true;porter.pose.rotation={1,0,0,0,1,0,0,0,1};
    Anchor none;CHECK(o.tick(none)==0&&w->creates==0);                                   // no world yet: nothing made
    CHECK(o.tick(porter)==0&&w->creates==1&&w->parks==1&&*dressed==0&&o.body()==0&&o.heavy()&&o.made()==1);   // made and parked
    auto b=o.tick(porter);CHECK(b==0x9001&&w->creates==1&&w->parks==1&&*dressed==1&&o.heavy());          // dressed a tick later
    CHECK(o.tick(porter)==b&&w->creates==1&&w->parks==1&&*dressed==1&&!o.heavy());      // kept
    w->dead=true;CHECK(make2(o,porter)==0x9002&&w->creates==2&&w->parks==2);              // lost: made again
    Anchor next=porter;next.entity=0x200;
    for(unsigned i=0;i<OwnBody::EventSettleTicks;++i)CHECK(o.tick(next)==0&&w->creates==2);
    CHECK(make2(o,next)==0x9003&&w->creates==3);     // a new world settles before it is dressed
    o.remove();CHECK(w->removes==1&&o.body()==0);
    // Refusals: given up after MaxFailures; the caller falls back to the resident double.
    w->refuse=true;OwnBody r(api,[&](const std::string&){});Anchor p2=porter;p2.entity=0x300;
    for(unsigned i=0;i<10;++i)CHECK(r.tick(p2)==0);CHECK(r.exhausted()&&w->creates==3+OwnBody::MaxFailures);
    // Refusals belong to their world: a new porter's world is asked again once it has settled.
    w->refuse=false;p2.entity=0x340;for(unsigned i=0;i<OwnBody::EventSettleTicks+2;++i)r.tick(p2);CHECK(!r.exhausted()&&r.body()!=0&&w->creates==4+OwnBody::MaxFailures);
    r.remove();w->made=0;w->refuse=true;
    // No resident double resource (yet): not counted as a failure.
    auto x=std::make_shared<World>();x->resource=0;OwnBodyApi a2=api;a2.resource=[x](uint64_t){return x->resource;};
    OwnBody n(a2,[&](const std::string&){});for(unsigned i=0;i<5;++i)CHECK(n.tick(porter)==0);CHECK(!n.exhausted());
    // The porter not dressed yet (right after a load): nothing made until he is, logged once; bounded wait.
    {auto ready=std::make_shared<bool>(false);OwnBodyApi a3=api;a3.ready=[ready](uint64_t){return *ready;};
     std::vector<std::string> lines;OwnBody g(a3,[&](const std::string& r){lines.push_back(r);});auto before=w->creates;w->refuse=false;
     for(unsigned i=0;i<20;++i)CHECK(g.tick(porter)==0);CHECK(w->creates==before&&lines.size()==1&&lines[0].find("waiting")!=std::string::npos);
     *ready=true;CHECK(make2(g,porter)!=0&&w->creates==before+1);
     OwnBody h(a3,[&](const std::string&){});*ready=false;unsigned made=0;
     for(unsigned i=0;i<=OwnBody::ReadyWaitTicks+1;++i)made+=h.tick(porter)!=0;CHECK(made>0&&w->creates==before+2);}
    // A body that cannot be dressed (a brand-new save: the porter himself wears one part) is removed, not kept bare:
    // the caller gets no body and uses the resident double. Nothing is made again until the porter counts as dressed.
    {auto ready=std::make_shared<bool>(false),dress=std::make_shared<bool>(false);OwnBodyApi a4=api;
     a4.ready=[ready](uint64_t){return *ready;};a4.dress=[dress](uint64_t){return *dress;};
     std::vector<std::string> lines;OwnBody u(a4,[&](const std::string& r){lines.push_back(r);});w->refuse=false;
     auto creates=w->creates,removes=w->removes;uint64_t got=0;
     for(unsigned i=0;i<=OwnBody::ReadyWaitTicks+50;++i)got|=u.tick(porter);
     CHECK(got==0&&u.body()==0&&u.undressed()&&!u.exhausted()&&w->creates==creates+1&&w->removes==removes+1);
     bool told=false;for(auto& l:lines)told=told||l.find("the body is removed")!=std::string::npos;CHECK(told);
     for(unsigned i=0;i<OwnBody::RemakeSettleTicks;++i)u.tick(porter);   // the removal's settle time (below)
     *ready=true;*dress=true;auto b2=make2(u,porter);CHECK(b2!=0&&!u.undressed()&&w->creates==creates+2&&u.tick(porter)==b2&&w->creates==creates+2);
     // A new world forgets the wait.
     OwnBody v(a4,[&](const std::string&){});*ready=false;*dress=false;for(unsigned i=0;i<=OwnBody::ReadyWaitTicks+5;++i)v.tick(porter);CHECK(v.undressed());
     *dress=true;Anchor other=porter;other.entity=0x777;uint64_t later=0;for(unsigned i=0;i<=OwnBody::ReadyWaitTicks+OwnBody::EventSettleTicks+5;++i)later|=v.tick(other);CHECK(later!=0&&!v.undressed());}
    // Issue #10 (a brand-new save, the end of the first mission): the body removed for want of dress and made again at
    // once, while the game still had the first one queued for removal; the game crashed in an Odradek arm's update.
    {auto ready=std::make_shared<bool>(false),dress=std::make_shared<bool>(false),can=std::make_shared<bool>(true);OwnBodyApi a5=api;w->refuse=false;
     a5.ready=[ready](uint64_t){return *ready;};a5.dress=[dress](uint64_t){return *dress;};a5.dressable=[can](uint64_t){return *can;};
     // Made again only after RemakeSettleTicks, however soon the porter is dressed.
     {OwnBody s(a5,[&](const std::string&){});Anchor p3=porter;p3.entity=0x880;
      for(unsigned i=0;i<=OwnBody::ReadyWaitTicks+1;++i)s.tick(p3);CHECK(s.undressed());
      auto c0=w->creates;*ready=true;*dress=true;
      for(unsigned i=0;i<OwnBody::RemakeSettleTicks;++i)CHECK(s.tick(p3)==0);CHECK(w->creates==c0&&s.undressed());
      CHECK(make2(s,p3)!=0&&w->creates==c0+1);}
     // Each world waits for its own porter: a second world's undressed porter makes nothing for ReadyWaitTicks.
     {*ready=false;*dress=true;OwnBody t(a5,[&](const std::string&){});Anchor p4=porter;p4.entity=0x990;uint64_t got=0;
      for(unsigned i=0;i<=OwnBody::ReadyWaitTicks+1;++i)got|=t.tick(p4);CHECK(got!=0);   // the first world: made anyway
      Anchor p5=porter;p5.entity=0x991;auto c0=w->creates;
      for(unsigned i=0;i+1<OwnBody::ReadyWaitTicks;++i)CHECK(t.tick(p5)==0);CHECK(w->creates==c0);
      *ready=true;CHECK(make2(t,p5)!=0&&w->creates==c0+1);}
     // Nothing dressed to copy from (neither the porter nor the resident double): no body at all, told once, until there is.
     {*ready=false;*dress=false;*can=false;std::vector<std::string> lines;OwnBody n(a5,[&](const std::string& r){lines.push_back(r);});
      Anchor p6=porter;p6.entity=0xaa0;auto c0=w->creates,r0=w->removes;
      for(unsigned i=0;i<OwnBody::ReadyWaitTicks+200;++i)CHECK(n.tick(p6)==0);
      CHECK(w->creates==c0&&w->removes==r0&&!n.undressed());
      unsigned still=0;for(auto& l:lines)still+=l.find("still waiting")!=std::string::npos;CHECK(still==1);
      *can=true;*dress=true;CHECK(make2(n,p6)!=0&&w->creates==c0+1);}}
    // 2026-11-30 (a tester and live r3, the private room after the first mission): a body made and dressed during a game
    // event wore the double's event clothes; first shown when the event ended, after the game had freed them, it crashed
    // the game building its face. Nothing is made during an event, nor for EventSettleTicks of play after it.
    {w->refuse=false;std::vector<std::string> lines;OwnBody e(api,[&](const std::string& r){lines.push_back(r);});
     Anchor p7=porter;p7.entity=0xbb0;auto c0=w->creates,d0=*dressed;
     for(unsigned i=0;i<OwnBody::ReadyWaitTicks+50;++i)CHECK(e.tick(p7,true)==0);
     CHECK(w->creates==c0&&*dressed==d0);
     unsigned told=0;for(auto& l:lines)told+=l.find("game event or cutscene is on")!=std::string::npos;CHECK(told==1);
     // The event's flag drops for a tick between two scenes: still nothing.
     for(unsigned i=0;i<OwnBody::EventSettleTicks;++i){CHECK(e.tick(p7,false)==0);CHECK(e.tick(p7,true)==0);}
     CHECK(w->creates==c0);
     for(unsigned i=0;i<OwnBody::EventSettleTicks;++i)CHECK(e.tick(p7,false)==0);   // play, settling
     CHECK(w->creates==c0);
     auto made=make2(e,p7);CHECK(made!=0&&w->creates==c0+1&&*dressed==d0+1);
     unsigned over=0;for(auto& l:lines)over+=l.find("event is over")!=std::string::npos;CHECK(over==1);
     // A body made in play is kept through a later event (the event hides it; it was dressed in the porter's clothes).
     CHECK(e.tick(p7,true)==made&&e.tick(p7,false)==made&&w->creates==c0+1);
     w->dead=true;
     for(unsigned i=1;i<OwnBody::EventSettleTicks;++i)CHECK(e.tick(p7,false)==0);
     CHECK(w->creates==c0+1&&make2(e,p7)!=0&&w->creates==c0+2);
     // An event while no pose is readable is still remembered when play resumes.
     OwnBody loading(api,[](const std::string&){});Anchor unavailable=p7;unavailable.pose.available=false;
     CHECK(loading.tick(unavailable,true)==0);
     for(unsigned i=0;i<OwnBody::EventSettleTicks;++i)CHECK(loading.tick(p7)==0);
     CHECK(make2(loading,p7)!=0&&w->creates==c0+3);
     // A world with no event at all: made at once, as before.
     OwnBody f(api,[&](const std::string&){});Anchor p8=porter;p8.entity=0xbb8;CHECK(make2(f,p8)!=0&&w->creates==c0+4);
     // An event that starts between the creation and the dress: the parked body is not dressed during it, nor before play
     // has settled after it (the double may wear the event's clothes), then it is, without a second creation.
     OwnBody h(api,[&](const std::string&){});Anchor p9=porter;p9.entity=0xbc0;auto d1=*dressed;
     CHECK(h.tick(p9)==0&&w->creates==c0+5);
     for(unsigned i=0;i<20;++i)CHECK(h.tick(p9,true)==0);
     for(unsigned i=0;i<OwnBody::EventSettleTicks;++i)CHECK(h.tick(p9)==0);
     CHECK(*dressed==d1&&w->creates==c0+5);
     CHECK(h.tick(p9)!=0&&*dressed==d1+1&&w->creates==c0+5);}
    // One heavy call per tick: without the tick's budget no step is taken (neither the creation nor the dress), and the
    // creation never shares a tick with the dress.
    {World* ww=w.get();OwnBody o2(api,[](const std::string&){});Anchor q=porter;q.entity=0xcc0;auto c0=ww->creates,d0=*dressed;
     for(unsigned i=0;i<5;++i)CHECK(o2.tick(q,false,true,false)==0&&!o2.heavy());
     CHECK(ww->creates==c0);
     CHECK(o2.tick(q)==0&&ww->creates==c0+1&&*dressed==d0&&o2.heavy());
     CHECK(o2.tick(q,false,true,false)==0&&*dressed==d0&&!o2.heavy());
     CHECK(o2.tick(q)!=0&&*dressed==d0+1&&ww->creates==c0+1&&o2.heavy());}
}
// A made body (0xb000) and the resident double (0xa000) in fake memory; the double wears the 52-part art-parts resource
// 0xa400, which its model resource 0xa200 builds; the made body wears its entity resource's one-part 0xb400.
struct Wardrobe {
    fakemem::Fake f;uint64_t B=f.base,art=B+0x1f40;unsigned setModels=0,applies=0;
    void component(size_t at,uint64_t vt,size_t owner,uint64_t resource){f.put<uint64_t>(at,vt);f.put<uint64_t>(at+0x48,B+owner);f.put<uint64_t>(at+0x30,resource);}
    void list(size_t entity,size_t at,std::vector<size_t> items){f.put<uint32_t>(entity+0x90,uint32_t(items.size()));f.put<uint64_t>(entity+0x98,B+at);
        for(size_t i=0;i<items.size();++i)f.put<uint64_t>(at+8*i,B+items[i]);}
    void artParts(size_t at,size_t owner,size_t resource,uint32_t parts,size_t array){component(at,art,owner,B+resource);f.put<uint32_t>(at+0x100,parts);f.put<uint64_t>(at+0x108,B+array);}
    Wardrobe(){
        component(0xa100,B+0x1f50,0xa000,B+0xa200);f.put<uint64_t>(0xa200+0x30,B+0xa400);            // double: model -> model resource -> 52 parts
        artParts(0xa300,0xa000,0xa400,52,0xa600);f.put<uint64_t>(0xa000+0xb8,B+0xa100);f.put<uint64_t>(0xa000+0x180,B+0xa300);
        list(0xa000,0xa900,{0xa100,0xa300});
        for(unsigned i=0;i<52;++i)f.put<uint64_t>(0xa600+8*i,B+0xa800+0x40*(i==20));
        f.data[0xa840+0x2c]=0x0d;
        f.put<uint64_t>(0xa400+0xe0,B+0xa500);f.put<int32_t>(0xa400+0xec,3);                        // name map {used, hash, index}
        f.put<uint32_t>(0xa500,0);f.put<uint32_t>(0xa50c,1);f.put<uint32_t>(0xa510,0x11111111);f.put<uint32_t>(0xa514,7);
        f.put<uint32_t>(0xa518,1);f.put<uint32_t>(0xa51c,0x2020abcd);f.put<uint32_t>(0xa520,20);
        f.put<uint32_t>(0xa500+8,20);                                                                // an unused slot naming 20: ignored
        component(0xb100,B+0x1f50,0xb000,B+0xb200);artParts(0xb300,0xb000,0xb400,1,0xb680);             // made body
        f.put<uint64_t>(0xb000+0xb8,B+0xb100);f.put<uint64_t>(0xb000+0x180,B+0xb300);list(0xb000,0xb800,{0xb100,0xb300});
    }
    // The engine's SetModel as read statically: old ArtPartsData and model removed, a new model and an ArtPartsData built
    // from ModelResource+30 attached and cached at +b8 / +180.
    ModelSwapCalls calls(){
        ModelSwapCalls c;
        c.setModel=[this](uint64_t body,uint64_t model){CHECK(body==B+0xb000);++setModels;uint64_t builds=0;std::memcpy(&builds,f.data.data()+(model-B)+0x30,8);
            component(0xb500,B+0x1f50,0xb000,model);f.put<uint64_t>(0xb000+0xb8,B+0xb500);
            artParts(0xb600,0xb000,builds-B,builds==B+0xa400?52:1,0xa600);f.put<uint64_t>(0xb000+0x180,B+0xb600);list(0xb000,0xb800,{0xb500,0xb600});};
        c.apply=[this](uint64_t body,uint64_t resource){CHECK(body==B+0xb000&&resource==B+0xa400);++applies;
            artParts(0xb700,0xb000,0xa400,52,0xa600);list(0xb000,0xb800,{0xb500,0xb600,0xb700});};
        return c;
    }
    bool dress(unsigned mask,std::vector<std::string>* rows=nullptr){auto s=f.sampler();
        return dressByModel(s,B+0xb000,B+0xa000,art,mask,calls(),[rows](const std::string& r){if(rows)rows->push_back(r);});}
    // The engine's in-place replacement 235d320 as read statically: the primary ArtPartsData is replaced by one built from
    // the resource and cached at +180; the model component stays. keepOld: a broken engine that adds instead.
    unsigned inPlaces=0;bool keepOld=false;
    bool inPlace(std::vector<std::string>* rows=nullptr,uint64_t body=0,uint64_t resident=0,uint64_t porter=0){auto s=f.sampler();
        return dressInPlace(s,body?body:B+0xb000,resident?resident:B+0xa000,art,[this](uint64_t b,uint64_t resource){
            CHECK(b==B+0xb000);++inPlaces;artParts(0xb600,0xb000,resource-B,resource==B+0xa400?52:1,0xa600);f.put<uint64_t>(0xb000+0x180,B+0xb600);
            if(keepOld)list(0xb000,0xb800,{0xb100,0xb300,0xb600});else list(0xb000,0xb800,{0xb100,0xb600});},
            [rows](const std::string& r){if(rows)rows->push_back(r);},porter);}
};
// Mask 0x80: as live, the double's model resource builds the one-part art parts (the body's) while the double wears the
// 52-part ones that the porter's streaming control gave it.
void inPlaceSwap(){
    {Wardrobe w;w.f.put<uint64_t>(0xa200+0x30,w.B+0xb400);auto s=w.f.sampler();
     auto p=planArtPartsSwap(s,w.B+0xb000,w.B+0xa000,w.art);CHECK(p.wanted==w.B+0xa400&&p.wears==w.B+0xb400);
     std::vector<std::string> rows;CHECK(w.inPlace(&rows)&&w.inPlaces==1);
     auto t=w.f.sampler();CHECK(dressedLike(t,w.B+0xb000,w.art,w.B+0xa400));
     auto made=describeBody(t,"made",w.B+0xb000,w.art);CHECK(made.find("parts 52")!=std::string::npos&&made.find("parts 1\n")==std::string::npos);
     CHECK(!rows.empty()&&rows.back().find("dressed like the double")!=std::string::npos);
     // Once dressed, a repeat calls nothing.
     CHECK(!w.inPlace()&&w.inPlaces==1);}
    // The double not dressed yet (it wears the made body's one-part set, live after a load): the porter's set is used.
    {Wardrobe w;w.f.put<uint64_t>(0xa300+0x30,w.B+0xb400);
     w.artParts(0xd300,0xd000,0xa400,52,0xa600);w.f.put<uint64_t>(0xd000+0x180,w.B+0xd300);w.list(0xd000,0xd800,{0xd300});
     CHECK(!w.inPlace()&&w.inPlaces==0);                                      // without the porter: refused as before
     std::vector<std::string> rows;CHECK(w.inPlace(&rows,0,0,w.B+0xd000)&&w.inPlaces==1);
     auto t=w.f.sampler();CHECK(dressedLike(t,w.B+0xb000,w.art,w.B+0xa400));
     bool said=false;for(auto& r:rows)said|=r.find("using the porter's art parts")!=std::string::npos;CHECK(said);}
    // A body that already carries a second ArtPartsData (mask 8's apply): refused, nothing called.
    {Wardrobe w;w.artParts(0xb700,0xb000,0xa400,52,0xa600);w.list(0xb000,0xb800,{0xb100,0xb300,0xb700});
     std::vector<std::string> rows;CHECK(!w.inPlace(&rows)&&w.inPlaces==0);CHECK(!rows.empty()&&rows.back().find("more than one")!=std::string::npos);}
    // The double's art parts not its own, or no double, or the double itself: refused.
    {Wardrobe w;w.f.put<uint64_t>(0xa300+0x48,w.B+0xb000);CHECK(!w.inPlace()&&w.inPlaces==0);}
    {Wardrobe w;CHECK(!w.inPlace(nullptr,0,0x1)&&w.inPlaces==0);CHECK(!w.inPlace(nullptr,w.B+0xb000,w.B+0xb000)&&w.inPlaces==0);}
    // The body's primary ArtPartsData not its own: refused.
    {Wardrobe w;w.f.put<uint64_t>(0xb300+0x48,w.B+0xa000);CHECK(!w.inPlace()&&w.inPlaces==0);}
    // An engine that adds instead of replacing is not reported as dressed.
    {Wardrobe w;w.keepOld=true;CHECK(!w.inPlace()&&w.inPlaces==1);}
    // The entity the streaming control dresses: global -> object, object+30 -> entity+20.
    {Wardrobe w;auto s=w.f.sampler();CHECK(readStreamingDouble(s,w.B+0xc000)==0);
     w.f.put<uint64_t>(0xc000,w.B+0xc100);auto t=w.f.sampler();CHECK(readStreamingDouble(t,w.B+0xc000)==0);
     w.f.put<uint64_t>(0xc100+0x30,w.B+0xa020);auto u=w.f.sampler();CHECK(readStreamingDouble(u,w.B+0xc000)==w.B+0xa000);
     CHECK(readStreamingDouble(u,w.B+0xfffff0)==0);}
}
// The porter's boots on a made body (Boots): a copy of his boots entity hung on the body, its boots states kept equal to
// his, shown with the body, dressed like his boots, removed with the body only when the mod removes it.
struct BootsWorld {
    uint64_t source=0x5000,next=0x7000;std::map<uint64_t,BootsStates> states;std::map<uint64_t,uint64_t> wears,parentOf;
    std::map<uint64_t,bool> visible,alive;bool shownBody=false,refuse=false,stuckStates=false;unsigned makes=0,removes=0,dresses=0,sets=0,shows=0;
    std::vector<std::string> rows;
    BootsWorld(){states[source]={3,4,4};wears[source]=0x900;}
    BootsApi api(){BootsApi a;
        a.source=[this](uint64_t porter){CHECK(porter==0x100);return source;};
        a.make=[this](uint64_t src,uint64_t body){CHECK(src==source);++makes;if(refuse)return uint64_t(0);uint64_t e=next;next+=0x100;
            alive[e]=true;states[e]={0,0,0};wears[e]=0x900;parentOf[e]=body;visible[e]=true;return e;};
        a.alive=[this](uint64_t e){return alive.count(e)&&alive[e];};
        a.remove=[this](uint64_t e){CHECK(alive[e]);alive[e]=false;++removes;};
        a.visible=[this](uint64_t e,bool on){CHECK(alive[e]);visible[e]=on;++shows;};
        a.shown=[this](uint64_t){return std::optional<bool>{shownBody};};
        a.states=[this](uint64_t e){if(!states.count(e))return std::optional<BootsStates>{};return std::optional<BootsStates>{states[e]};};
        a.setStates=[this](uint64_t e,const BootsStates& st){CHECK(alive[e]);++sets;if(!stuckStates)states[e]=st;return true;};
        a.wears=[this](uint64_t e){return wears.count(e)?wears[e]:uint64_t(0);};
        a.dress=[this](uint64_t e,uint64_t r){CHECK(alive[e]);++dresses;wears[e]=r;};
        return a;}
    Boots make(){return Boots(api(),[this](const std::string& r){rows.push_back(r);});}
    bool said(const char* text) const {for(auto& r:rows)if(r.find(text)!=std::string::npos)return true;return false;}
};
void bootsOnBody(){
    {BootsWorld w;auto b=w.make();
     CHECK(b.tick(0x9000,0x100));uint64_t c=b.copy();
     CHECK(c&&w.makes==1&&w.parentOf[c]==0x9000&&w.states[c]==(BootsStates{3,4,4})&&!w.visible[c]&&w.dresses==0);   // hidden like the parked body
     CHECK(w.said("is on the body")&&w.said("states (3 4 4)"));
     auto sets=w.sets;CHECK(b.tick(0x9000,0x100)&&w.makes==1&&w.sets==sets);                                         // nothing more to do
     w.shownBody=true;CHECK(b.tick(0x9000,0x100)&&w.visible[c]);                                                     // shown with the body
     w.shownBody=false;CHECK(b.tick(0x9000,0x100)&&!w.visible[c]);
     auto shows=w.shows;for(unsigned i=0;i<5;++i)b.tick(0x9000,0x100);CHECK(w.shows==shows);                          // only on a change
     // The porter's boots wear out (other states): followed; said again only for new states.
     w.states[w.source]={3,1,4};CHECK(b.tick(0x9000,0x100)&&w.states[c]==(BootsStates{3,1,4})&&w.said("states (3 1 4)"));
     // The porter's boots set changes: the copy is dressed like it, once, at most MaxDresses times.
     w.wears[w.source]=0x980;CHECK(b.tick(0x9000,0x100)&&w.wears[c]==0x980&&w.dresses==1);CHECK(b.tick(0x9000,0x100)&&w.dresses==1);
     for(unsigned i=0;i<Boots::MaxDresses+3;++i){w.wears[w.source]=0xa00+i;b.tick(0x9000,0x100);}CHECK(w.dresses==Boots::MaxDresses);
     // The mod removes the body: the copy goes first.
     b.drop();CHECK(!w.alive[c]&&w.removes==1&&b.copy()==0);}
    // Another body (the old one went with its world): the old copy is forgotten, not removed; the new body gets its own.
    {BootsWorld w;auto b=w.make();b.tick(0x9000,0x100);uint64_t c=b.copy();
     CHECK(b.tick(0x9100,0x100)&&b.copy()!=c&&w.removes==0&&w.parentOf[b.copy()]==0x9100);}
    // The copy disappears (the game removed it): a new one is made.
    {BootsWorld w;auto b=w.make();b.tick(0x9000,0x100);uint64_t c=b.copy();w.alive[c]=false;
     CHECK(b.tick(0x9000,0x100)&&b.copy()!=c&&w.makes==2&&w.said("the copy is gone"));}
    // No boots on the porter, or the copy refused: false, nothing kept.
    {BootsWorld w;w.source=0;auto b=w.make();CHECK(!b.tick(0x9000,0x100)&&w.makes==0);}
    {BootsWorld w;w.refuse=true;auto b=w.make();CHECK(!b.tick(0x9000,0x100)&&b.copy()==0&&w.said("refused"));}
    // States that do not take: not done.
    {BootsWorld w;w.stuckStates=true;auto b=w.make();CHECK(!b.tick(0x9000,0x100));}
    // No body: nothing.
    {BootsWorld w;auto b=w.make();CHECK(!b.tick(0,0x100)&&w.makes==0);}
    // OwnBody: tried two ticks after the body is made, then every BootsEveryTicks until it works, then every tick; a new body
    // starts over; a body that never gets them is given up after MaxBootsTries, said once; dropBoots before the mod removes it.
    {uint64_t made=0;unsigned creates=0,drops=0;auto ok=std::make_shared<bool>(false);std::vector<uint64_t> asked;
     OwnBodyApi api;api.resource=[](uint64_t){return uint64_t(0x500);};api.create=[&](uint64_t,const Transform&){return made=0x9000+ ++creates;};
     api.alive=[&](uint64_t b){return b==made;};api.park=[](uint64_t){};api.remove=[&](uint64_t b){CHECK(drops&&b==made);made=0;};api.dress=[](uint64_t){return true;};
     api.boots=[&,ok](uint64_t b,uint64_t porter){CHECK(b==made&&porter==0x100);asked.push_back(b);return *ok;};
     api.dropBoots=[&](uint64_t b){CHECK(b==made);++drops;};
     std::vector<std::string> rows;OwnBody o(api,[&](const std::string& r){rows.push_back(r);});
     Anchor porter;porter.entity=0x100;porter.pose.available=porter.pose.coherent=true;porter.pose.rotation={1,0,0,0,1,0,0,0,1};
     CHECK(make2(o,porter)==0x9001&&asked.empty());
     o.tick(porter);CHECK(asked.empty()&&!o.heavy());          // the tick after the dress is left to the caller's acquire
     o.tick(porter);CHECK(asked.size()==1&&o.heavy());
     o.tick(porter,false,true,false);CHECK(asked.size()==1);   // without the tick's budget no try (nor a paced tick)
     for(unsigned i=0;i+1<OwnBody::BootsEveryTicks;++i)o.tick(porter);CHECK(asked.size()==1);
     o.tick(porter);CHECK(asked.size()==2);
     *ok=true;for(unsigned i=0;i<OwnBody::BootsEveryTicks;++i)o.tick(porter);CHECK(asked.size()==3);
     for(unsigned i=0;i<10;++i)o.tick(porter);CHECK(asked.size()==13);                                // on: followed every tick
     // An event takes the copy off once, while its set is still loaded; nothing is asked during it or until play has settled.
     for(unsigned i=0;i<OwnBody::BootsEveryTicks+1;++i)CHECK(o.tick(porter,true)==made);
     CHECK(asked.size()==13&&drops==1);
     for(unsigned i=0;i<OwnBody::EventSettleTicks;++i)o.tick(porter);CHECK(asked.size()==13&&drops==1);
     o.tick(porter);CHECK(asked.size()==14);                                                           // then a new copy at once
     o.tick(porter);CHECK(asked.size()==15);                                                           // on again: followed every tick
     *ok=false;for(unsigned i=0;i<(OwnBody::MaxBootsTries+3)*OwnBody::BootsEveryTicks;++i)o.tick(porter);  // a booted body is never given up
     CHECK(asked.size()==15+(OwnBody::MaxBootsTries+3)*OwnBody::BootsEveryTicks);
     made=0;asked.clear();CHECK(make2(o,porter)==0x9002&&asked.empty());o.tick(porter);o.tick(porter);CHECK(asked.size()==1);   // lost: a new body, asked as the first
     for(unsigned i=0;i<(OwnBody::MaxBootsTries+3)*OwnBody::BootsEveryTicks;++i)o.tick(porter);
     CHECK(asked.size()==OwnBody::MaxBootsTries);
     unsigned gave=0;for(auto& r:rows)gave+=r.find("given up")!=std::string::npos;CHECK(gave==1);
     o.remove();CHECK(drops==2&&made==0);
     // Without the hook nothing changes.
     OwnBodyApi bare=api;bare.boots=nullptr;bare.dropBoots=nullptr;bare.remove=[](uint64_t){};OwnBody n(bare,[](const std::string&){});CHECK(make2(n,porter)!=0);}
}
void modelSwap(){
    {Wardrobe w;auto s=w.f.sampler();
     auto p=planModelSwap(s,w.B+0xb000,w.B+0xa000,w.art,true);CHECK(p.model==w.B+0xa200&&p.builds==w.B+0xa400&&p.wanted==w.B+0xa400);
     CHECK(!dressedLike(s,w.B+0xb000,w.art,w.B+0xa400));CHECK(dressedLike(s,w.B+0xa000,w.art,w.B+0xa400));
     CHECK(!planModelSwap(s,w.B+0xa000,w.B+0xa000,w.art,true).model);                                // the double itself: no
     CHECK(!planModelSwap(s,w.B+0xb000,0,w.art,true).model);}
    // 0x10: one SetModel, never an apply; the body ends with one ArtPartsData, the double's.
    {Wardrobe w;std::vector<std::string> rows;CHECK(w.dress(DressModelExact,&rows)&&w.setModels==1&&w.applies==0);
     auto s=w.f.sampler();CHECK(dressedLike(s,w.B+0xb000,w.art,w.B+0xa400));CHECK(!rows.empty()&&rows.back().find("dressed like the double")!=std::string::npos);}
    // 0x10 when the double's model builds other art parts than it wears: nothing called.
    {Wardrobe w;w.f.put<uint64_t>(0xa200+0x30,w.B+0xb400);CHECK(!w.dress(DressModelExact)&&w.setModels==0&&w.applies==0);
     auto s=w.f.sampler();CHECK(planModelSwap(s,w.B+0xb000,w.B+0xa000,w.art,false).model==w.B+0xa200);}
    // The double's model must be its own: a foreign model component refuses.
    {Wardrobe w;w.f.put<uint64_t>(0xa100+0x48,w.B+0xb000);CHECK(!w.dress(DressModelExact)&&w.setModels==0);
     CHECK(!w.dress(DressModelThenApply)&&w.setModels==0);}
    // The double's model builds no art parts: refused in both modes.
    {Wardrobe w;w.f.put<uint64_t>(0xa200+0x30,0);CHECK(!w.dress(DressModelThenApply)&&w.setModels==0&&w.applies==0);}
    // 0x20 when the swap already dresses the body: no apply (a second same-resource apply would remove the swap's
    // ArtPartsData with the plain removal that hangs).
    {Wardrobe w;CHECK(w.dress(DressModelThenApply)&&w.setModels==1&&w.applies==0);}
    // 0x20 when the model builds other art parts: swap, then apply; two ArtPartsData remain, so not dressed like the double.
    {Wardrobe w;w.f.put<uint64_t>(0xa200+0x30,w.B+0xb400);CHECK(!w.dress(DressModelThenApply)&&w.setModels==1&&w.applies==1);}
    // Both bits: the exact rule wins.
    {Wardrobe w;w.f.put<uint64_t>(0xa200+0x30,w.B+0xb400);CHECK(!w.dress(DressModelExact|DressModelThenApply)&&w.setModels==0&&w.applies==0);}
    // dressedLike: the double's ArtPartsData cached at +180 but the one-part one still attached (mask 8 then a removal
    // that did not happen): not dressed.
    {Wardrobe w;w.artParts(0xb600,0xb000,0xa400,52,0xa600);w.f.put<uint64_t>(0xb000+0x180,w.B+0xb600);w.list(0xb000,0xb800,{0xb100,0xb300,0xb600});
     auto s=w.f.sampler();CHECK(!dressedLike(s,w.B+0xb000,w.art,w.B+0xa400));
     w.list(0xb000,0xb800,{0xb100,0xb600});auto t=w.f.sampler();CHECK(dressedLike(t,w.B+0xb000,w.art,w.B+0xa400));
     w.f.put<uint64_t>(0xb600+0x48,w.B+0xa000);auto u=w.f.sampler();CHECK(!dressedLike(u,w.B+0xb000,w.art,w.B+0xa400));}   // not its own
}
void bodyReport(){
    Wardrobe w;auto s=w.f.sampler();auto text=describeBody(s,"double",w.B+0xa000,w.art);
    CHECK(text.find("components 2")!=std::string::npos&&text.find("parts 52")!=std::string::npos);
    CHECK(text.find("part20 state 0xd")!=std::string::npos&&text.find("part20 hash 0x2020abcd")!=std::string::npos);
    CHECK(text.find("vtable +0x1f40")!=std::string::npos&&text.find("foreign")==std::string::npos);
    w.f.put<uint64_t>(0xa100+0x48,w.B+0xb000);auto t=w.f.sampler();CHECK(describeBody(t,"double",w.B+0xa000,w.art).find("foreign")!=std::string::npos);
    auto made=describeBody(s,"made",w.B+0xb000,w.art);CHECK(made.find("parts 1")!=std::string::npos&&made.find("part20")==std::string::npos);
    CHECK(describeBody(s,"none",0,w.art).find("unreadable")!=std::string::npos);
}
void privateRoom(){
    Scene s;auto d=s.make();
    CHECK(!d.gameUsesDouble(s.anchor.entity));                                       // parked: no
    s.flags&=~FlagSleeping;CHECK(d.gameUsesDouble(s.anchor.entity));                 // woken by the game: yes
    s.flags|=FlagSleeping;d.enable();auto t=at(5);d.tick(true,&t);CHECK(!d.gameUsesDouble(s.anchor.entity));   // ours
    s.pose.position[0]=40;auto u=at(6);d.tick(true,&u);CHECK(d.stage()==Double::Stage::Yielded&&d.gameUsesDouble(s.anchor.entity));
    Scene z;z.flags&=~FlagSleeping;auto e=z.make();CHECK(!e.gameUsesDouble(0));         // no porter: nothing to say
}
void busy(){
    Scene s;s.flags|=FlagVisible;auto d=s.make();d.enable();auto t=at(5);
    d.tick(true,&t);CHECK(s.calls.empty()&&d.stage()==Double::Stage::Parked);  // the game is showing it: hands off
    Scene a;a.flags&=~FlagSleeping;auto e=a.make();e.enable();e.tick(true,&t);CHECK(a.calls.empty());
    Scene b;b.found=0;auto f=b.make();f.enable();f.tick(true,&t);CHECK(b.calls.empty());
}
void yields(bool move){
    Scene s;auto d=s.make();d.enable();auto t=at(5);d.tick(true,&t);
    if(move)s.pose.position[0]=40;else s.flags|=FlagSleeping;     // the game uses its double
    auto u=at(6);d.tick(true,&u);d.tick(true,&u);CHECK(s.calls.size()==3&&d.stage()==Double::Stage::Yielded&&s.events.size()>=2);
    CHECK(s.mover.position[0]==0&&s.mover.position[1]==0);   // the mover is back at the resting transform
    d.tick(true,nullptr);CHECK(s.calls.size()==3);
    s.flags=(s.flags|FlagSleeping)&~FlagVisible;d.tick(true,&u);CHECK(d.stage()==Double::Stage::Parked&&s.calls.size()==3);
    d.tick(true,&u);CHECK(d.stage()==Double::Stage::Driving&&s.calls.size()==6);
}
void ownBodyRetry(){
    struct World{uint64_t made=0;unsigned creates=0;bool refuse=true;};
    auto w=std::make_shared<World>();
    OwnBodyApi api;api.resource=[](uint64_t){return uint64_t(0x500);};
    api.create=[w](uint64_t,const Transform&){++w->creates;if(w->refuse)return uint64_t(0);return w->made=0x9000+w->creates;};
    api.alive=[w](uint64_t b){return b==w->made;};api.park=[](uint64_t){};api.remove=[](uint64_t){};api.dress=[](uint64_t){return true;};
    std::vector<std::string> rows;OwnBody o(api,[&](const std::string& r){rows.push_back(r);});
    auto count=[&](const char* part){unsigned n=0;for(auto& r:rows)if(r.find(part)!=std::string::npos)++n;return n;};
    Anchor porter;porter.entity=0x100;porter.pose.available=true;porter.pose.coherent=true;porter.pose.rotation={1,0,0,0,1,0,0,0,1};
    for(unsigned i=0;i<OwnBody::MaxFailures;++i)o.tick(porter);
    CHECK(o.exhausted()&&w->creates==OwnBody::MaxFailures&&count("giving up for now")==1&&count("trying again in 5 s")==1);
    // 5 s of played ticks, then one more try; refused again: the wait is 30 s
    unsigned base=w->creates;
    for(unsigned i=0;i<99;++i)o.tick(porter);CHECK(w->creates==base);
    o.tick(porter);CHECK(w->creates==base+1&&o.exhausted()&&count("trying again in 30 s")==1&&count("trying to make the body again")==1);
    // a game event or a pause (no tick) does not count
    for(unsigned i=0;i<2000;++i)o.tick(porter,true);CHECK(w->creates==base+1);
    for(unsigned i=0;i<OwnBody::EventSettleTicks+590;++i)o.tick(porter);CHECK(w->creates==base+1);
    for(unsigned i=0;i<20;++i)o.tick(porter);CHECK(w->creates==base+2);
    // the same porter reloaded: retryNow, the next tick tries
    o.retryNow();o.tick(porter);CHECK(w->creates==base+3);
    // it works: said once, and the body is made
    w->refuse=false;o.retryNow();
    // refused ones wait (the retry above was refused: waiting again), so the reload is what lets it through
    o.tick(porter);CHECK(count("works again")==1);auto b=o.tick(porter);CHECK(b!=0&&!o.exhausted()&&count("works again")==1);
    // a new world forgets the waits: asked at once when its porter has settled
    w->refuse=true;OwnBody p(api,[&](const std::string& r){rows.push_back(r);});Anchor q=porter;q.entity=0x300;
    for(unsigned i=0;i<20;++i)p.tick(q);CHECK(p.exhausted());
    q.entity=0x340;auto before=w->creates;for(unsigned i=0;i<OwnBody::EventSettleTicks+2;++i)p.tick(q);CHECK(w->creates>=before+1&&p.refusals()>=OwnBody::MaxFailures);
    // lab: forced refusals do not ask the game
    {OwnBody f(api,[&](const std::string&){});w->refuse=false;f.forceRefuse(OwnBody::MaxFailures);auto c=w->creates;for(unsigned i=0;i<8;++i)f.tick(porter);CHECK(f.exhausted()&&w->creates==c&&f.refusals()==OwnBody::MaxFailures);}
}
void releasedByGame(){
    // The game hides the double while we hold it and the partner leaves: nothing is called on the double except the
    // restores, and the mover target goes back to rest.
    Scene s;auto d=s.make();d.enable();auto t=at(5);d.tick(true,&t);s.flags|=FlagSleeping;s.flags&=~FlagVisible;
    d.tick(true,nullptr);CHECK(s.mover.position[0]==0&&d.stage()==Double::Stage::Parked&&s.calls.size()==3);
}
void transient(){
    // One unreadable pose with the same porter: no forget, no calls; the double keeps being driven afterwards.
    Scene s;auto d=s.make();d.enable();auto t=at(5);d.tick(true,&t);
    s.anchor.pose.available=false;auto u=at(6);d.tick(true,&u);CHECK(s.calls.size()==3&&d.stage()==Double::Stage::Driving&&!s.last("world_changed"));
    s.anchor.pose.available=true;d.tick(true,&u);CHECK(d.stage()==Double::Stage::Driving&&s.mover.position[0]==6);
    s.anchor.pose.available=false;d.tick(true,nullptr);CHECK(d.stage()==Double::Stage::Driving&&s.calls.size()==3);   // release waits for a readable pose
    s.anchor.pose.available=true;s.frame();d.tick(true,nullptr);CHECK(d.stage()==Double::Stage::Parked&&s.calls.back()=="sleep");
}
void identity(){
    Scene s;auto d=s.make();d.enable();auto t=at(5);d.tick(true,&t);
    s.found=0x7100;d.tick(true,&t);CHECK(s.calls.size()==3&&d.stage()==Double::Stage::Parked&&s.last("double_changed"));
    Scene w;auto e=w.make();e.enable();e.tick(true,&t);
    w.anchor.entity=0x2000;w.found=0x7000;e.tick(true,&t);CHECK(w.calls.size()==3&&w.last("world_changed"));
    e.tick(true,nullptr);CHECK(w.calls.size()==3);
}
void unconfirmed(){
    Scene s;s.ignoreWake=true;auto d=s.make();d.enable();auto t=at(5);d.tick(true,&t);
    CHECK((s.calls==Calls{"place","show","wake","place","hide","sleep"}));CHECK(d.stage()==Double::Stage::Failed&&!(s.flags&FlagVisible));
    d.tick(true,&t);d.tick(true,nullptr);CHECK(s.calls.size()==6);
    // The game stops following the mover target (it took the double): the next tick yields with no further calls.
    Scene p;auto e=p.make();e.enable();e.tick(true,&t);auto u=at(9);e.tick(true,&u);e.tick(true,&u);
    CHECK(e.stage()==Double::Stage::Yielded&&p.calls.size()==3);
    Scene l;l.alterLocal=true;auto f=l.make();f.enable();bool threw=false;try{f.tick(true,&t);}catch(const std::exception&){threw=true;}
    CHECK(threw&&f.stage()==Double::Stage::Failed);
}
// A failed placement is tried again: growing waits of played ticks, at once in a new world, never on a double the game has.
void failedRetry(){
    auto lines=[](Scene& s,std::vector<std::string>& say,Double& d){d.say([&say](const std::string& r){say.push_back(r);});(void)s;};
    auto has=[](const std::vector<std::string>& v,const char* part){for(auto& r:v)if(r.find(part)!=std::string::npos)return true;return false;};
    auto t=at(5);
    {   // 5 s (100 ticks), then 30 s: each failure said once with its wait, the recovery said once
        Scene s;s.ignoreWake=true;auto d=s.make();std::vector<std::string> say;lines(s,say,d);d.enable();
        d.tick(true,&t);CHECK(d.stage()==Double::Stage::Failed&&d.failures()==1&&say.size()==1&&has(say,"trying again in 5 s")&&has(say,"acquire_unconfirmed"));
        for(unsigned i=0;i<98;++i)d.tick(true,&t);CHECK(d.stage()==Double::Stage::Failed&&say.size()==1);   // no retry, no repeat
        d.tick(true,&t);CHECK(d.stage()==Double::Stage::Failed);                                              // the 99th tick: still waiting
        d.tick(true,&t);CHECK(d.stage()==Double::Stage::Parked&&s.last("failed_retry"));                    // the 100th: due, back to parked
        d.tick(true,&t);CHECK(d.stage()==Double::Stage::Failed&&d.failures()==2&&has(say,"trying again in 30 s"));   // the retry fails too: longer wait
        for(unsigned i=0;i<599;++i)d.tick(true,&t);CHECK(d.stage()==Double::Stage::Failed);d.tick(true,&t);CHECK(d.stage()==Double::Stage::Parked);
        s.ignoreWake=false;d.tick(true,&t);CHECK(d.stage()==Double::Stage::Driving&&say.size()==3&&has(say,"works again"));   // recovered, once
        d.tick(true,&t);s.frame();CHECK(say.size()==3);
        s.ignoreWake=true;d.tick(true,nullptr);   // and the next failure is a first one again
    }
    {   // a pause or a load is not played time: ticks that do not reach the porter do not count
        Scene s;s.ignoreWake=true;auto d=s.make();d.enable();d.tick(true,&t);
        for(unsigned i=0;i<500;++i)d.tick(false,&t);                      // not permitted (the game is paused)
        s.anchor.pose.available=false;for(unsigned i=0;i<500;++i)d.tick(true,&t);   // porter unreadable (a load)
        s.anchor.pose.available=true;for(unsigned i=0;i<98;++i)d.tick(true,&t);CHECK(d.stage()==Double::Stage::Failed);
        d.tick(true,&t);d.tick(true,&t);CHECK(d.stage()==Double::Stage::Parked);
    }
    {   // a new world: at once, the old double is not touched
        Scene s;s.ignoreWake=true;auto d=s.make();std::vector<std::string> say;lines(s,say,d);d.enable();d.tick(true,&t);CHECK(d.stage()==Double::Stage::Failed);
        auto calls=s.calls.size();s.anchor.entity=0x2000;s.found=0x7000;s.ignoreWake=false;
        d.tick(true,&t);CHECK(d.stage()==Double::Stage::Parked&&s.calls.size()==calls&&s.last("failed_new_world")&&has(say,"new world"));
        d.tick(true,&t);CHECK(d.stage()==Double::Stage::Driving);
    }
    {   // the same porter after a reload: retryNow runs the wait out, the next tick tries
        Scene s;s.ignoreWake=true;auto d=s.make();d.enable();d.tick(true,&t);d.retryNow();d.tick(true,&t);CHECK(d.stage()==Double::Stage::Parked);
    }
    {   // after an exception the double may be anywhere: awake and shown (the game has it) is never forced, parked is taken again
        for(int game=0;game<2;++game){
            Scene s;s.alterLocal=true;auto d=s.make();d.enable();bool threw=false;try{d.tick(true,&t);}catch(const std::exception&){threw=true;}
            CHECK(threw&&d.stage()==Double::Stage::Failed);s.alterLocal=false;s.anchor.entity=0x1000;
            if(game)s.flags=FlagSleeping|0x551;else s.flags=(s.flags|FlagVisible)&~FlagSleeping;
            auto calls=s.calls.size();d.retryNow();d.tick(true,&t);
            CHECK(d.stage()==(game?Double::Stage::Parked:Double::Stage::Yielded)&&s.calls.size()==calls);
        }
    }
    {   // lab: a forced failure of a body that is driven, then the same recovery
        Scene s;auto d=s.make();std::vector<std::string> say;lines(s,say,d);d.enable();d.tick(true,&t);CHECK(d.stage()==Double::Stage::Driving);
        d.forceFail(1);d.tick(true,&t);CHECK(d.stage()==Double::Stage::Failed&&d.failures()==1&&s.last("failed")==false&&(s.flags&FlagSleeping)&&!(s.flags&FlagVisible));
        for(unsigned i=0;i<100;++i)d.tick(true,&t);d.tick(true,&t);CHECK(d.stage()==Double::Stage::Driving&&has(say,"works again"));
    }
}
void tree(){
    // player 0x6000 -> other child 0x6800, camera 0x9000 -> camera 0x9400, double 0x9800
    auto build=[](fakemem::Fake& f){auto B=f.base;
        auto link=[&](size_t e,uint64_t vt,uint64_t parent,uint64_t first,uint64_t next){f.put<uint64_t>(e,vt);f.put<uint64_t>(e+0x70,parent);f.put<uint64_t>(e+0x78,first);f.put<uint64_t>(e+0x80,next);};
        f.put<uint64_t>(0x6078,B+0x6800);link(0x6800,B+0x1f00,B+0x6000,0,B+0x9000);
        link(0x9000,B+0x1f10,B+0x6000,B+0x9400,0);link(0x9400,B+0x1f10,B+0x9000,0,B+0x9800);link(0x9800,B+0x1f20,B+0x9000,0,0);};
    fakemem::Fake f;build(f);auto s=f.sampler();auto B=f.base;
    CHECK(findDouble(s,B+0x6000,B+0x1f10,B+0x1f20)==B+0x9800);
    CHECK(findDouble(s,B+0x6000,B+0x1f10,B+0x1f30)==0);
    {fakemem::Fake g;build(g);g.put<uint64_t>(0x9870,B+0x6000);auto t=g.sampler();CHECK(findDouble(t,B+0x6000,B+0x1f10,B+0x1f20)==0);}   // disowned
    {fakemem::Fake g;build(g);g.put<uint64_t>(0x9880,B+0xa000);g.put<uint64_t>(0xa000,B+0x1f20);g.put<uint64_t>(0xa070,B+0x9000);auto t=g.sampler();
        CHECK(findDouble(t,B+0x6000,B+0x1f10,B+0x1f20)==0);}                                                                          // two doubles
    {fakemem::Fake g;build(g);g.put<uint64_t>(0x9880,B+0x9400);auto t=g.sampler();CHECK(findDouble(t,B+0x6000,B+0x1f10,B+0x1f20)==0);} // sibling loop
    {fakemem::Fake g;build(g);g.put<uint64_t>(0x9000,B+0x1f00);auto t=g.sampler();CHECK(findDouble(t,B+0x6000,B+0x1f10,B+0x1f20)==0);} // no camera
}
void ownParts(){
    // The Double: hidden while parked or hidden, shown with the body, and a body the game is using is left alone.
    {Scene s;std::vector<int> log;auto a=s.api();a.parts=[&](uint64_t e,bool show){CHECK(e==s.twin);log.push_back(show);};
     Double d(a,[](const std::string&){});d.enable();
     d.tick(true,nullptr,0,0,true);CHECK((log==std::vector<int>{0}));
     s.flags|=FlagVisible;d.tick(true,nullptr,0,0,true);CHECK(log.size()==1);s.flags&=~FlagVisible;   // not parked: not ours
     auto t=at(5);log.clear();d.tick(true,&t);CHECK(d.stage()==Double::Stage::Driving&&(log==std::vector<int>{1}));
     log.clear();d.tick(true,nullptr,0,0,true);CHECK(d.stage()==Double::Stage::Hidden&&(log==std::vector<int>{0}));
     d.tick(true,nullptr,0,0,true);CHECK((log==std::vector<int>{0,0}));
     log.clear();auto u=at(6);d.tick(true,&u);CHECK(d.stage()==Double::Stage::Driving&&(log==std::vector<int>{1}));
     log.clear();s.frame();d.tick(true,nullptr);CHECK(d.stage()==Double::Stage::Parked&&(log==std::vector<int>{0}));}
    // A lost world owns its old parts, effects and network: forgetting it makes no native calls, even from Hidden.
    for(bool hidden:{false,true}){Scene s;unsigned parts=0;auto a=s.api();
     a.parts=[&](uint64_t,bool){++parts;};Double d(a,[](const std::string&){});d.enable();d.walk(true);auto t=at(5);
     d.tick(true,&t);if(hidden)d.tick(true,nullptr,0,0,true);
     auto calls=s.calls.size();auto effects=s.effectCalls,partCalls=parts;
     s.anchor.entity=0x2000;d.tick(true,nullptr);
     CHECK(d.stage()==Double::Stage::Parked&&d.entity()==0&&s.calls.size()==calls&&s.effectCalls==effects&&parts==partCalls&&s.downgrades==0);
     // On a new acquire with walking disabled, the old world's borrowed network must stay forgotten.
     s.flags=FlagSleeping;s.network=0x500;d.walk(false);d.tick(true,&t);s.frame();d.tick(true,nullptr);
     CHECK(s.downgrades==0);}
    // OwnParts: 0xa shown and awake, 0xb invisible and awake, 0xc shown and asleep, 0xd arrives later (a gear copy).
    struct Part{uint64_t flags;bool gone=false;};
    std::map<uint64_t,Part> w{{0xa,{FlagVisible}},{0xb,{0}},{0xc,{FlagVisible|FlagSleeping}},{0xd,{FlagVisible}}};
    std::vector<BodyPart> listed;std::vector<std::string> calls;
    OwnPartsApi api;api.list=[&](uint64_t){return listed;};api.same=[&](const BodyPart& p){return !w.at(p.entity).gone;};api.flags=[&](uint64_t e){return w.at(e).flags;};
    api.visible=[&](uint64_t e,bool b){calls.push_back((b?"show ":"hide ")+std::to_string(e));auto& f=w.at(e).flags;f=b?f|FlagVisible:f&~FlagVisible;};
    api.sleep=[&](uint64_t e,bool b){calls.push_back((b?"sleep ":"wake ")+std::to_string(e));auto& f=w.at(e).flags;f=b?f|FlagSleeping:f&~FlagSleeping;};
    OwnParts o(api);o.hide(1);CHECK(calls.empty()&&!o.known());                     // nothing yet: tried again next tick
    listed={{0xa,1,1},{0xb,1,1},{0xc,1,1}};o.hide(1);CHECK(o.known()==3);
    CHECK((calls==std::vector<std::string>{"hide 10","sleep 10","sleep 11","hide 12"}));
    calls.clear();listed.push_back({0xd,1,1});o.hide(1);CHECK(calls.empty()&&o.known()==3&&(w.at(0xd).flags&FlagVisible));   // the list is kept
    o.show(2);CHECK(calls.empty());                                                 // another body: nothing
    o.show(1);CHECK((calls==std::vector<std::string>{"wake 10","show 10","wake 11","show 12"}));
    CHECK(w.at(0xa).flags==FlagVisible&&w.at(0xb).flags==0&&w.at(0xc).flags==(FlagVisible|FlagSleeping));   // as they were
    calls.clear();o.show(1);CHECK(calls.empty());                                   // once
    o.hide(1);calls.clear();w.at(0xa).gone=true;o.show(1);CHECK((calls==std::vector<std::string>{"wake 11","show 12"}));   // a part that went is not touched
    calls.clear();o.hide(1);CHECK((calls==std::vector<std::string>{"sleep 11","hide 12"}));
    calls.clear();w.at(0xa).gone=false;listed={{0xd,1,2}};o.hide(2);CHECK(o.known()==1&&(calls==std::vector<std::string>{"hide 13","sleep 13"}));   // a new body: its own list
    // Reading the tree: body 0x6000 -> floor effect 0x6800, plain part 0x6900, arm 0x6a00 -> piece 0x6b00.
    auto build=[](fakemem::Fake& f){auto B=f.base;
        auto link=[&](size_t e,uint64_t vt,uint64_t parent,uint64_t first,uint64_t next){f.put<uint64_t>(e,vt);f.put<uint64_t>(e+0x70,parent);f.put<uint64_t>(e+0x78,first);f.put<uint64_t>(e+0x80,next);};
        f.put<uint64_t>(0x6078,B+0x6800);link(0x6800,B+0x1f00,B+0x6000,0,B+0x6900);link(0x6900,B+0x1f10,B+0x6000,0,B+0x6a00);
        link(0x6a00,B+0x1f20,B+0x6000,B+0x6b00,0);link(0x6b00,B+0x1f10,B+0x6a00,0,0);};
    fakemem::Fake f;build(f);auto s=f.sampler();auto B=f.base;
    auto got=readOwnParts(s,B+0x6000,B+0x1f20,B+0x1f00);CHECK(got.size()==3&&got[0].entity==B+0x6900&&got[1].entity==B+0x6a00&&got[2].entity==B+0x6b00&&got[2].parent==B+0x6a00&&got[1].vtable==B+0x1f20);
    CHECK(readOwnParts(s,B+0x6000,B+0x1f30,B+0x1f00).empty());                      // no arm yet
    {fakemem::Fake g;build(g);g.put<uint64_t>(0x6a70,B+0x9000);auto t=g.sampler();CHECK(readOwnParts(t,B+0x6000,B+0x1f20,B+0x1f00).empty());}   // disowned
}
void conversion(){
    for(double yaw:{0.,1.,-2.5,3.}){auto t=fromState({4,5,6},yaw);
        CHECK(t.position[0]==4&&t.position[1]==6&&t.position[2]==5);
        CHECK(std::fabs(std::atan2(t.rotation[3],t.rotation[4])-yaw)<1e-6&&t.rotation[8]==1);
        double det=t.rotation[0]*(t.rotation[4]*t.rotation[8]-t.rotation[5]*t.rotation[7])-t.rotation[1]*(t.rotation[3]*t.rotation[8]-t.rotation[5]*t.rotation[6])+t.rotation[2]*(t.rotation[3]*t.rotation[7]-t.rotation[4]*t.rotation[6]);
        CHECK(std::fabs(det-1)<1e-6);}
    bool threw=false;try{fromState({NAN,0,0},0);}catch(const std::exception&){threw=true;}CHECK(threw);
}
void hold(){
    // A partner who drops out briefly: the double hides in place and stays borrowed (no second upgrade), then reappears.
    Scene s;auto d=s.make();d.enable();d.walk(true);auto t=at(5);d.tick(true,&t);
    s.frame();d.tick(true,nullptr,0,0,true);
    CHECK(d.stage()==Double::Stage::Hidden&&!(s.flags&FlagVisible)&&(s.flags&FlagSleeping)&&s.network==0x600&&s.downgrades==0&&!s.effectsShown&&s.last("hidden"));
    CHECK(!d.gameUsesDouble(s.anchor.entity));
    for(int i=0;i<5;++i)d.tick(true,nullptr,0,0,true);
    CHECK(d.stage()==Double::Stage::Hidden&&s.downgrades==0);
    auto u=at(9);d.tick(true,&u,0,0,true);
    CHECK(d.stage()==Double::Stage::Driving&&(s.flags&FlagVisible)&&!(s.flags&FlagSleeping)&&s.pose.position[0]==9&&s.mover.position[0]==9&&s.last("shown"));
    CHECK(s.upgradedFor==s.anchor.entity&&s.downgrades==0);   // the same borrowed network, never rebuilt
    // Hidden, then handed back for real (event or mode off): everything restored.
    s.frame();d.tick(true,nullptr,0,0,true);d.tick(true,nullptr,0,0,false);
    CHECK(d.stage()==Double::Stage::Parked&&s.network==0x500&&s.downgrades==1&&s.effectsShown&&s.mover.position[0]==0&&s.last("released"));
    // Hidden, and the game takes its double (private room): yield, everything restored, no calls of ours.
    Scene g;auto e=g.make();e.enable();e.walk(true);e.tick(true,&t);g.frame();e.tick(true,nullptr,0,0,true);
    auto n=g.calls.size();g.flags&=~FlagSleeping;g.flags|=FlagVisible;
    e.tick(true,nullptr,0,0,true);CHECK(e.stage()==Double::Stage::Yielded&&g.network==0x500&&g.mover.position[0]==0&&g.calls.size()==n&&e.gameUsesDouble(g.anchor.entity));
    // Hidden, and the double changes: forgotten, nothing touched.
    Scene c;auto f=c.make();f.enable();f.tick(true,&t);c.frame();f.tick(true,nullptr,0,0,true);n=c.calls.size();
    c.found=0x7100;f.tick(true,&t,0,0,true);CHECK(f.stage()==Double::Stage::Parked&&c.calls.size()==n&&c.last("double_changed"));
}
void mirror(){
    Scene s;std::vector<std::string> order;auto api=s.api();auto animate=api.animate;
    api.animate=[&](uint64_t e,double v,uint32_t f){order.push_back("animate");animate(e,v,f);};
    api.mirror=[&](uint64_t e,const ds::Animation* a,bool fresh){CHECK(e==s.twin);order.push_back(a?(fresh?"mirror fresh":"mirror"):"clear");};
    Double d(api,[&](const std::string& r){s.events.push_back(r);});d.enable();auto t=at(5);ds::Animation a;
    d.mirror(&a,true);d.tick(true,&t);CHECK((order==Calls{"animate","mirror fresh"}));CHECK(d.mirroring());   // the partner's controls win
    order.clear();s.frame();d.mirror(&a,false);d.tick(true,&t);CHECK((order==Calls{"animate","mirror"}));
    // Leaving the mirror: cleared before animate, so a pose animate starts in the same tick stays.
    order.clear();s.frame();d.mirror(nullptr,false);d.tick(true,&t);CHECK((order==Calls{"clear","animate"}));CHECK(!d.mirroring());
    order.clear();s.frame();d.tick(true,&t);CHECK((order==Calls{"animate"}));
    // Released or hidden while mirroring: cleared first.
    d.mirror(&a,true);s.frame();d.tick(true,&t);order.clear();d.mirror(nullptr,false);s.frame();d.tick(true,nullptr);CHECK(!order.empty()&&order.front()=="clear");
    Scene h;std::vector<std::string> o2;auto api2=h.api();api2.mirror=[&](uint64_t,const ds::Animation* a,bool){o2.push_back(a?"mirror":"clear");};
    Double e(api2,[&](const std::string& r){h.events.push_back(r);});e.enable();e.mirror(&a,true);e.tick(true,&t);h.frame();e.mirror(nullptr,false);e.tick(true,nullptr,0,0,true);
    CHECK(e.stage()==Double::Stage::Hidden&&o2.back()=="clear");
}
void triggerLiveness(){
    fakemem::Fake f;auto s=f.sampler();auto B=f.base;unsigned calls=0;
    auto trigger=animationTrigger(s,[&](uint64_t m,int h,float seconds){CHECK(m==B+0x7000&&h==0&&seconds==.1f);++calls;});
    f.put<uint64_t>(0x7058,B+0x8000);f.put<int32_t>(0x8008,2);
    f.put<uint64_t>(0x70a0,B+0x9000);f.put<uint64_t>(0x9040,B+0xa000);f.put<uint64_t>(0xa008,B+0xb000);
    f.put<uint64_t>(0xb060,B+0xc000);trigger(B+0x7000,0,.1f);CHECK(calls==1);
    f.put<uint64_t>(0xb060,0);trigger(B+0x7000,0,.1f);CHECK(calls==1); // the game replaced the network
    f.put<uint64_t>(0x70a0,0);trigger(B+0x7000,0,.1f);CHECK(calls==1);
    f.blocked=B+0x8008;trigger(B+0x7000,0,.1f);CHECK(calls==1);f.blocked=0;
    trigger(0,0,.1f);trigger(B+0x7000,-1,.1f);CHECK(calls==1);
    f.put<int32_t>(0x8008,-1);trigger(B+0x7000,0,.1f);CHECK(calls==2); // stored only, as with the setters
}
void resumeGraceTest(){
    // During resume grace after Photo Mode, a still-driven body whose mover has not stepped yet does not false-yield;
    // once grace ends, normal yield returns. A body whose flags are no longer driven still yields during grace.
    Scene s;auto d=s.make();d.enable();d.walk(true);auto t=at(5);d.tick(true,&t);CHECK(d.stage()==Double::Stage::Driving);
    auto u=at(8);d.resumeGrace(true);
    // Mover did not step (no s.frame()): body stays at x=5 while placed_ was updated to x=8 on the previous tick.
    d.tick(true,&u);CHECK(d.stage()==Double::Stage::Driving&&s.mover.position[0]==8);
    auto v=at(9);d.tick(true,&v);CHECK(d.stage()==Double::Stage::Driving&&s.mover.position[0]==9&&s.downgrades==0);
    // Once the game's mover steps and grace turns off, normal driving continues.
    s.frame();d.resumeGrace(false);auto w=at(10);d.tick(true,&w);CHECK(d.stage()==Double::Stage::Driving&&s.mover.position[0]==10);
    // Without grace, a stale body yields as before.
    auto z=at(12);d.tick(true,&z);CHECK(d.stage()==Double::Stage::Yielded&&s.downgrades==1);
    // Even with grace, if the game changes flags (!driven), it yields immediately.
    Scene s2;auto d2=s2.make();d2.enable();d2.walk(true);d2.tick(true,&t);d2.resumeGrace(true);
    s2.flags&=~FlagVisible;d2.tick(true,&u);CHECK(d2.stage()==Double::Stage::Yielded&&s2.downgrades==1);
    // DeadCollapseBit passes through ReplayedActions.
    {Scene s3;auto d3=s3.make();d3.enable();d3.tick(true,&t,0,DeadPoseBit|DeadCollapseBit);CHECK(s3.actions==(DeadPoseBit|DeadCollapseBit));}
}
// The resident double is named to the cargo display guard before it wakes and until it is given back.
void guards(){
    auto t=at(5);
    auto run=[&](Scene& s,std::vector<std::string>& said){
        auto api=s.api();api.guard=[&](uint64_t e){if(e){CHECK(e==s.twin&&(s.flags&FlagSleeping));said.push_back("on");s.calls.push_back("guard");}
            else if(!said.empty()&&said.back()=="on")said.push_back("off");};
        Double d(std::move(api),[&s](const std::string& row){s.events.push_back(row);});d.enable();return d;};
    using Said=std::vector<std::string>;
    {Scene s;Said said;auto d=run(s,said);
     d.tick(true,&t);CHECK((s.calls==Calls{"guard","place","show","wake"})&&(said==Said{"on"}));        // before it wakes
     s.frame();d.tick(true,&t);CHECK((said==Said{"on"}));                                               // while driven
     d.tick(true,nullptr,0,0,true);CHECK(d.stage()==Double::Stage::Hidden&&(said==Said{"on"}));         // still borrowed
     d.tick(true,nullptr);CHECK(d.stage()==Double::Stage::Parked&&(said==Said{"on"}));                  // its last update may still run
     d.tick(true,nullptr);CHECK((said==Said{"on","off"}));
     d.tick(true,&t);CHECK((said==Said{"on","off","on"}));}
    {Scene s;Said said;auto d=run(s,said);d.tick(true,&t);s.flags|=FlagSleeping;d.tick(true,&t);       // the game took it for a scene
     CHECK(d.stage()==Double::Stage::Yielded&&(said==Said{"on","off"}));}
    {Scene s;Said said;auto d=run(s,said);d.tick(true,&t);s.anchor.entity=0x2000;d.tick(true,&t);      // a new world: not its address any more
     CHECK((said==Said{"on","off"}));}
    {Scene s;Said said;auto d=run(s,said);d.tick(true,&t);s.found=0;d.tick(true,&t);CHECK((said==Said{"on","off"}));}
}
// The porter's body variant when a body is dressed (a tester saw a naked Sam, 2026-12-15): read from the streaming control,
// said in the dress row with a warning unless he wears a suit with no switch under way, and a later change said once.
void bodyVariant(){
    CHECK(std::string(bodyVariantName(0))=="suit"&&std::string(bodyVariantName(4))=="naked"&&std::string(bodyVariantName(7))=="skeleton only"&&std::string(bodyVariantName(8))=="unknown");
    for(uint8_t v=0;v<10;++v){BodyVariant b;b.worn=b.wanted=v;CHECK(bodyVariantSuspect(b)==!(v==0||v==2||v==3||v==6));}
    {BodyVariant b;b.state=3;CHECK(bodyVariantSuspect(b));b.state=0;b.wanted=4;CHECK(bodyVariantSuspect(b));b.wanted=0;CHECK(!bodyVariantSuspect(b));}
    {BodyVariant b;CHECK(bodyVariantRow(b).find("variant 0 (suit), switch state 0, wanted 0\n")!=std::string::npos&&bodyVariantRow(b).find("warning")==std::string::npos);
     b.worn=b.wanted=4;CHECK(bodyVariantRow(b).find("variant 4 (naked)")!=std::string::npos&&bodyVariantRow(b).find("warning")!=std::string::npos);
     CHECK(bodyVariantRow(std::nullopt).find("unreadable")!=std::string::npos);}
    // The reader: every link checks, else nothing.
    {fakemem::Fake f;auto B=f.base;const uint64_t porter=B+0x1000,c=B+0x7000;
     f.put<uint64_t>(0x1000+mod::game::DSPlayerEntity::StreamingControlComponent,c);f.put<uint64_t>(0x7000,B+StreamingVtable);f.put<uint64_t>(0x7000+StreamingOwner,porter);
     f.put<int32_t>(0x7000+StreamingState,3);f.data[0x7000+StreamingWorn]=7;f.data[0x7000+StreamingWanted]=0;
     auto sm=f.sampler();auto v=readBodyVariant(sm,porter);CHECK(v&&v->state==3&&v->worn==7&&v->wanted==0);
     f.put<uint64_t>(0x7000+StreamingOwner,B+0x2000);CHECK(!readBodyVariant(f.sampler(),porter));
     f.put<uint64_t>(0x7000+StreamingOwner,porter);f.put<uint64_t>(0x7000,B+0x1234);CHECK(!readBodyVariant(f.sampler(),porter));
     CHECK(!readBodyVariant(f.sampler(),0));}
    // OwnBody: the dress waits while the porter wears no suit (at most VariantWaitTicks), then the row at the dress, a change
    // said once, its return said once; a body dressed in no suit is dressed again when he settles into one.
    struct Rig{std::shared_ptr<BodyVariant> worn=std::make_shared<BodyVariant>();std::shared_ptr<unsigned> dresses=std::make_shared<unsigned>(0),removes=std::make_shared<unsigned>(0),creates=std::make_shared<unsigned>(0);
        std::shared_ptr<bool> dressOk=std::make_shared<bool>(true);std::vector<std::string> rows;Anchor porter;
        std::unique_ptr<OwnBody> o;
        Rig(uint8_t v){worn->worn=worn->wanted=v;
            OwnBodyApi api;api.resource=[](uint64_t){return uint64_t(0x500);};auto c=creates;api.create=[c](uint64_t,const Transform&){return uint64_t(0x9000+ ++*c);};
            api.alive=[c](uint64_t b){return b==0x9000+*c;};api.park=[](uint64_t){};auto r=removes;api.remove=[r](uint64_t){++*r;};
            auto d=dresses;auto ok=dressOk;api.dress=[d,ok](uint64_t){++*d;return *ok;};api.ready=[](uint64_t){return true;};
            auto w=worn;api.variant=[w](uint64_t){return std::optional<BodyVariant>(*w);};
            o=std::make_unique<OwnBody>(api,[this](const std::string& r){rows.push_back(r);});
            porter.entity=0x100;porter.pose.available=true;porter.pose.coherent=true;porter.pose.rotation={1,0,0,0,1,0,0,0,1};}
        unsigned has(const char* t) const {unsigned n=0;for(auto& r:rows)n+=r.find(t)!=std::string::npos;return n;}
        uint64_t run(unsigned n,bool budget=true){uint64_t b=0;for(unsigned i=0;i<n;++i)b=o->tick(porter,false,true,budget);return b;}
    };
    {Rig g(4);   // naked when the body is made: it waits, undressed and parked, and is dressed in the suit he puts on
     CHECK(g.run(1)==0&&*g.creates==1);
     CHECK(g.run(OwnBody::VariantWaitTicks/2)==0&&*g.dresses==0&&g.has("BODY waiting: this porter wears body variant 4 (naked)")==1);
     g.worn->state=3;g.worn->wanted=0;CHECK(g.run(5)==0&&*g.dresses==0);                       // a switch under way waits too
     g.worn->state=0;g.worn->worn=0;CHECK(g.run(1)==0x9001&&*g.dresses==1);
     CHECK(g.has("BODY dressed from this porter's body variant 0 (suit)")==1&&g.has("warning")==0&&g.has("waited long enough")==0);
     // In a suit since its dress: a MULE suit and the naked variant later are said, the body keeps its suit.
     g.worn->worn=g.worn->wanted=2;g.run(OwnBody::VariantEveryTicks*2);g.worn->worn=g.worn->wanted=4;g.run(OwnBody::VariantEveryTicks*2);
     CHECK(*g.dresses==1&&g.has("keep it until the next world")==2&&g.has("dressed again")==0);}
    {Rig g(4);   // naked for good: dressed anyway after the wait (with the warning), dressed again once he wears a suit
     CHECK(g.run(OwnBody::VariantWaitTicks)==0&&*g.dresses==0);
     CHECK(g.run(2)==0x9001&&*g.dresses==1&&g.has("waited long enough for a porter suit")==1);
     CHECK(g.has("BODY dressed from this porter's body variant 4 (naked)")==1&&g.has("warning: the other players' Sams wear this")==1);
     g.run(OwnBody::VariantEveryTicks*3);CHECK(g.has("now wears body variant")==0&&*g.dresses==1);   // unchanged: nothing more
     g.worn->state=3;g.worn->wanted=0;g.run(OwnBody::VariantEveryTicks*3);
     CHECK(g.has("now wears body variant")==0&&*g.dresses==1);                                       // a switch under way is waited out
     g.worn->state=0;g.worn->worn=0;g.run(OwnBody::VariantEveryTicks,false);                          // settled; no budget yet
     CHECK(g.has("now wears body variant 0 (suit); the other players' Sams were dressed in 4 (naked): they are dressed again in it")==1&&*g.dresses==1);
     CHECK(g.run(1)==0x9001&&*g.dresses==2&&g.o->heavy()&&g.has("BODY dressed again from this porter's body variant 0 (suit)")==1);
     g.worn->worn=g.worn->wanted=4;g.run(OwnBody::VariantEveryTicks*3);
     CHECK(*g.dresses==2&&g.has("now wears body variant 4 (naked); the other players' Sams were dressed in 0 (suit) and keep it until the next world")==1);
     g.worn->worn=g.worn->wanted=0;g.run(OwnBody::VariantEveryTicks*3);
     CHECK(*g.dresses==2&&g.has("wears the body variant the bodies were dressed in again (suit)")==1);}
    {Rig g(7);   // dressed in the skeleton-only variant; the dress again fails: removed, made anew once he is dressed, in the suit
     g.run(OwnBody::VariantWaitTicks+2);CHECK(*g.dresses==1&&g.o->body()==0x9001);
     *g.dressOk=false;g.worn->worn=g.worn->wanted=0;g.run(OwnBody::VariantEveryTicks);
     CHECK(*g.removes==1&&g.o->body()==0&&g.has("could not be dressed again: the body is removed")==1);
     *g.dressOk=true;CHECK(g.run(OwnBody::RemakeSettleTicks+3)==0x9002&&*g.creates==2&&*g.dresses==3&&g.has("waiting: this porter wears")==1);}
    {Rig g(4);   // the variant unreadable: dressed at once, as before
     g.o.reset();OwnBodyApi api;api.resource=[](uint64_t){return uint64_t(0x500);};api.create=[](uint64_t,const Transform&){return uint64_t(0x9001);};
     api.alive=[](uint64_t b){return b==0x9001;};api.park=[](uint64_t){};api.remove=[](uint64_t){};api.dress=[](uint64_t){return true;};
     api.variant=[](uint64_t){return std::optional<BodyVariant>{};};
     OwnBody o(api,[&g](const std::string& r){g.rows.push_back(r);});
     CHECK(make2(o,g.porter)==0x9001&&g.has("variant: unreadable")==1&&g.has("waiting")==0);}
}
// Between the ticks the mover target goes on each frame; the game drawing one frame behind is not the game taking it back.
void follows(){
    Scene s;auto d=s.make();d.enable();auto t=at(5);
    CHECK(!d.follow(t)&&s.calls.empty());                                   // parked: not ours to move
    d.tick(true,&t);const auto calls=s.calls.size();
    CHECK(d.follow(at(5.1))&&s.mover.position[0]==5.1);s.frame();
    CHECK(d.follow(at(5.2))&&s.mover.position[0]==5.2&&s.calls.size()==calls);   // no frame drawn after it
    auto u=at(5.3);d.tick(true,&u);CHECK(d.stage()==Double::Stage::Driving&&s.mover.position[0]==5.3);
    // two frames behind is not a lag: the game moved it, and the tick yields
    CHECK(d.follow(at(5.4))&&d.follow(at(5.5)));auto v=at(5.6);d.tick(true,&v);CHECK(d.stage()==Double::Stage::Yielded);
    // the game's flags: no follow at all
    Scene g;auto e=g.make();e.enable();e.tick(true,&t);g.flags|=FlagSleeping;const auto m=g.mover.position[0];
    CHECK(!e.follow(at(7))&&g.mover.position[0]==m);
}
int main(){
    guards();
    triggerLiveness();
    lifecycle();mirror();mover();animation();network();refusedUpgrade();actions();effects();releasedByGame();cargoCommand();privateRoom();ownBody();bodyVariant();ownBodyRetry();modelSwap();inPlaceSwap();bootsOnBody();bodyReport();resumeGraceTest();
    try{transient();}catch(const std::exception& e){std::fprintf(stderr,"double oracle: transient threw %s\n",e.what());++failures;}
    hold();busy();follows();yields(true);yields(false);identity();unconfirmed();failedRetry();tree();ownParts();conversion();
    if(!failures)std::puts("double borrow, yield, release and pointer-path checks passed");
    return failures?1:0;
}
