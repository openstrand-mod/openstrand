// What others.h gives the mod for the other players' bodies, game-free: several players' Crowds through the players' own
// server (world/relay.h) in memory, and a fake world that makes, moves, hides and removes bodies as the game would. Every protection here has a mutant
// (MUTANT_OTHERS_*, MUTANT_BODIES_*; mod/Makefile) that this test must fail.
#include "others.h"
#include "crowd.h"
#include "../world/relay.h"
#include <deque>
#include "controls.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <vector>
#include "../common/test_support.h"
using namespace mod::others;
using mod::puppet::Anchor;using mod::puppet::Transform;using mod::puppet::FlagSleeping;using mod::puppet::FlagVisible;
using mod::puppet::OwnBody;
namespace {
constexpr unsigned Control=40,Pulse=7;          // one float control and one bool control of the animation sample
const std::array<uint8_t,16> Build{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};

// The game's side: this porter and whatever bodies were made.
struct World {
    struct Entity {uint64_t flags=0,key=0;mod::Pose pose;Transform mover;double speed=-1;uint32_t actions=0;float control=-1;unsigned mirrors=0,pulses=0,settles=0;};
    Anchor anchor;std::map<uint64_t,Entity> live;uint64_t next=0x10000;unsigned creates=0,removes=0;std::map<uint64_t,unsigned> createsOf;
    std::vector<uint64_t> createdAt;uint64_t clock=0;
    // The heavy game calls (creation, dress, the animation network's upgrade, a first boots try), in all and since reset.
    unsigned dresses=0,upgrades=0,heavy=0;bool boots=false;std::set<uint64_t> booted;
    World(){anchor.entity=0x1000;anchor.pose.available=anchor.pose.coherent=true;anchor.pose.position={0,0,0};anchor.pose.rotation={1,0,0,0,1,0,0,0,1};}
    BodyParts parts(uint64_t key){
        BodyParts p;
        p.own.resource=[](uint64_t){return uint64_t(0x9000);};
        p.own.create=[this,key](uint64_t,const Transform& t){++heavy;auto id=next+=0x100;auto& e=live[id];e.key=key;e.flags=FlagVisible|0x451;
            e.pose.available=e.pose.coherent=true;e.pose.position=t.position;e.pose.rotation=t.rotation;e.mover=t;++creates;++createsOf[key];createdAt.push_back(clock);return id;};
        p.own.alive=[this](uint64_t b){return live.count(b)!=0;};
        p.own.park=[this](uint64_t b){auto& e=live.at(b);e.flags=(e.flags|FlagSleeping)&~FlagVisible;};
        p.own.dress=[this](uint64_t b){++heavy;++dresses;CHECK(live.count(b)&&!shown(b));return true;};   // never seen undressed
        if(boots)p.own.boots=[this](uint64_t b,uint64_t){if(booted.insert(b).second)++heavy;return true;};
        p.own.remove=[this](uint64_t b){++removes;live.erase(b);};
        auto& d=p.drive;
        d.local=[this]{return anchor;};
        d.flags=[this](uint64_t e){auto it=live.find(e);return it==live.end()?uint64_t(0):it->second.flags;};
        d.read=[this](uint64_t e){auto it=live.find(e);return it==live.end()?mod::Pose{}:it->second.pose;};
        d.sleep=[this](uint64_t e,bool b){auto& f=live.at(e).flags;f=b?f|FlagSleeping:f&~FlagSleeping;};
        d.visible=[this](uint64_t e,bool b){auto& f=live.at(e).flags;f=b?f|FlagVisible:f&~FlagVisible;};
        d.place=[this](uint64_t e,const Transform& t){live.at(e).pose.position=t.position;};
        d.anchor=[this](uint64_t e,const Transform& t){live.at(e).mover=t;};
        d.animate=[this](uint64_t e,double v,uint32_t a){auto& x=live.at(e);x.speed=v;x.actions=a;};
        d.upgrade=[this](uint64_t,uint64_t){++heavy;++upgrades;return uint64_t(0x500);};d.downgrade=[](uint64_t,uint64_t){};d.effects=[](uint64_t,bool){};
        d.mirror=[this](uint64_t e,const ds::Animation* a,bool fresh){auto& x=live.at(e);
            if(!a){x.control=-1;return;}
            x.control=a->floats[Control];++x.mirrors;if(fresh&&mod::controls::bit(a->rose,Pulse))++x.pulses;};
        p.settle=[this](uint64_t e,uint64_t,uint64_t){++live.at(e).settles;};
        return p;
    }
    // One engine frame: an awake body is put where its mover says.
    void frame(){for(auto& [id,e]:live)if(!(e.flags&FlagSleeping))e.pose.position=e.mover.position;}
    void reload(){live.clear();anchor.entity+=0x1000;}   // a new world: the old entities went with it
    const Entity* of(uint64_t entity) const {auto it=live.find(entity);return it==live.end()?nullptr:&it->second;}
    bool shown(uint64_t entity) const {auto e=of(entity);return e&&(e->flags&FlagVisible)&&!(e->flags&FlagSleeping);}
};
// One player: a porter walking along x on a lane of its own, on a clock of its own.
struct Player {
    uint64_t id,clock;double lane;world::RelayAddress address;std::unique_ptr<mod::crowd::Crowd> others;
    double offset=0;bool gone=false,jumped=false,walking=true,down=false,gated=false,sendAnimation=false,pulse=false;float control=0;
    std::map<uint64_t,unsigned> pulsesFrom;
    // What this player's mod read of its porter: worn gear, the carry summary, where the cases sit.
    std::optional<mod::gear::WornSet> worn;std::optional<mod::carry::Summary> carried;std::optional<std::vector<mod::carryplace::Placed>> placed;
    unsigned placedEvery=1;   // the places are measured on one step in this many (the mod: twice a second, the summary four times)
    Player(uint64_t i,uint64_t c,double z):id(i),clock(c),lane(z){}
    double x(uint64_t now) const {return offset+(walking?1.5*double(now)/1000.:0);}
    Local local(uint64_t now){
        Local l;l.available=true;l.gated=gated;l.sampledAt=now+clock;l.jumped=jumped;jumped=false;
        l.state.position={x(now),0,lane};l.state.velocity={walking?1.5:0,0,0};l.state.yaw=1.5707963;if(down)l.state.flags|=ds::Down;
        return l;}
};
struct Sim {
    struct Datagram {bool up=false;world::RelayAddress address;std::vector<uint8_t> bytes;};
    std::deque<Datagram> queue;std::set<uint64_t> cut;   // cut: players whose datagrams, either way, are lost
    static world::RelayConfig relayConfig(){world::RelayConfig c;c.token="k";c.seed=7;c.maxPlayers=64;c.enterMetres=1000;c.leaveMetres=1200;return c;}
    world::Relay relay{relayConfig(),[this](const world::RelayAddress& to,const uint8_t* d,size_t n){queue.push_back({false,to,{d,d+n}});}};
    World world;std::vector<std::unique_ptr<Player>> players;uint64_t now=100000;
    Bodies bodies{[this](uint64_t key){return std::make_unique<Body>(world.parts(key),[](const std::string&){});}};
    std::vector<Shown> shown;Plan plan;bool event=false,gear=false,carry=false;   // gear, carry: the settings of the players added next
    Player& add(uint64_t id,double lane,size_t cap=8){
        auto p=std::make_unique<Player>(id,id*7919,lane);p->address={0x7f000001,uint16_t(40000+players.size())};
        auto address=p->address;auto send=[this,address,id](const uint8_t* d,size_t n){if(!cut.count(id))queue.push_back({true,address,{d,d+n}});};
        ds::broadcast::ClientConfig c;c.token="k";c.nickname="Porter "+std::to_string(id);c.id=id;c.build=Build;
        Settings s;s.self=id;s.cap=cap;s.build=Build;s.nickname=c.nickname;s.gear=gear;s.carry=carry;
        p->others=std::make_unique<mod::crowd::Crowd>(s,c,send,[](const std::string&){});
        players.push_back(std::move(p));return *players.back();}
    // The player says goodbye and is gone from the server.
    void leave(uint64_t id){for(auto& p:players)if(p->id==id){p->others->bye();p->gone=true;deliver();deliver();return;}}
    Player& me(){return *players.front();}
    // 10 ms: everybody reads its porter and ticks, the datagrams due go through the server, then this game's frame.
    void deliver(){
        size_t due=queue.size();
        for(size_t i=0;i<due;++i){
            auto d=std::move(queue.front());queue.pop_front();
            if(d.up){relay.receive(d.address,d.bytes.data(),d.bytes.size(),now);continue;}
            for(auto& p:players)if(p->address==d.address&&!cut.count(p->id))p->others->receive(d.bytes.data(),d.bytes.size(),now+p->clock);}
        relay.flush(now);if(now%250==0)relay.tick(now);}
    void step(){
        now+=10;world.clock=now;
        for(auto& p:players){if(p->gone)continue;p->others->local(p->local(now));p->others->wears(p->worn,now+p->clock);p->others->carries(p->carried,(now/10)%p->placedEvery==0?p->placed:std::nullopt,now+p->clock);}
        for(auto& p:players){
            if(p->gone)continue;
            p->others->tick(now+p->clock);
            if(p->sendAnimation){ds::Animation a;a.floats[Control]=p->control;if(p->pulse){mod::controls::setBit(a.rose,Pulse,true);p->pulse=false;}p->others->animation(a,now+p->clock);}
        }
        deliver();
        for(size_t i=1;i<players.size();++i)for(auto& v:players[i]->others->frame(now+players[i]->clock))
            if(v.animation&&v.animation->fresh&&mod::controls::bit(v.animation->animation.rose,Pulse))++players[i]->pulsesFrom[v.id];
        shown=me().others->frame(now+me().clock);
        for(auto& v:shown)if(v.animation&&v.animation->fresh&&mod::controls::bit(v.animation->animation.rose,Pulse))++me().pulsesFrom[v.id];
        mod::others::plan(shown,!event,true,true,plan);
        bodies.drive(plan.wants,world.anchor,now+me().clock,event||me().gated);
        world.frame();
    }
    void run(uint64_t ms){for(uint64_t t=0;t<ms;t+=10)step();}
    const Shown* see(uint64_t id) const {for(auto& v:shown)if(v.id==id)return &v;return nullptr;}
    // How far this game's body of that player stands from where the player is now (game axes: x, y horizontal).
    double error(Player& p){auto e=world.of(bodies.entity(p.id));if(!e)return 1e9;return std::hypot(e->pose.position[0]-p.x(now),e->pose.position[1]-p.lane);}
};

// The shared driver gates creation for both other players and a command's crowd of bodies.
void bodyEvents(){
    for(bool crowd:{false,true}){
        World world;Bodies bodies([&](uint64_t key){return std::make_unique<Body>(world.parts(key),[](const std::string&){});});
        auto t=mod::puppet::fromState({5,0,0},0);Want w;w.key=50;w.goal=&t;uint64_t now=1000;
        bodies.event(crowd);
        for(unsigned i=0;i<OwnBody::EventSettleTicks+5;++i)bodies.drive({w},world.anchor,now+=20,!crowd);
        CHECK(world.creates==0&&bodies.made()==0);
        bodies.event(false);
        for(unsigned i=0;i+1<Bodies::QuietTicks;++i)bodies.drive({w},world.anchor,now+=20,false);
        CHECK(world.creates==0);bodies.drive({w},world.anchor,now+=20,false);CHECK(world.creates==1&&bodies.entity(50)==0);
        bodies.drive({w},world.anchor,now+=20,false);auto body=bodies.entity(50);CHECK(body!=0);   // dressed a tick later
        world.frame();bodies.drive({w},world.anchor,now+=20,true);
        CHECK(bodies.entity(50)==body&&!world.shown(body)&&world.removes==0);
        // The runtime wants nobody while an event is on: the body goes (natively, in its own world) and is made again only
        // after QuietTicks of play; a one-tick flag drop between two scenes starts the wait over.
        bodies.drive({},world.anchor,now+=20,true);CHECK(bodies.size()==0&&world.removes==1&&world.live.empty());
        for(unsigned i=0;i<Bodies::QuietTicks/2;++i)bodies.drive({w},world.anchor,now+=20,false);
        bodies.drive({},world.anchor,now+=20,true);now+=MakeEveryMs;
        for(unsigned i=0;i+1<Bodies::QuietTicks;++i)bodies.drive({w},world.anchor,now+=20,false);
        CHECK(world.creates==1);bodies.drive({w},world.anchor,now+=20,false);CHECK(world.creates==2&&bodies.entity(50)==0);
        bodies.drive({w},world.anchor,now+=20,false);CHECK(world.creates==2&&bodies.entity(50)!=0);
    }
}
// A body that could not be placed or made is missing for now and comes back by itself (retry.h); a reload under the same porter
// pointer, seen as the world going to zero and back, makes it try at once.
void failedBodies(){
    auto make=[](World& world){return Bodies([&](uint64_t key){return std::make_unique<Body>(world.parts(key),[](const std::string&){});});};
    auto t=mod::puppet::fromState({5,0,0},0);Want w;w.key=50;w.goal=&t;
    auto settle=[&](World& world,Bodies& bodies,uint64_t& now){for(unsigned i=0;i<OwnBody::EventSettleTicks+Bodies::QuietTicks+10;++i){bodies.drive({w},world.anchor,now+=20,false);world.frame();}};
    {   // a failed placement: hidden where it was, said as one failure, tried again after 5 s of played ticks
        World world;auto bodies=make(world);uint64_t now=1000;settle(world,bodies,now);
        const auto body=bodies.entity(50);CHECK(body!=0&&bodies.driving()==1&&bodies.troubled()==0&&bodies.takeFailures()==0);
        bodies.force(1,0);bodies.drive({w},world.anchor,now+=20,false);
        CHECK(bodies.troubled()==1&&bodies.driving()==0&&bodies.takeFailures()==1&&bodies.takeFailures()==0&&!world.shown(body));
        for(unsigned i=0;i<98;++i){bodies.drive({w},world.anchor,now+=20,false);world.frame();}CHECK(bodies.troubled()==1&&bodies.driving()==0);
        for(unsigned i=0;i<4;++i){bodies.drive({w},world.anchor,now+=20,false);world.frame();}
        CHECK(bodies.troubled()==0&&bodies.driving()==1&&bodies.entity(50)==body&&world.creates==1&&bodies.takeFailures()==0&&world.shown(body));
    }
    {   // a reload under the same porter: the world was gone for a moment (zero), then back; an unreadable world says nothing
        World world;auto bodies=make(world);uint64_t now=1000;bodies.loaded(7);settle(world,bodies,now);
        bodies.force(1,0);bodies.drive({w},world.anchor,now+=20,false);CHECK(bodies.troubled()==1);
        bodies.loaded(7);bodies.loaded(std::nullopt);bodies.drive({w},world.anchor,now+=20,false);CHECK(bodies.troubled()==1);   // the same world: no hurry
        bodies.loaded(std::nullopt);bodies.drive({w},world.anchor,now+=20,false);CHECK(bodies.troubled()==1);
        bodies.loaded(0);bodies.drive({w},world.anchor,now+=20,false);CHECK(bodies.troubled()==1);                              // loading
        bodies.loaded(7);for(unsigned i=0;i<3;++i){bodies.drive({w},world.anchor,now+=20,false);world.frame();}CHECK(bodies.troubled()==0);   // back: tried at once
    }
    {   // a changed world pointer without a gap is a new world too
        World world;auto bodies=make(world);uint64_t now=1000;bodies.loaded(7);settle(world,bodies,now);
        bodies.force(1,0);bodies.drive({w},world.anchor,now+=20,false);CHECK(bodies.troubled()==1);
        bodies.loaded(9);for(unsigned i=0;i<3;++i){bodies.drive({w},world.anchor,now+=20,false);world.frame();}CHECK(bodies.troubled()==0);
    }
    {   // creation refused three times: the body is missing, and made after the wait
        World world;auto bodies=make(world);uint64_t now=1000;bodies.force(0,OwnBody::MaxFailures);
        for(unsigned i=0;i<OwnBody::EventSettleTicks+Bodies::QuietTicks+400;++i){bodies.drive({w},world.anchor,now+=MakeEveryMs,false);world.frame();}
        CHECK(world.creates==1&&bodies.troubled()==0&&bodies.entity(50)!=0&&bodies.takeFailures()==OwnBody::MaxFailures);   // refused, waited 5 s, made
    }
    {   // the lab's failcreate on a body that exists: it is removed, the next creations are refused, then made again after the wait
        World world;auto bodies=make(world);uint64_t now=1000;settle(world,bodies,now);
        const auto removed=world.removes;CHECK(bodies.entity(50)!=0&&world.creates==1);
        bodies.force(0,OwnBody::MaxFailures);bodies.drive({w},world.anchor,now+=20,false);
        CHECK(world.removes==removed+1&&bodies.entity(50)==0&&bodies.driving()==0);
        for(unsigned i=0;i<OwnBody::EventSettleTicks+Bodies::QuietTicks+400;++i){bodies.drive({w},world.anchor,now+=MakeEveryMs,false);world.frame();}
        CHECK(world.creates==2&&bodies.troubled()==0&&bodies.entity(50)!=0&&bodies.driving()==1&&bodies.takeFailures()>=OwnBody::MaxFailures);
    }
}
// Bodies are made one at a time, MakeEveryMs apart, however many players arrive together.
void making(){
    World world;unsigned objects=0;Bodies bodies([&](uint64_t key){++objects;return std::make_unique<Body>(world.parts(key),[](const std::string&){});});
    auto t=mod::puppet::fromState({5,0,0},0);Want a,b;a.key=1;b.key=2;a.goal=b.goal=&t;
    bodies.drive({a,b},world.anchor,1000);CHECK(world.creates==1&&objects==1&&bodies.size()==1);
    bodies.drive({a,b},world.anchor,1020);CHECK(world.creates==1&&world.dresses==1);
    bodies.drive({a,b},world.anchor,1040);CHECK(world.creates==1&&world.upgrades==1);
    bodies.drive({a,b},world.anchor,1060);CHECK(world.creates==1);   // nothing heavy left this tick: the pace alone holds
    bodies.drive({a,b},world.anchor,1000+MakeEveryMs+20);CHECK(world.creates==2);
}
// Making a body is spread over ticks (live 2026-12-07: creation, the 52-part dress and the animation network's creation in one
// tick held the game thread about 120 ms): at most one heavy game call per drive over all bodies, and a body is never shown
// before it is dressed and driven.
void spreading(){
    {World world;world.boots=true;Bodies bodies([&](uint64_t key){return std::make_unique<Body>(world.parts(key),[](const std::string&){});});
     auto t=mod::puppet::fromState({5,0,0},0);std::vector<Want> wants;for(uint64_t k=1;k<=4;++k){Want w;w.key=k;w.goal=&t;wants.push_back(w);}
     std::vector<unsigned> perDrive;uint64_t now=1000;
     for(unsigned i=0;i<200;++i){world.heavy=0;bodies.drive(wants,world.anchor,now+=20);perDrive.push_back(world.heavy);world.frame();
         CHECK(world.heavy<=1);}
     CHECK(world.creates==4&&world.dresses==4&&world.upgrades==4&&world.booted.size()==4&&bodies.driving()==4);
     // The first body: created, dressed, given its network and then its boots on four ticks in a row.
     CHECK(perDrive[0]==1&&perDrive[1]==1&&perDrive[2]==1&&perDrive[3]==1);}
    {   // Steps of two bodies that fall on one tick: the second waits a tick. A body made while its player is not shown gets
        // its network when he is; that tick is also the next body's creation.
        World world;Bodies bodies([&](uint64_t key){return std::make_unique<Body>(world.parts(key),[](const std::string&){});});
        auto t=mod::puppet::fromState({5,0,0},0);Want a,b;a.key=1;b.key=2;uint64_t now=1000;
        for(unsigned i=0;i<5;++i){world.heavy=0;bodies.drive({a},world.anchor,now+=20);CHECK(world.heavy<=1);}
        CHECK(world.creates==1&&world.dresses==1&&world.upgrades==0&&bodies.entity(1)!=0);
        a.goal=b.goal=&t;now+=MakeEveryMs;
        world.heavy=0;bodies.drive({a,b},world.anchor,now+=20);CHECK(world.heavy==1&&world.upgrades==1&&world.creates==1);
        world.heavy=0;bodies.drive({a,b},world.anchor,now+=20);CHECK(world.heavy==1&&world.creates==2);
        for(unsigned i=0;i<5;++i){world.heavy=0;bodies.drive({a,b},world.anchor,now+=20);CHECK(world.heavy<=1);world.frame();}
        CHECK(world.dresses==2&&world.upgrades==2&&world.shown(bodies.entity(1))&&world.shown(bodies.entity(2)));}
}
// Departure and world loss can happen in the same frame, including a frozen body; a loading/menu anchor (no porter) says
// nothing about the world: the body is neither removed nor forgotten until a porter is read again.
void goneBodies(){
    for(bool menu:{false,true})for(bool frozen:{false,true}){
        World world;Bodies bodies([&](uint64_t key){return std::make_unique<Body>(world.parts(key),[](const std::string&){});});
        auto t=mod::puppet::fromState({5,0,0},0);Want w;w.key=50;w.goal=&t;bodies.drive({w},world.anchor,1000);bodies.drive({w},world.anchor,1010);
        CHECK(world.creates==1&&bodies.entity(50)!=0);
        world.reload();auto there=world.anchor;
        if(menu){world.anchor.entity=0;world.anchor.pose.available=false;}
        if(frozen){w.freeze=true;bodies.drive({w},world.anchor,2000,true);if(!menu)CHECK(bodies.entity(50)==0);}
        bodies.drive({},world.anchor,2100,true);
        if(menu){CHECK(bodies.size()==1&&world.removes==0);bodies.drive({},there,2200,true);}   // the new world's porter: forgotten
        CHECK(bodies.size()==0&&world.removes==0&&world.live.empty());
    }
    // One torn read in the same world: the same body goes on, none is made or removed; gone while unread: removed after.
    World world;Bodies bodies([&](uint64_t key){return std::make_unique<Body>(world.parts(key),[](const std::string&){});});
    auto t=mod::puppet::fromState({5,0,0},0);Want w;w.key=50;w.goal=&t;bodies.drive({w},world.anchor,1000);bodies.drive({w},world.anchor,1010);auto body=bodies.entity(50);CHECK(body!=0);
    auto there=world.anchor,torn=there;torn.entity=0;torn.pose.available=false;
    bodies.drive({w},torn,1020);bodies.drive({w},there,1040);CHECK(bodies.entity(50)==body&&world.creates==1&&world.removes==0);
    bodies.drive({},torn,1060);CHECK(bodies.size()==1&&world.removes==0);bodies.drive({},there,1080);CHECK(bodies.size()==0&&world.removes==1);
}
// How a player is shown.
void showing(){
    Shown v;CHECK(!drive(v).shown);
    v.connected=v.visible=true;v.render.visible=true;v.render.state.position={1,2,3};v.render.state.velocity={3,9,4};v.render.state.flags=ds::Sprint;v.render.state.action=5;
    auto d=drive(v);CHECK(d.shown&&d.goal.position==(std::array<double,3>{1,3,2})&&d.speed==5&&d.actions==(uint32_t(ds::Sprint)|5u<<16)&&!d.mirror);
    v.animation=ds::AnimationShown{};CHECK(drive(v).mirror);
    v.render.state.flags=ds::Down;d=drive(v);CHECK(!d.mirror&&d.speed==0&&d.actions==mod::puppet::DeadPoseBit&&d.goal.position[2]>2);
    v.render.state.flags=ds::Caught;d=drive(v);CHECK(!d.mirror&&d.actions==mod::puppet::DragPoseBit);
    v.render.state.flags=ds::Vehicle;v.render.state.vehicle=ds::Truck;d=drive(v);CHECK(d.shown&&!d.mirror&&(d.actions>>mod::puppet::VehicleShift)==ds::Truck);
    v.visible=false;CHECK(!drive(v).shown);
    Plan p;v.visible=true;v.id=9;v.render.state={};plan({v,v},false,true,true,p);CHECK(p.wants.size()==2&&p.wants[0].key==9&&!p.wants[0].goal&&!p.wants[1].sample);
    plan({v},true,true,false,p);CHECK(p.wants.size()==1&&p.wants[0].goal&&!p.wants[0].sample);
    plan({v},true,true,true,p);CHECK(p.wants[0].goal&&p.wants[0].sample);
}
// Names over the others' heads: a label per body, with that player's name, over that player's body; none before the
// body is made, none over a hidden body or during a game event, gone when the player leaves.
void labelling(){
    struct Hud {
        std::map<uint64_t,std::pair<std::u16string,std::array<double,3>>> live;uint64_t next=0x100;unsigned creates=0,removes=0;
        mod::nametag::Api api(){mod::nametag::Api a;
            a.create=[this](const std::u16string& n,const std::array<double,3>& at)->uint64_t{++creates;live[next+=0x40]={n,at};return next;};
            a.move=[this](uint64_t r,const std::array<double,3>& at){live.at(r).second=at;};
            a.remove=[this](uint64_t r){++removes;live.erase(r);};
            return a;}
    } hud;
    Sim s;
    mod::nametag::Tags tags(hud.api(),[&](uint64_t body)->std::optional<std::array<double,3>>{
        if(!s.world.shown(body))return std::nullopt;
        auto at=s.world.of(body)->pose.position;at[2]+=2.1;return at;},{});
    auto tick=[&]{s.step();tags.tick(!s.event,labels(s.shown,s.bodies));};
    auto run=[&](uint64_t ms){for(uint64_t t=0;t<ms;t+=10)tick();};
    auto over=[&](uint64_t id,const char16_t* name){
        auto r=tags.record(id);auto e=s.world.of(s.bodies.entity(id));if(!r||!e||!hud.live.count(r))return false;
        auto& l=hud.live.at(r);return l.first==name&&l.second[0]==e->pose.position[0]&&l.second[1]==e->pose.position[1]&&std::fabs(l.second[2]-e->pose.position[2]-2.1)<1e-9;};
    auto& me=s.add(100,0);auto& b=s.add(50,20);auto& c=s.add(200,40);(void)me;
    // Two players near, one body object so far and no entity shown yet: a label only where a body is.
    for(int i=0;i<500&&s.shown.size()<2;++i)tick();   // the server says who is near after the first round trips
    CHECK(s.shown.size()==2&&labels(s.shown,s.bodies).size()<=1&&hud.live.empty());
    run(4000);
    CHECK(labels(s.shown,s.bodies).size()==2&&hud.live.size()==2&&hud.creates==2);
    CHECK(over(50,u"Porter 50")&&over(200,u"Porter 200"));
    run(1000);CHECK(over(50,u"Porter 50")&&over(200,u"Porter 200")&&hud.creates==2);   // they walk: each label follows its own body
    // A player whose name has not arrived is "Porter".
    {auto shown=s.shown;for(auto& v:shown)v.name.clear();auto l=labels(shown,s.bodies);CHECK(l.size()==2&&l[0].name==u"Porter"&&l[1].name==u"Porter"&&l[0].key!=l[1].key);}
    // A player with no Sam body here but a character body that stands in for him: his name is over that body, never missing.
    {auto shown=s.shown;auto ghost=shown.front();ghost.id=999;shown.push_back(ghost);
     CHECK(labels(shown,s.bodies).size()==2);
     auto l=labels(shown,s.bodies,[](uint64_t id)->uint64_t{return id==999?0x777:0;});CHECK(l.size()==3&&l.back().key==999&&l.back().body==0x777&&l[0].body==s.bodies.entity(l[0].key));}
    // C goes stale (its body is hidden): its label goes, B's stays; back: a label again.
    c.gated=true;run(2500);CHECK(!tags.record(200)&&over(50,u"Porter 50")&&hud.live.size()==1);
    c.gated=false;run(1500);CHECK(over(200,u"Porter 200")&&hud.live.size()==2);
    // A game event here: no label; over: both again.
    s.event=true;run(100);CHECK(hud.live.empty());
    s.event=false;run(500);CHECK(hud.live.size()==2&&over(50,u"Porter 50"));
    // B leaves: its label goes with its body.
    s.leave(50);tick();CHECK(hud.live.size()==1&&tags.size()==1&&over(200,u"Porter 200")&&labels(s.shown,s.bodies).size()==1);
    // A new world: the records are handed back, and the label is made again over the new body.
    auto removes=hud.removes;s.world.reload();tags.forget("world changed");CHECK(hud.removes==removes+1&&hud.live.empty());
    run(3000);CHECK(hud.live.size()==1&&over(200,u"Porter 200"));
    (void)b;
}
// What each player wears and carries reaches every player who takes it, per player, and nobody else.
void wearing(){
    using mod::gear::WornSet;using mod::carry::Summary;using mod::carryplace::Placed;
    Sim s;s.gear=s.carry=true;auto& me=s.add(100,0);auto& b=s.add(50,20);auto& c=s.add(200,40);
    s.gear=s.carry=false;auto& d=s.add(300,60);                          // D's mod has neither setting
    for(int i=0;i<500&&s.shown.size()<3;++i)s.step();
    CHECK(s.shown.size()==3&&wearers(s.shown,s.bodies).size()<=1);   // a wearer only where a body is
    const WornSet wb{{0x1111,0}},wc{{0x2222,0},{0x3333,1}},wd{{0x4444,0}};
    const Summary sb{{501,1,0,0,2,false},{7,2,0,0,1,true}},sc{{502,1,0,0,1,true}};
    std::vector<Placed> pb(3);for(size_t i=0;i<pb.size();++i){pb[i].item=900+uint32_t(i);pb[i].rel.position={0.1*double(i),0.2,0.3};pb[i].rel.rotation={1,0,0,0,1,0,0,0,1};}
    b.worn=wb;c.worn=wc;d.worn=wd;me.worn=WornSet{{0x9999,0}};b.carried=sb;c.carried=sc;d.carried=sb;b.placed=pb;
    s.run(8000);
    auto vb=s.see(50),vc=s.see(200),vd=s.see(300);
    CHECK(vb&&vb->worn&&*vb->worn==wb&&vb->carried&&*vb->carried==sb);
    CHECK(vc&&vc->worn&&*vc->worn==wc&&vc->carried&&*vc->carried==sc&&!vc->places);   // each player's own, not another's
    CHECK(vb&&vb->places&&vb->places->size()==3&&(*vb->places)[2].item==902&&std::fabs((*vb->places)[2].rel.position[0]-0.2)<1e-3);
    CHECK(vd&&vd->connected&&!vd->worn&&!vd->carried&&!vd->places);       // D sends nothing of it
    CHECK(me.others->counters().gear==2&&me.others->counters().carried==3&&me.others->counters().events==0);
    // D takes none of it: this player's set arrived there, was acknowledged and dropped.
    auto dsees=d.others->frame(s.now+d.clock);CHECK(dsees.size()==3);
    for(auto& v:dsees)CHECK(!v.worn&&!v.carried&&!v.places);
    CHECK(d.others->counters().events>=3&&d.others->counters().gear==0&&d.others->counters().carried==0);
    // The wearers: one per body, each with its own player's set on its own player's body.
    auto w=wearers(s.shown,s.bodies);CHECK(w.size()==3);
    {   // A player drawn as a character whose Sam body is away wears his set on the character; whoever has a Sam body keeps it there.
        Bodies none(Bodies::Make{});const auto as=[](uint64_t id){return id==200?uint64_t(0xc00):uint64_t(0);};
        CHECK(wearers(s.shown,none).empty());
        const auto one=wearers(s.shown,none,as);CHECK(one.size()==1&&one[0].key==200&&one[0].body==0xc00&&one[0].worn==wc);
        for(auto& x:wearers(s.shown,s.bodies,as))CHECK(x.body==s.bodies.entity(x.key));
        Nearest n;const auto cases=carriers(s.shown,none,[](uint64_t){return uint64_t(0x77);},true,nullptr,8,n,as);
        CHECK(cases.size()==1&&cases[0].key==200&&cases[0].body==0xc00&&cases[0].pack==0x77);}
    for(auto& x:w){CHECK(x.body&&x.body==s.bodies.entity(x.key)&&!x.local);
        CHECK(x.key==50?(x.worn&&*x.worn==wb):x.key==200?(x.worn&&*x.worn==wc):!x.worn);}
    // A changed set replaces the old one; an empty summary is "carries nothing".
    c.worn=WornSet{};c.carried=Summary{};s.run(8000);
    vc=s.see(200);CHECK(vc&&vc->worn&&vc->worn->empty()&&vc->carried&&vc->carried->empty());
    vb=s.see(50);CHECK(vb&&vb->worn&&*vb->worn==wb);
    // B's session drops: what B carried is forgotten (what B wore stays); back: B says it again. B measures the places
    // on one pass in fifty, so the session comes back up on a pass without them.
    b.placedEvery=50;
    s.cut={50};
    s.run(6000);vb=s.see(50);CHECK(vb&&!vb->connected&&!vb->carried&&!vb->places&&vb->worn);
    s.cut={};s.run(8000);vb=s.see(50);CHECK(vb&&vb->connected&&vb->carried&&*vb->carried==sb&&vb->places&&vb->places->size()==3);
}
// A player who leaves while the body wears copies: the body stays one tick, hidden, and goes on the next.
void undressing(){
    Sim s;s.add(100,0);s.add(50,20);s.add(200,40);
    s.run(3000);auto body=s.bodies.entity(200);CHECK(body&&s.world.shown(body)&&s.world.removes==0);
    s.leave(200);
    // One tick by hand, as the mod's: who is shown, the plan, then the keys that wear copies (the partner's 0, both players).
    std::vector<uint64_t> dressed{0,50,200};
    auto tick=[&]{s.now+=10;for(auto& p:s.players)if(!p->gone)p->others->local(p->local(s.now));for(auto& p:s.players)if(!p->gone)p->others->tick(s.now+p->clock);s.deliver();
        s.shown=s.me().others->frame(s.now+s.me().clock);mod::others::plan(s.shown,true,true,true,s.plan);
        auto gone=undress(s.shown,dressed,s.plan);for(auto k:gone)dressed.erase(std::find(dressed.begin(),dressed.end(),k));
        s.bodies.drive(s.plan.wants,s.world.anchor,s.now+s.me().clock);s.world.frame();return gone;};
    auto gone=tick();
    CHECK((gone==std::vector<uint64_t>{200})&&s.world.removes==0&&s.world.of(body)&&!s.world.shown(body));   // the copies first
    CHECK(s.world.shown(s.bodies.entity(50)));
    gone=tick();CHECK(gone.empty()&&s.world.removes==1&&!s.world.of(body)&&s.bodies.size()==1);              // then the body
    gone=tick();CHECK(gone.empty()&&s.world.removes==1&&(dressed==std::vector<uint64_t>{0,50}));              // the partner's key is never a player
}
// Whose cases are drawn: the nearest few with a backpack copy to hang them on.
void carrying(){
    using mod::carry::Summary;using mod::carryplace::Placed;
    Sim s;s.add(100,0);for(uint64_t id=10;id<=15;++id)s.add(id,20.*double(id));
    s.run(4000);CHECK(s.bodies.made()==6);
    auto shown=s.shown;CHECK(shown.size()==6);
    // Player 15 is the nearest (10 m), 10 the farthest (60 m); each carries two cases on the back and one on an arm.
    for(auto& v:shown){CHECK(v.visible);v.render.state.position={double(16-v.id)*10,0,0};v.carried=Summary{{uint32_t(500+v.id),1,0,0,2,false},{7,2,0,0,1,false}};}
    auto at=[&](uint64_t id)->Shown& {for(auto& v:shown)if(v.id==id)return v;return shown.front();};
    auto pack=[](uint64_t id){return id==13?uint64_t(0):0x9000+id;};       // 13 wears no backpack copy
    auto keys=[](const std::vector<Carrier>& c){std::set<uint64_t> k;for(auto& x:c)k.insert(x.key);return k;};
    const std::array<double,3> viewer{0,0,0};Nearest n;
    auto c=carriers(shown,s.bodies,pack,true,&viewer,3,n);
    CHECK(c.size()==3&&(keys(c)==std::set<uint64_t>{15,14,12}));
    for(auto& x:c)CHECK(x.body==s.bodies.entity(x.key)&&x.pack==0x9000+x.key&&x.items.size()==2&&x.items[0].id==500+x.key&&!x.placed);
    CHECK(n.holds(12)&&!n.holds(11));
    // Hysteresis: 11 comes 1 m nearer than 12: 12 keeps its cases; KeepMetres nearer and more: 11 has them.
    at(11).render.state.position[0]=39;c=carriers(shown,s.bodies,pack,true,&viewer,3,n);CHECK((keys(c)==std::set<uint64_t>{15,14,12}));
    at(11).render.state.position[0]=37;c=carriers(shown,s.bodies,pack,true,&viewer,3,n);CHECK((keys(c)==std::set<uint64_t>{15,14,11}));
    // A hidden player has none, and the next one takes the place; a local game event: nobody.
    at(15).visible=false;c=carriers(shown,s.bodies,pack,true,&viewer,3,n);CHECK((keys(c)==std::set<uint64_t>{14,11,12}));
    CHECK(carriers(shown,s.bodies,pack,false,&viewer,3,n).empty());
    at(15).visible=true;
    // No limit reached: everybody with a backpack copy; never more than MaxCarriers; limit 0: nobody.
    c=carriers(shown,s.bodies,pack,true,&viewer,100,n);CHECK(c.size()==5&&!keys(c).count(13));
    CHECK(carriers(shown,s.bodies,pack,true,&viewer,0,n).empty());
    // Without a viewer: as listed.
    {Nearest fresh;c=carriers(shown,s.bodies,pack,true,nullptr,2,fresh);CHECK((keys(c)==std::set<uint64_t>{10,11}));}
    // Measured places: those cases, each with its place; a list that says nothing is carried: no carrier; nothing on
    // the back in the summary: no carrier.
    std::vector<Placed> places(3);for(size_t i=0;i<3;++i){places[i].item=900+uint32_t(i);places[i].variant=i==1;places[i].rel.position={0.1,0.2,0.3+double(i)};}
    at(14).places=places;at(15).places=std::vector<Placed>{};at(12).carried=Summary{{7,2,0,0,1,false}};
    {Nearest fresh;c=carriers(shown,s.bodies,pack,true,&viewer,8,fresh);CHECK((keys(c)==std::set<uint64_t>{14,11,10}));
     for(auto& x:c)if(x.key==14){CHECK(x.items.size()==3&&x.placed&&x.placed->size()==3&&x.items[1].id==901&&x.items[1].variant&&(*x.placed)[2].position[2]==2.3);}
                   else CHECK(!x.placed&&x.items.size()==2&&x.items[0].id==500+x.key);}
    // Many players near: never more than MaxCarriers.
    {std::vector<std::pair<uint64_t,double>> many;for(uint64_t k=1;k<=MaxCarriers+12;++k)many.push_back({k,double(k)});Nearest fresh;
     auto chosen=fresh.choose(many,MaxCarriers);size_t count=0;for(bool x:chosen)count+=x;CHECK(count==MaxCarriers&&chosen[0]&&!chosen[MaxCarriers]);}
}
void freezeAndGrace(){
    Sim s;s.add(100,0);auto& b=s.add(50,20);
    s.run(3000);auto body=s.bodies.entity(50);CHECK(body&&s.world.shown(body));
    auto frozenPos=s.world.of(body)->pose.position;
    // Frozen want keeps the body visible, posed at its frozen position, never driven or removed.
    Want w;w.key=50;w.freeze=true;
    for(int i=0;i<5;++i){s.now+=20;s.bodies.drive({w},s.world.anchor,s.now);}
    CHECK(s.bodies.entity(50)==body&&s.world.shown(body)&&s.world.of(body)->pose.position==frozenPos&&s.world.removes==0);
    // Freeze ignores a brand-new key (never makes a body while frozen).
    Want extra;extra.key=999;extra.freeze=true;
    s.bodies.drive({w,extra},s.world.anchor,s.now+1000);
    CHECK(s.bodies.entity(999)==0&&s.bodies.size()==1&&s.bodies.keys()==std::vector<uint64_t>{50});
    // Resume with grace=true: even without world.frame() stepping the mover, body stays driving (no yield).
    auto next=mod::puppet::fromState({frozenPos[0]+10,0,frozenPos[1]},0);
    Want r;r.key=50;r.goal=&next;r.grace=true;
    s.bodies.drive({r},s.world.anchor,s.now+1050);
    s.bodies.drive({r},s.world.anchor,s.now+1100);
    CHECK(s.bodies.driving()==1&&s.world.shown(body));
    (void)b;
}
}
int main(){
    bodyEvents();making();failedBodies();spreading();goneBodies();showing();labelling();wearing();undressing();carrying();freezeAndGrace();
    if(failures){std::fprintf(stderr,"others: %u failures\n",failures);return 1;}
    std::puts("others: bodies per player, labels, worn gear and carried cases hold");
    return 0;
}
