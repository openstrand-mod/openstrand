// The boss API's Director against a fake executor, and the whale controller fix against fake memory.
#include <cmath>
#include "xboxpins_test.h"
#include "bossapi.h"
#include "spawners.h"
#include "multiboss.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include "../common/test_support.h"
using namespace mod::bossapi;
namespace {
// The game as the Director sees it through the executor.
struct Game {
    std::array<uint32_t,Kinds> pool{};std::array<bool,Kinds> loading{},ready{};std::set<uint32_t> fights,entities;std::map<uint32_t,Kind> kinds;
    std::vector<std::string> calls;std::string logged;bool spawnRefuses=false,loadRefuses=false,endRefuses=false;std::map<uint32_t,std::string> fixes;std::map<uint32_t,int> held;bool anchorRefuses=false;
    Exec exec(){Exec x;
        x.load=[this](Kind k,uint32_t n,std::string& why){calls.push_back(std::string("load ")+name(k)+" "+std::to_string(n));if(loadRefuses){why="no";return Result::Refused;}
            pool[size_t(k)]=n;loading[size_t(k)]=true;return Result::Ok;};
        x.loaded=[this](Kind k,std::string&){if(!loading[size_t(k)])return Result::Refused;ready[size_t(k)]=true;return Result::Ok;};
        x.unload=[this](Kind k,std::string&){calls.push_back(std::string("unload ")+name(k));pool[size_t(k)]=0;loading[size_t(k)]=ready[size_t(k)]=false;return Result::Ok;};
        x.spawn=[this](uint32_t key,Kind k,const Vec3&,Behaviour b,std::string& why){calls.push_back(std::string("spawn ")+name(k)+" "+name(b));
            if(spawnRefuses){why="outside the territory";return Result::Refused;}
            if(!ready[size_t(k)]){why="not loaded";return Result::Refused;}
            size_t n=0;for(auto f:fights)if(kinds[f]==k)++n;
            if(n>=pool[size_t(k)]){why="no free actor";return Result::Refused;}
            fights.insert(key);kinds[key]=k;return Result::Ok;};
        x.entity=[this](uint32_t key)->uint64_t{return entities.count(key)?0x1000+key:0;};
        x.fighting=[this](uint32_t key){return fights.count(key)>0;};
        x.end=[this](uint32_t key,std::string& why){calls.push_back("end");if(endRefuses){why="busy";return Result::Refused;}fights.erase(key);entities.erase(key);return Result::Ok;};
        x.whaleFix=[this](uint32_t key){calls.push_back("fix");auto it=fixes.find(key);return it==fixes.end()?std::string("fixed"):it->second;};
        x.anchor=[this](uint32_t key,const Vec3&,bool on,std::string& why){calls.push_back(on?"anchor on":"anchor off");if(anchorRefuses){why="no";return Result::Refused;}held[key]=on?1:0;return Result::Ok;};
        x.anchored=[this](uint32_t key){auto it=held.find(key);return it==held.end()?0:it->second;};
        x.log=[this](const std::string& r){logged+=r;};
        return x;}
    size_t count(const std::string& c)const{size_t n=0;for(const auto& x:calls)if(x==c)++n;return n;}
};
constexpr uint64_t P=0x1000,M=0x2000;
struct Run {Director d;Game g;uint64_t now=10000;Look look{true,P,M};Run(){d.lingerMs=0;}
    void steps(int n){auto x=g.exec();for(int i=0;i<n;++i){d.step(look,x,now);now+=100;}}
    std::vector<uint32_t> place(Kind k,uint32_t n,Behaviour b=Behaviour::Roam){std::string why;Placement p;p.kind=k;p.count=n;p.behaviour=b;p.at={100,200,30};return d.place(p,why);}
    size_t in(State s){size_t n=0;for(const auto& [k,b]:d.bosses())if(b.state==s)++n;return n;}
};
// A fake whale entity with its controller component.
struct Mem : testsup::Memory {
    mod::discovery::Sampler sampler(){return mod::discovery::Sampler(reader(),B);}
    static constexpr uint64_t B=0x140000000,G=B+0x1100000,E=0x30000000,A=E+0x1000,C=E+0x2000,X=E+0x3000,PO=E+0x4000,PT=E+0x5000,PQ=E+0x6000;
    void type(uint64_t vt,uint64_t d){uint64_t fn=G+(vt&0xffff);put<uint64_t>(B+vt,fn);uint8_t b[8]={0x48,0x8d,0x05,0,0,0,0,0xc3};int32_t x=int32_t(B+d-(fn+7));std::memcpy(b+3,&x,4);put_bytes(fn,b,8);}
    void object(uint64_t at,uint64_t vt){zero(at,0x100);put<uint64_t>(at,B+vt);}
    Mem(){type(0x3e00000,ControllerType);type(0x3e00100,0x4c00000);type(0x3e00200,0x4d00000);
        object(E,0x3f00000);put<int32_t>(E+0x90,2);put<uint64_t>(E+0x98,A);put<uint64_t>(A,X);put<uint64_t>(A+8,C);
        object(X,0x3f00010);object(C,0x3e00000);put<uint64_t>(C+0x48,E);put<uint8_t>(C+ControllerPending,0);put<uint64_t>(C+ControllerParameter,PT);
        object(PO,0x3e00100);object(PT,0x3e00100);object(PQ,0x3e00200);}
    std::string fix(uint64_t own){auto s=sampler();return whaleFix(s,E,own,[this](uint64_t at,uint64_t v){put(at,v);});}
};
// The whale's OverridePosition against fake memory: the component found by its type, the message built and sent, the
// result checked; a wrong pin, a missing component, a message not taken: refused.
void anchorChecks(){
    Mem m;const uint64_t W=Mem::E+0x7000;
    m.type(0x3e00300,WhaleType);m.object(W,0x3e00300);for(uint64_t i=0x100;i<0x160;++i)m.bytes[W+i]=0;m.put<uint64_t>(W+0x48,Mem::E);
    m.put<int32_t>(Mem::E+0x90,3);m.put<uint64_t>(Mem::A+16,W);
    for(int i=0;i<24;++i)m.bytes[Mem::E+mod::game::Entity::Position+uint64_t(i)]=0;for(int i=0;i<36;++i)m.bytes[Mem::E+mod::game::Entity::Rotation+uint64_t(i)]=0;m.put<float>(Mem::E+mod::game::Entity::Rotation,1.f);
    const uint8_t handler[]={0x3d,0x54,0x0a,0x13,0x7e,0x0f,0x85,0x75,0x03,0x00,0x00,0x80,0x7a,0x18,0x00,0x74,0x55,0x48,0x8b,0x52,0x20};
    for(size_t i=0;i<sizeof handler;++i)m.bytes[Mem::B+OverrideHandler+i]=handler[i];
    const uint8_t sender[]={0x4c,0x8b,0xdc,0x53,0x55,0x57,0x48,0x83,0xec,0x50};for(size_t i=0;i<sizeof sender;++i)m.bytes[Mem::B+SendNotify+i]=sender[i];
    m.put<uint64_t>(Mem::B+NotifyVtable,Mem::B+NotifyType);
    // The game's handler, as the binary does it: +0x18 set copies 0x3c bytes into W+0xa0 and sets W+0x158; marks +0x8.
    NotifyMessage seen;double seenPos[3]{};float seenBasis0=0;bool take=true;
    auto send=[&](uint64_t e,NotifyMessage* msg){CHECK(e==Mem::E);seen=*msg;if(!take)return;
        if(msg->hash==OverridePosition){if(msg->payload&0xff){auto* tr=reinterpret_cast<const Transform*>(msg->transform);
            for(int i=0;i<3;++i){seenPos[i]=tr->position[i];m.put<double>(W+WhaleOverride+8*uint64_t(i),tr->position[i]);}seenBasis0=tr->basis[0];m.put<uint8_t>(W+WhaleOverrideOn,1);}
            else m.put<uint8_t>(W+WhaleOverrideOn,0);msg->consumed=1;}};
    auto s=m.sampler();std::string why;
    CHECK(whaleComponent(s,Mem::E,why)==W&&whaleAnchored(s,Mem::E)==0);
    CHECK(whaleAnchor(s,Mem::E,{500,600,40},true,send).empty());
    CHECK(seen.vtable==Mem::B+NotifyVtable&&seen.hash==OverridePosition&&seen.payload==1&&seenPos[0]==500&&seenPos[1]==600&&seenPos[2]==40&&seenBasis0==1.f&&whaleAnchored(s,Mem::E)==1);
    CHECK(whaleAnchor(s,Mem::E,{500,600,40},false,send).empty()&&seen.payload==0&&seen.transform==0&&whaleAnchored(s,Mem::E)==0);
    take=false;CHECK(whaleAnchor(s,Mem::E,{1,2,3},true,send).find("did not take")!=std::string::npos);take=true;
    // placeAt: the setter's prologue checked, the entity's own basis kept, the point as position, read back.
    {const uint8_t head[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x88,0x02,0x00,0x00};
     for(size_t i=0;i<sizeof head;++i)m.bytes[Mem::B+SetTransform+i]=head[i];
     float basis0=0;auto set=[&](uint64_t e,const Transform* tr){for(int i=0;i<3;++i)m.put<double>(e+mod::game::Entity::Position+8*uint64_t(i),tr->position[i]);basis0=tr->basis[0];};
     CHECK(placeAt(s,Mem::E,{1211,315,149},set).empty()&&m.get<double>(Mem::E+mod::game::Entity::Position)==1211&&basis0==1.f);
     CHECK(placeAt(s,Mem::E,{1211,315,149},[](uint64_t,const Transform*){}).empty());   // already there: reads back
     CHECK(placeAt(s,Mem::E,{900,315,149},[](uint64_t,const Transform*){}).find("read the point back")!=std::string::npos);
     m.bytes[Mem::B+SetTransform+2]=0;CHECK(placeAt(s,Mem::E,{1,2,3},set).find("differs")!=std::string::npos);}
    m.bytes[Mem::B+OverrideHandler+3]=0x14;CHECK(whaleAnchor(s,Mem::E,{1,2,3},true,send).find("differs")!=std::string::npos);m.bytes[Mem::B+OverrideHandler+3]=0x13;
    m.object(W,0x3e00100);m.put<uint64_t>(W+0x48,Mem::E);CHECK(whaleAnchor(s,Mem::E,{1,2,3},true,send).find("DSCatcherWhaleComponent")!=std::string::npos);
}
// The quad trace: armed at the first frame, a line for each move over 0.5 m with the changed fields, a verdict at the end.
void quadChecks(){
    QuadTrace t;QuadFrame f;f.entity=true;f.component=true;f.record=true;f.comp.assign(16,0);f.rec.assign(4,0);f.pos[0]=1170;f.pos[1]=337;
    CHECK(t.step(f,1000).size()==1);                        // armed
    f.pos[0]=1171;f.comp[3]=7;f.actor=true;f.actorPos[0]=1171;f.actorPos[1]=337;auto l=t.step(f,1050);
    CHECK(l.size()==1&&l[0].find("moved 1.00 m")!=std::string::npos&&l[0].find("+0x18")!=std::string::npos&&l[0].find("(= entity)")!=std::string::npos);
    f.pos[0]=1171.2;CHECK(t.step(f,1100).empty());          // under 0.5 m: no line
    f.pos[0]=1175;f.comp[3]=8;f.actorPos[0]=1175;t.step(f,1150);
    auto end=t.step(f,1000+QuadTrace::WindowMs);CHECK(t.done()&&end.size()==1&&end[0].find("outside both clamp sites")!=std::string::npos&&end[0].find("actor's transform")!=std::string::npos&&end[0].find("+0x18 (2)")!=std::string::npos);
}
// The whale hold's pins on the Xbox build: the tables name the Xbox app's own bytes (and refuse the pinned ones there), the
// hold reaches past its pin checks on those bytes, and is refused on the pinned bytes standing in the Xbox image.
void xboxPins(){
    CHECK(anchorTable().size()==2&&mod::xboxpins::withXbox(anchorTable())==2&&mod::xboxpins::problems(anchorTable()).empty());
    CHECK(placeTable().size()==1&&mod::xboxpins::withXbox(placeTable())==1&&mod::xboxpins::problems(placeTable()).empty());
    auto img=std::make_unique<mod::fakexbox::Image>();img->put(anchorTable());img->put(placeTable());img->pointer(NotifyVtable,NotifyType);
    const std::string anchored=whaleAnchor(img->sampler,0x1000,{1,2,3},true,[](uint64_t,NotifyMessage*){});
    CHECK(anchored.find("differs")==std::string::npos&&anchored.find("components are unreadable")!=std::string::npos);
    const std::string placed=placeAt(img->sampler,0x1000,{1,2,3},[](uint64_t,const Transform*){});
    CHECK(placed.find("differs")==std::string::npos&&placed.find("transform is unreadable")!=std::string::npos);
    auto steam=std::make_unique<mod::fakexbox::Image>();
    for(const auto& p:anchorTable()){auto q=p;q.builds.clear();steam->put(q);}for(const auto& p:placeTable()){auto q=p;q.builds.clear();steam->put(q);}steam->pointer(NotifyVtable,NotifyType);
    CHECK(whaleAnchor(steam->sampler,0x1000,{1,2,3},true,[](uint64_t,NotifyMessage*){}).find("differs")!=std::string::npos);
    CHECK(placeAt(steam->sampler,0x1000,{1,2,3},[](uint64_t,const Transform*){}).find("differs")!=std::string::npos);
}
void checks(){
    xboxPins();
    // Three titans that hold: one load with room to grow (PoolHeadroom), then one spawn per tick, each fighting once it
    // has an entity: present only then (coming before).
    // Keys: past KeySpan placements they come round again, never onto a boss still known; ended bosses are forgotten,
    // the oldest first, beyond KeepEnded, so the table does not grow with every placement.
    {Run r;auto held=r.place(Kind::Titan,1,Behaviour::Hold);CHECK(held.size()==1&&held[0]==KeyBase);
     std::string why;uint32_t last=0;bool clash=false,grew=false;
     for(uint32_t i=0;i<KeySpan+10;++i){auto k=r.place(Kind::Titan,1);if(k.size()!=1||k[0]==held[0]){clash=true;break;}last=k[0];r.d.release(k[0],why);
         if(r.d.bosses().size()>KeepEnded+2){grew=true;break;}}
     CHECK(!clash&&!grew&&last!=held[0]);
     CHECK(r.d.coming(held[0])&&r.d.bosses().at(held[0]).state==State::Queued);
     CHECK(r.d.bosses().size()<=KeepEnded+2);
     CHECK(r.d.bosses().count(last)&&r.d.bosses().at(last).state==State::Gone); }
    {Run r;auto keys=r.place(Kind::Titan,3,Behaviour::Hold);CHECK(keys.size()==3&&keys[0]==KeyBase);CHECK(!r.d.present(keys[0])&&r.d.coming(keys[0]));
     r.steps(80);CHECK(!r.d.present(keys[0])&&r.d.coming(keys[0]));CHECK(r.g.count("load titan 8")==1&&r.g.count("spawn titan hold")==3&&r.in(State::Spawning)==3);
     for(auto k:keys)r.g.entities.insert(k);
     r.steps(2);CHECK(r.in(State::Fighting)==3&&r.d.present(keys[0])&&!r.d.coming(keys[0]));
     // Released: ended by id, then the load given back once none is left.
     CHECK(r.d.releaseAll()==3);r.steps(10);CHECK(r.g.count("end")==3&&r.in(State::Gone)==3&&r.g.count("unload titan")==1&&!r.d.loaded(Kind::Titan));}
    // Speed: an arena kept a while after its last boss (the next one asked at once), then given back; a preload loads it
    // ahead of any boss.
    {Run r;r.d.lingerMs=LingerMs;auto a=r.place(Kind::Titan,1);r.steps(80);r.g.entities.insert(a[0]);r.steps(2);std::string why;r.d.release(a[0],why);r.steps(80);
     CHECK(r.g.count("unload titan")==0&&r.d.busy());auto b=r.place(Kind::Titan,1);r.steps(5);CHECK(r.g.count("load titan 8")==1&&r.g.count("spawn titan roam")==2);
     r.d.release(b[0],why);r.steps(int(LingerMs/100)+40);CHECK(r.g.count("unload titan")==1);}
    {Run r;r.d.lingerMs=LingerMs;r.d.poolHeadroom=24;r.d.hold(Kind::Quad);r.steps(80);CHECK(r.g.count("load quad 24")==1&&r.d.census().find("room 24")!=std::string::npos);
     r.d.releaseHolds();r.steps(5);CHECK(r.g.count("unload quad")==1&&!r.d.hasLoad(Kind::Quad));}
    {Run r;r.d.preload(Kind::Octopus,r.now);CHECK(r.d.busy());r.steps(80);CHECK(r.g.count("load octopus 8")==1&&r.d.loaded(Kind::Octopus));
     auto o=r.place(Kind::Octopus,1);r.steps(5);CHECK(r.g.count("spawn octopus roam")==1&&r.g.count("load octopus 8")==1);}
    // Titans placed one at a time (live sc3): they join the first one's load, no reload.
    {Run r;auto a=r.place(Kind::Titan,1);r.steps(80);r.g.entities.insert(a[0]);r.steps(2);
     auto b=r.place(Kind::Titan,1);auto c=r.place(Kind::Titan,1);r.steps(40);
     CHECK(r.g.count("load titan 8")==1&&r.g.count("unload titan")==0&&r.g.count("spawn titan roam")==3&&r.in(State::Queued)==0);}
    // More than the pool while bosses of the kind live: no reload while one is alive; then the pool is raised by a reload.
    {Run r;auto first=r.place(Kind::Titan,2);r.steps(80);for(auto k:first)r.g.entities.insert(k);r.steps(2);
     r.place(Kind::Titan,9);r.steps(40);CHECK(r.g.count("unload titan")==0&&r.in(State::Queued)==9);   // 11 wanted, pool 8, two alive
     std::string why;for(auto k:first)r.d.release(k,why);r.steps(120);
     CHECK(r.g.count("unload titan")==1&&r.g.count("load titan 9")==1&&r.in(State::Spawning)==9);}
    // Whales one at a time: the second is asked only after the first has its entity and its controller was checked.
    {Run r;auto keys=r.place(Kind::Whale,2);r.steps(80);CHECK(r.g.count("spawn whale roam")==1&&r.in(State::Queued)==1);
     r.g.entities.insert(keys[0]);r.steps(3);CHECK(r.g.count("fix")==1&&r.g.count("spawn whale roam")==2);
     r.g.fixes[keys[1]]="its setup has not run yet (+0x69 set)";r.g.entities.insert(keys[1]);r.steps(3);CHECK(r.g.count("fix")>=2&&r.in(State::Fighting)==2);
     r.g.fixes.erase(keys[1]);r.steps(2);CHECK(r.d.bosses().at(keys[1]).fixed);}
    // A whale holds through its OverridePosition: set once its controller was checked, set again when the game clears it,
    // cleared before its release; a refused hold is tried again.
    {Run r;auto k=r.place(Kind::Whale,1,Behaviour::Hold);CHECK(k.size()==1);r.steps(80);r.g.entities.insert(k[0]);r.steps(3);
     CHECK(r.g.count("fix")==1&&r.g.count("anchor on")==1&&r.d.bosses().at(k[0]).anchored);
     r.steps(30);CHECK(r.g.count("anchor on")==1);                         // still set: not sent again
     r.g.held[k[0]]=0;r.steps(15);CHECK(r.g.count("anchor on")==2&&r.d.bosses().at(k[0]).rearms==1);   // MsgSetGameActorId cleared it
     std::string why;r.d.release(k[0],why);r.steps(5);CHECK(r.g.count("anchor off")==1&&r.g.count("end")==1&&r.in(State::Gone)==1);}
    {Run r;r.g.anchorRefuses=true;auto k=r.place(Kind::Whale,1,Behaviour::Hold);r.steps(80);r.g.entities.insert(k[0]);r.steps(30);
     CHECK(r.g.count("anchor on")>=2&&!r.d.bosses().at(k[0]).anchored&&r.d.bosses().at(k[0]).why.find("hold:")==0);
     size_t lines=0;for(size_t p=0;(p=r.g.logged.find("hold not set",p))!=std::string::npos;++p)++lines;CHECK(lines==1&&r.g.logged.find("whale hold not set")!=std::string::npos);}   // once per reason, its kind's name
    // A roaming whale is never anchored; a world change forgets a held one without a call.
    {Run r;auto k=r.place(Kind::Whale,1);r.steps(80);r.g.entities.insert(k[0]);r.steps(20);CHECK(r.g.count("anchor on")==0);}
    {Run r;auto k=r.place(Kind::Whale,1,Behaviour::Hold);r.steps(80);r.g.entities.insert(k[0]);r.steps(3);r.look.porter=0x9999;r.steps(5);CHECK(r.g.count("anchor off")==0);}
    // The count is bounded; a refused spawn retries, then is refused for good.
    {Run r;CHECK(r.place(Kind::Titan,MaxBosses).size()==MaxBosses);CHECK(r.place(Kind::Titan,1).empty());}
    {Run r;r.g.spawnRefuses=true;r.place(Kind::Titan,1);r.steps(50);CHECK(r.in(State::Queued)==1);r.steps(400);CHECK(r.in(State::Refused)==1&&r.g.count("unload titan")==1);}
    {Run r;r.g.loadRefuses=true;r.place(Kind::Titan,2);r.steps(60);CHECK(r.in(State::Refused)==2&&r.g.count("spawn titan roam")==0);}
    // A release that is refused is tried again (at most ReleaseMs); a fight the game ended is still released once, so its
    // territory is dropped and the load can be given back (live wh2).
    {Run r;auto k=r.place(Kind::Titan,1);r.steps(80);r.g.endRefuses=true;std::string why;r.d.release(k[0],why);r.steps(20);CHECK(r.g.count("end")>=2&&r.in(State::Releasing)==1);
     r.g.endRefuses=false;r.steps(20);CHECK(r.in(State::Gone)==1);}
    {Run r;auto k=r.place(Kind::Titan,1);r.steps(80);r.g.fights.clear();r.steps(5);CHECK(r.in(State::Gone)==1&&r.g.count("end")==1);
     r.steps(40);CHECK(r.g.count("unload titan")==1);}
    {Run r;auto k=r.place(Kind::Titan,1);r.steps(80);r.g.endRefuses=true;std::string why;r.d.release(k[0],why);r.steps(int(ReleaseMs/100)+20);
     CHECK(r.in(State::Gone)==1&&r.d.bosses().at(k[0]).why.find("timed out")!=std::string::npos);}
    // Another world: every boss forgotten (no end in the new world), the old load given back once it settled.
    {Run r;r.place(Kind::Titan,2);r.steps(80);CHECK(r.in(State::Spawning)==2);r.look.manager=M+0x100;r.steps(3);
     CHECK(r.in(State::Gone)==2&&r.g.count("end")==0);r.steps(80);CHECK(r.g.count("unload titan")==1);}
    {Run r;r.place(Kind::Titan,2);r.steps(80);r.look.manager=M+0x100;r.g.fights.clear();r.steps(1);r.place(Kind::Titan,1);r.steps(120);   // a boss asked in the new world: the old load first
     size_t unload=r.g.calls.size(),load=0;for(size_t i=0;i<r.g.calls.size();++i){if(r.g.calls[i]=="unload titan"&&unload==r.g.calls.size())unload=i;if(r.g.calls[i]=="load titan 8")load=i;}
     CHECK(unload<r.g.calls.size()&&load>unload&&r.in(State::Spawning)==1);}
    {Run r;r.place(Kind::Titan,1);r.look.loaded=false;r.steps(80);CHECK(r.g.calls.empty());}   // nothing while the world is not loaded
    // A Game Over with the world standing (live gm1): the whale releasing is forgotten at once, no end in the dying
    // world; a titan asked meanwhile waits for the next world, after the old load is given back.
    {Run r;auto w=r.place(Kind::Whale,1);r.steps(80);r.g.entities.insert(w[0]);r.steps(3);std::string why;r.d.release(w[0],why);
     r.g.endRefuses=true;r.steps(2);r.look.loaded=false;r.look.gameOver=true;r.steps(1);
     CHECK(r.in(State::Gone)==1&&r.d.bosses().at(w[0]).why.find("Game Over")!=std::string::npos);
     const size_t ends=r.g.count("end");auto t=r.place(Kind::Titan,2);r.steps(50);CHECK(r.in(State::Queued)==2&&r.g.count("end")==ends);
     r.look.gameOver=false;r.look.loaded=true;r.g.endRefuses=false;r.g.fights.clear();r.steps(150);
     CHECK(r.g.count("unload whale")==1&&r.g.count("load titan 8")==1&&r.in(State::Spawning)==2);}
    // The whale controller: set to the fight's own parameter only when its setup ran and +0xd8 names a parameter of its class.
    {Mem m;CHECK(m.fix(Mem::PO)=="fixed"&&m.get<uint64_t>(Mem::C+ControllerParameter)==Mem::PO);CHECK(m.fix(Mem::PO)=="ok");}
    {Mem m;m.put<uint8_t>(Mem::C+ControllerPending,1);CHECK(m.fix(Mem::PO).find("setup")!=std::string::npos&&m.get<uint64_t>(Mem::C+ControllerParameter)==Mem::PT);}
    {Mem m;m.put<uint64_t>(Mem::C+ControllerParameter,Mem::PQ);CHECK(m.fix(Mem::PO).find("left alone")!=std::string::npos&&m.get<uint64_t>(Mem::C+ControllerParameter)==Mem::PQ);}
    {Mem m;m.put<uint64_t>(Mem::X,Mem::B+0x3e00000);m.put<uint64_t>(Mem::X+0x48,Mem::E);CHECK(m.fix(Mem::PO).find("2 DSStrandObject")!=std::string::npos&&m.get<uint64_t>(Mem::C+ControllerParameter)==Mem::PT);}
    // The lab lines.
    {auto c=parse("bossplace whale 1 1 2 3 hold 6 run","run");CHECK(c&&c->placement.behaviour==Behaviour::Hold&&c->placement.radius==6);
     auto d=parse("bossplace quad 1 1 2 3 hold radius 15 run","run");CHECK(d&&d->placement.radius==15);CHECK(!parse("bossplace quad 1 1 2 3 hold 0 run","run"));
     Run r;Placement p;p.kind=Kind::Whale;p.behaviour=Behaviour::Hold;std::string why;CHECK(r.d.place(p,why).size()==1&&r.d.bosses().begin()->second.radius==HoldRadius);}
    {auto c=parse("bossplace titan 10 1 2 3 hold spread 25 run","run");CHECK(c&&c->verb==Verb::Place&&c->placement.count==10&&c->placement.behaviour==Behaviour::Hold&&c->placement.spread==25&&c->placement.at[2]==3);}
    {auto c=parse("bossplace whale 2 -5.5 6 7 run","run");CHECK(c&&c->placement.kind==Kind::Whale&&c->placement.behaviour==Behaviour::Roam&&c->placement.spread<0);}
    CHECK(parse("bossrelease all run","run")->all&&*parse("bossrelease 0xf00003 run","run")->key==0xf00003&&parse("bosses run","run")->verb==Verb::Census);
    for(auto t:{"bossplace titan 0 1 2 3 run","bossplace titan 65 1 2 3 run","bossplace dragon 1 1 2 3 run","bossplace titan 1 1 2 run","bossplace titan 1 1 2 x run",
                "bossplace titan 1 1 2 3 sideways run","bossplace titan 1 1 2 3 spread run","bossplace titan 1 nan 2 3 run","bossplace titan 1 1 2 3","bossrelease 12 run","bosses 1 run"})CHECK(!parse(t,"run"));
    // The octopus and the quad hold through the mover clamp: anchored once fighting with an entity, cleared at release;
    // toward stays the titan path's.
    {Run r;auto o=r.place(Kind::Octopus,1,Behaviour::Hold);auto q=r.place(Kind::Quad,1,Behaviour::Hold);CHECK(o.size()==1&&q.size()==1&&r.place(Kind::Quad,1,Behaviour::Toward).empty());
     r.steps(150);CHECK(r.g.count("spawn octopus roam")==0&&r.g.count("spawn octopus hold")==1&&r.g.count("spawn quad hold")==1);
     r.g.entities.insert(o[0]);r.g.entities.insert(q[0]);r.steps(5);CHECK(r.g.count("anchor on")==2&&r.d.bosses().at(o[0]).anchored&&r.d.bosses().at(q[0]).anchored);
     CHECK(r.d.releaseAll()==2);r.steps(20);CHECK(r.g.count("anchor off")==2&&r.in(State::Gone)==2);}
    // A held quad's fight the game ends is over (its territory is kept large instead: heldTerritory); the ghost holds;
    // a route or follow is the titan's only.
    {Run r;auto q=r.place(Kind::Quad,1,Behaviour::Hold);r.steps(150);r.g.entities.insert(q[0]);r.steps(5);
     r.look.porterKnown=true;r.look.porterAt={300,200,30};r.g.fights.erase(q[0]);r.g.entities.erase(q[0]);r.steps(4);
     CHECK(r.d.bosses().at(q[0]).state==State::Gone&&r.g.logged.find("with the porter 200 m from its point")!=std::string::npos);}
    CHECK(heldTerritory(140)==HeldTerritoryM&&heldTerritory(260)==HeldTerritoryM&&heldTerritory(500)==500&&heldTerritory(140,true)==LedTerritoryM);
    CHECK(clampHeld(Kind::Ghost)&&clampHeld(Kind::Quad)&&!clampHeld(Kind::Whale)&&!clampHeld(Kind::Titan));
    {Run r;auto g=r.place(Kind::Ghost,1,Behaviour::Hold);CHECK(g.size()==1);r.steps(150);r.g.entities.insert(g[0]);r.steps(5);CHECK(r.g.count("anchor on")==1);}
    {Director d;std::string why;Placement p;p.kind=Kind::Titan;p.route={{0,0,0},{10,0,0},{10,10,0}};CHECK(d.place(p,why).size()==1&&d.bosses().begin()->second.route.size()==3);
     p.kind=Kind::Quad;CHECK(d.place(p,why).empty()&&why.find("titan's own path")!=std::string::npos);
     p.kind=Kind::Titan;p.route={{0,0,0}};CHECK(d.place(p,why).empty());p.route.clear();p.follow=true;CHECK(d.place(p,why).size()==1&&d.bosses().rbegin()->second.follow);
     p.route={{0,0,0},{1,1,1}};CHECK(d.place(p,why).empty());}
    // A despawn is done within one step for every boss asked (instant despawn), each with its time.
    {Run r;auto k=r.place(Kind::Titan,3);r.steps(150);for(auto x:k)r.g.entities.insert(x);r.steps(5);CHECK(r.in(State::Fighting)==3);
     CHECK(r.d.releaseAll()==3);r.steps(1);CHECK(r.in(State::Gone)==3&&r.g.count("end")==3);
     size_t n=0;for(size_t p=0;(p=r.g.logged.find("titan despawned in ",p))!=std::string::npos;++p)++n;CHECK(n==3&&r.g.logged.find("despawned in 100 ms")!=std::string::npos);}
    // A refused arena load refuses the queued bosses with why, logged, and readable (the registry's group refused).
    {Run r;r.g.loadRefuses=true;auto k=r.place(Kind::Octopus,1,Behaviour::Hold);r.steps(80);
     CHECK(r.d.bosses().at(k[0]).state==State::Refused&&r.g.logged.find("octopus refused: the arena load was refused")!=std::string::npos&&!r.d.refusedWhy(k[0]).empty());}
    // A drawn route of any length as a titan's path: at most MaxRouteNodes kept, ends kept, a loop closed.
    {std::vector<Vec3> pts;for(int i=0;i<100;++i)pts.push_back({double(i),0,0});
     auto r=titanRoute(pts,false);CHECK(r.size()==MaxRouteNodes&&r.front()[0]==0&&r.back()[0]==99);
     r=titanRoute(pts,true);CHECK(r.size()==MaxRouteNodes&&r.front()==r.back()&&r[r.size()-2][0]==99);
     r=titanRoute({{0,0,0},{5,0,0},{5,5,0}},true);CHECK(r.size()==4&&r.back()==r.front());CHECK(titanRoute({{0,0,0},{5,0,0}},false).size()==2);}
    // Trap options: the private parameter's bytes (life, abandon distance, weather, no event rain), the titan's scale,
    // the kinds that take them.
    {std::vector<uint8_t> b(0xc0,0);auto put=[&](uint64_t at,float v){std::memcpy(b.data()+at,&v,4);};auto get=[&](uint64_t at){float v;std::memcpy(&v,b.data()+at,4);return v;};
     put(ParamActive,140);put(ParamMinSpawn,30);put(ParamMaxLife,1000);b[ParamSpawnAtEvent]=1;
     TrapOptions o;o.life=150;o.weather=1;auto w=privateParam(b,o,HeldTerritoryM);
     CHECK(get(ParamMaxLife)==1500&&get(ParamActive)==400&&get(ParamMinSpawn)==30&&b[ParamWeatherOff]==1&&b[ParamSpawnAtEvent]==0);
     CHECK(w.find("MaxLife 1000 -> 1500")!=std::string::npos&&w.find("140 -> 400")!=std::string::npos&&w.find("weather off")!=std::string::npos);
     TrapOptions e;e.encounter=20;put(ParamActive,140);privateParam(b,e,0);CHECK(get(ParamActive)==20&&get(ParamMinSpawn)==20);
     std::vector<uint8_t> c(0xc0,0);CHECK(privateParam(c,TrapOptions{},0)=="as the kind's");std::vector<uint8_t> small(8);CHECK(privateParam(small,o,0)=="too small");
     CHECK(titanScale(0.5f,200)==0.25f&&titanScale(1.f,50)==2.f);
     Director d;std::string why;Placement p;p.kind=Kind::Quad;p.opts.dive=0;CHECK(d.place(p,why).empty()&&why.find("whale's")!=std::string::npos);
     p.kind=Kind::Whale;CHECK(d.place(p,why).size()==1&&d.bosses().begin()->second.opts.dive==0);
     Placement t2;t2.opts.encounter=50;CHECK(d.place(t2,why).empty());t2.opts.encounter=0;t2.opts.life=5;CHECK(d.place(t2,why).empty());
     TrapOptions none;CHECK(!none.any());none.calm=true;CHECK(none.any());}
    // The parameter's type and size, and a component of one exact type, from fake memory.
    {Mem m;const uint64_t P=Mem::E+0x9000,Q=Mem::E+0x9100,C=Mem::E+0x9200;
     m.type(0x3e00400,ParamType);m.object(P,0x3e00400);m.put<uint32_t>(Mem::B+ParamType+0x14,0xc0);
     auto s=m.sampler();std::string why;CHECK(paramSize(s,P,why)==0xc0);
     m.type(0x3e00500,0x4d10000);m.object(Q,0x3e00500);m.put<uint16_t>(Mem::B+0x4d10000+6,1);m.put<uint64_t>(Mem::B+0x4d10000+0x60,Mem::B+0x4d20000);m.put<uint64_t>(Mem::B+0x4d20000,Mem::B+ParamType);
     m.put<uint32_t>(Mem::B+0x4d10000+0x14,0x100);s=m.sampler();CHECK(paramSize(s,Q,why)==0x100);   // a derived parameter: its own size
     m.put<uint64_t>(Mem::B+0x4d20000,Mem::B+0x4d30000);s=m.sampler();CHECK(paramSize(s,Q,why)==0&&why.find("not a DSCatcherParameterBaseResource")!=std::string::npos);
     m.type(0x3e00600,BaseComponentType);m.object(C,0x3e00600);m.put<uint64_t>(C+0x48,Mem::E);m.put<int32_t>(Mem::E+0x90,3);m.put<uint64_t>(Mem::A+16,C);
     s=m.sampler();CHECK(componentOf(s,Mem::E,BaseComponentType,why)==C&&!componentOf(s,Mem::E,TitanDamageType,why));}
    // putBack: on the circle at its own height when outside; nothing inside.
    {CHECK(!putBack({0,0,0},{6,8,5},10));auto p=putBack({0,0,0},{30,40,5},10);CHECK(p&&std::fabs((*p)[0]-6)<1e-12&&std::fabs((*p)[1]-8)<1e-12&&(*p)[2]==5);
     CHECK(!putBack({0,0,0},{30,40,5},0));}
    // Their own arena loads (pool by kind), roaming.
    {Run r;
     auto o=r.place(Kind::Octopus,2);auto q=r.place(Kind::Quad,3);CHECK(o.size()==2&&q.size()==3);r.steps(120);
     CHECK(r.g.count("load octopus 8")==1&&r.g.count("load quad 8")==1&&r.g.count("spawn octopus roam")==2&&r.g.count("spawn quad roam")==3);
     CHECK(r.d.releaseAll()==5);r.steps(40);CHECK(r.g.count("unload octopus")==1&&r.g.count("unload quad")==1&&r.in(State::Gone)==5);}
    {auto c=parse("bossplace octopus 2 1 2 3 spread 50 run","run");CHECK(c&&c->placement.kind==Kind::Octopus&&c->placement.count==2&&c->placement.spread==50);
     CHECK(kindNamed("quad")==Kind::Quad&&catcherType(Kind::Octopus)==0&&catcherType(Kind::Quad)==1&&kindNamed("ghost")==Kind::Ghost&&catcherType(Kind::Ghost)==4);}
    // The ghost: one at a time (its unit's pool is 1), roaming or held, never toward.
    {Run r;CHECK(r.place(Kind::Ghost,2).empty()&&r.place(Kind::Ghost,1,Behaviour::Toward).empty());CHECK(r.place(Kind::Ghost,1).size()==1&&r.place(Kind::Ghost,1).empty());
     r.steps(80);CHECK(r.g.count("load ghost 1")==1&&r.g.count("spawn ghost roam")==1);}
    // The group's points: a ring of the spread around the point.
    {Placement p;p.count=4;p.at={0,0,5};p.spread=10;auto v=points(p);CHECK(v.size()==4&&std::abs(v[0][0]-10)<1e-9&&std::abs(v[1][1]-10)<1e-9&&v[2][2]==5);}
}
}
// The ghost's end, frame by frame: the reader on a fake manager, and the verdict each path's traces give.
void ghostTrace(){
    namespace mb=mod::multiboss;Mem w;const uint64_t B=Mem::B,C=0x31000000,RA=C+0x1000,EN=0x32000000,CA=EN+0x1000,CO=EN+0x2000,T=0x33000000,
        M=0x34000000,UA=M+0x1000,U=M+0x2000,R=M+0x3000,AA=M+0x4000,ACT=M+0x5000,SL=M+0x6000;
    for(uint64_t a:{C,RA,EN,CO,T,M,U,R,ACT,SL})for(uint64_t i=0;i<0x300;++i)w.bytes[a+i]=0;
    w.put<uint64_t>(B+mb::CatcherSlot,C);w.put<int32_t>(C+mb::Records,2);w.put<uint64_t>(C+mb::RecordArray,RA);
    w.put<uint32_t>(RA+mb::RecordId,0xd000);w.put<uint32_t>(RA+mb::RecordSize+mb::RecordId,0xe000);w.put<uint64_t>(RA+mb::RecordSize+mb::RecordEntity,EN+0x20);
    w.put<uint64_t>(RA+mb::RecordSize+mb::RecordTerritory,T);w.put<uint64_t>(T+mod::game::DSCatcherTerritoryLocator::Scene,0x5000);
    w.put<int32_t>(EN+mb::EntityComponents,1);w.put<uint64_t>(EN+mb::EntityComponentArray,CA);w.put<uint64_t>(CA,CO);w.put<uint64_t>(CO,B+mod::game::DSCatcherBaseComponent::Vtable);w.put<uint64_t>(CO+mb::ComponentEntity,EN);
    w.put<uint32_t>(CO+mod::game::DSCatcherBaseComponent::Id,0xe000);w.put<uint8_t>(CO+mod::game::DSCatcherBaseComponent::EndSent,1);w.put<float>(CO+mod::game::DSCatcherBaseComponent::Annihilation,2.5f);
    w.put<uint64_t>(B+mb::ActorSlot,M);w.put<int32_t>(M+mb::Units,1);w.put<uint64_t>(M+mb::UnitArray,UA);w.put<uint64_t>(UA,U);w.put<uint64_t>(U,B+mb::CatcherUnitClass);
    w.put<uint64_t>(U+mb::UnitResource,R);w.put<uint8_t>(R+mb::ResourceType,4);w.put<uint64_t>(U+mb::UnitActors,AA);w.put<uint64_t>(AA,ACT);w.put<uint8_t>(ACT+mb::ActorLive,1);
    w.put<int32_t>(U+mb::UnitSlots,1);w.put<uint64_t>(U+mb::UnitSlotArray,SL);w.put<uint8_t>(SL+mb::SlotState,4);
    {auto f=readGhostFrame(w.sampler(),0xe000);
     CHECK(f.record&&f.entity==EN&&f.territory==T&&f.scene==0x5000&&f.records==2&&f.component&&f.componentId==0xe000&&f.endSent==1&&f.timer==2.5f&&f.actor==ACT&&f.actorLive==1&&f.slotState==4);
     CHECK(!readGhostFrame(w.sampler(),0xf000).record);}
    GhostFrame a;a.record=true;a.entity=EN;a.records=1;a.component=true;a.componentFight=0x77;a.componentId=0xe000;a.timer=3;a.actor=ACT;a.actorLive=1;a.slotState=4;
    // The update's timer: +0x265, C+0x2cc, +0x274 and the record's +0xf0, then the record gone.
    {GhostTrace t;CHECK(t.step(GhostFrame{},0).empty());CHECK(t.step(a,100).size()==1);
     auto b=a;b.timer=0;b.timerDone=1;b.managerFlag=1;b.endSent=1;b.ended=1;CHECK(t.step(b,116).size()==1);
     auto c=b;c.record=false;c.entity=0;c.records=0;auto l=t.step(c,133);CHECK(l.size()==2&&l[1].find("record gone at +33 ms")!=std::string::npos);
     CHECK(t.step(c,600).empty()&&!t.done());l=t.step(c,1140);CHECK(t.done()&&l.size()==1&&l[0].find("timer +0x290 ran out")!=std::string::npos);}
    // The entity's exit first: +0x58 zeroed while the record runs, then the record gone.
    {GhostTrace t;t.step(a,0);auto b=a;b.componentId=0;b.slotState=5;t.step(b,16);auto c=b;c.record=false;t.step(c,32);
     CHECK(t.verdict().find("the entity went first")==0&&t.verdict().find("state 5")!=std::string::npos);}
    // The record still running after the window: the trace ends without a verdict.
    {GhostTrace t;t.step(a,0);auto l=t.step(a,GhostTrace::WindowMs);CHECK(t.done()&&l.size()==1&&l[0].find("still runs")!=std::string::npos);}
}
// A placed fight's cleared sphere taken out (its point spawnable again); the others kept, in order.
void spheres(){
    namespace sp=mod::spawners;Mem w;const uint64_t B=Mem::B,C=0x31000000,D=C+0x1000;
    for(uint64_t i=0;i<0x200;++i){w.bytes[C+i]=0;w.bytes[D+i]=0;}
    w.put<uint64_t>(B+mod::game::DSCatcherManager::Slot,C);w.put<int32_t>(C+mod::game::DSCatcherManager::ClearedCount,3);w.put<uint64_t>(C+mod::game::DSCatcherManager::Cleared,D);
    const sp::Sphere a{700.f,252.f,260.f,290.f},b{100.f,100.f,230.f,120.f},c{700.5f,252.2f,140.f,10.f};
    w.put(D,a);w.put(D+16,b);w.put(D+32,c);
    auto poke=[&](uint64_t at,const void* from,size_t n){for(size_t i=0;i<n;++i)w.bytes[at+i]=static_cast<const uint8_t*>(from)[i];};
    CHECK(removeSpheresAt(w.sampler(),{},poke)==0);
    CHECK(removeSpheresAt(w.sampler(),{Vec3{700,252,160}},poke)==2&&w.get<int32_t>(C+mod::game::DSCatcherManager::ClearedCount)==1&&w.get<sp::Sphere>(D)==b);
    CHECK(removeSpheresAt(w.sampler(),{Vec3{700,252,160}},poke)==0);
    PlacedSpheres p;p.mark({700,252,160},1000);p.mark({700.4,252,160},2000);CHECK(p.centres(2000).size()==1);
    CHECK(p.centres(2000+SphereKeepMs).size()==1&&p.centres(2001+SphereKeepMs).empty());
}
// scenefog off: a placed fight's parameter that reads 0 set to 1; one the game set already left alone; put back once no
// placed fight uses it, and at scenefog on.
void sceneFog(){
    std::map<uint64_t,uint8_t> m{{0x1000+ParameterNoWeather,0},{0x2000+ParameterNoWeather,1},{0x3000+ParameterNoWeather,0}};
    auto read=[&](uint64_t at,uint8_t& v){auto it=m.find(at);if(it==m.end())return false;v=it->second;return true;};
    auto write=[&](uint64_t at,uint8_t v){m[at]=v;};
    SceneFog f;CHECK(f.step({0x1000},read,write).empty()&&m[0x1000+ParameterNoWeather]==0);   // on: nothing
    f.want(true);auto l=f.step({0x1000,0x2000,0x3000},read,write);
    CHECK(l.size()==2&&m[0x1000+ParameterNoWeather]==1&&m[0x3000+ParameterNoWeather]==1&&f.set().size()==2);
    l=f.step({0x1000,0x2000},read,write);CHECK(l.size()==1&&m[0x3000+ParameterNoWeather]==0&&m[0x2000+ParameterNoWeather]==1);   // 0x3000's fight ended
    f.want(false);f.step({0x1000,0x2000},read,write);CHECK(m[0x1000+ParameterNoWeather]==0&&m[0x2000+ParameterNoWeather]==1&&f.set().empty());
}
// kind.reinforce=false: the quad parameter's AppeaingCount and every difficulty's additional count patched while used,
// put back after (only a value still as written).
void paramPatch(){
    std::map<uint64_t,uint32_t> m{{0x10b0,3},{0x2050,2},{0x3050,4}};std::map<uint64_t,uint64_t> ptr{{0x1038,0x2000},{0x1040,0x3000}};
    auto read=[&](uint64_t at,uint32_t& v){auto it=m.find(at);if(it==m.end())return false;v=it->second;return true;};
    auto write=[&](uint64_t at,uint32_t v){m[at]=v;};
    auto places=quadNoReinforce(0x1000,[&](uint64_t at,uint64_t& v){auto it=ptr.find(at);if(it==ptr.end())return false;v=it->second;return true;});
    CHECK(places.size()==3);ParamPatch pp;for(auto& [at,v]:places)pp.set(at,v,read,write);
    CHECK(m[0x10b0]==1&&m[0x2050]==0&&m[0x3050]==0&&pp.size()==3);
    m[0x3050]=9;   // changed by someone else since: left alone
    CHECK(pp.keep({},read,write)==3&&m[0x10b0]==3&&m[0x2050]==2&&m[0x3050]==9&&pp.size()==0);
}
void mercy(){
    CHECK(mercyStep(true,true,false,false,false)==MercyStep::Patch&&mercyStep(true,false,true,false,false)==MercyStep::None);
    CHECK(mercyStep(false,false,true,true,false)==MercyStep::Restore&&mercyStep(false,false,true,true,true)==MercyStep::None&&mercyStep(false,false,true,false,false)==MercyStep::None);
}
int main(){paramPatch();mercy();checks();quadChecks();anchorChecks();ghostTrace();spheres();sceneFog();if(failures)return 1;std::puts("boss API tests passed");}
