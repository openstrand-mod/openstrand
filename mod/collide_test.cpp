// Other players' bodies as solid as a person (collide.h): the gating rules (near with hysteresis, overlap, vehicle, speed,
// jump, ladder, the porter above, the nearest few) and the driver that carries them out through the game's calls, against a
// fake game that records every call in order.
#include "collide.h"
#include "fakexbox.h"
#include <memory>
#include <cstdio>
#include <set>
#include "../common/test_support.h"
using namespace mod::collide;
namespace {
using At=std::array<double,3>;
Sam sam(double x=0,double y=0,double z=0,const char* blocked=nullptr){Sam s;s.ok=true;s.at={x,y,z};s.blocked=blocked;return s;}
Body body(uint64_t key,double x,double y,double z=0,bool shown=true,bool vehicle=false){Body b;b.key=key;b.entity=0x1000+key;b.shown=shown;b.inVehicle=vehicle;b.posOk=true;b.at={x,y,z};return b;}
// One verdict, for a gate that has seen only this body (a step of `ms` after the last).
bool on(Gate& g,const Sam& s,const Body& b,uint64_t now){return g.step(s,{b},now)[0].on;}
// The fake game: one capsule per body entity, every call kept.
struct Game {
    std::map<uint64_t,uint64_t> comps;std::set<uint64_t> live;std::map<uint64_t,bool> inWorld;std::map<uint64_t,At> placed;
    std::vector<std::string> calls;unsigned attachRefused=0;bool failEnable=false,failPlace=false;uint64_t next=0x9000;
    Api api(){Api a;
        a.valid=[this](uint64_t body,uint64_t comp){return live.count(body)&&comps.count(body)&&comps[body]==comp;};
        a.attach=[this](uint64_t body,const mod::puppet::Transform& t){calls.push_back("attach");if(attachRefused){--attachRefused;return Made{};}
            uint64_t c=next+=0x100;comps[body]=c;inWorld[c]=true;placed[c]=t.position;return Made{c,true,StandingHeight,0.35f};};
        a.place=[this](uint64_t c,const mod::puppet::Transform& t){calls.push_back("place");if(failPlace)return false;placed[c]=t.position;return true;};
        a.enable=[this](uint64_t c){calls.push_back("enable");if(failEnable)return false;inWorld[c]=true;return true;};
        a.disable=[this](uint64_t c){calls.push_back("disable");inWorld[c]=false;return true;};
        return a;}
    size_t count(const std::string& what) const {size_t n=0;for(auto& c:calls)n+=c==what;return n;}
};
std::function<std::optional<mod::puppet::Transform>(uint64_t)> positions(std::map<uint64_t,At>& at){
    return [&at](uint64_t e)->std::optional<mod::puppet::Transform>{auto it=at.find(e);if(it==at.end())return std::nullopt;mod::puppet::Transform t;t.position=it->second;return t;};}
}
int main(){
    // ---- the gate ----
    {   // near, with hysteresis: in within 4 m, still in at 4.2, out beyond 4.5, and not back at 4.2
        Gate g;uint64_t t=1000;
        CHECK(!on(g,sam(),body(1,5,0),t));                      // 5 m
        CHECK(on(g,sam(),body(1,3.9,0),t+=100));               // 3.9 m: in
        CHECK(on(g,sam(),body(1,4.2,0),t+=100));               // 4.2 m: still in
        CHECK(!on(g,sam(),body(1,4.6,0),t+=100));              // 4.6 m: out
        CHECK(!on(g,sam(),body(1,4.2,0),t+=100));              // 4.2 m again: still out
        CHECK(on(g,sam(),body(1,3.8,0),t+=100));               // back within 4 m
        // too far above or below, even at 2 m across
        Gate h;CHECK(!on(h,sam(),body(1,2,0,3.5),1000));
    }
    {   // overlap: off under 0.55 m, and back on only from 0.9 m
        Gate g;uint64_t t=1000;
        CHECK(on(g,sam(),body(1,2,0),t));
        CHECK(on(g,sam(),body(1,0.8,0),t+=100));               // 0.8 m, already on: stays on
        CHECK(!on(g,sam(),body(1,0.5,0),t+=100));              // 0.5 m: off
        CHECK(!on(g,sam(),body(1,0.7,0),t+=100));              // 0.7 m: not yet
        CHECK(on(g,sam(),body(1,0.95,0),t+=100));             // 0.95 m: back
        // a body that was never on does not start closer than 0.9 m
        Gate h;CHECK(!on(h,sam(),body(1,0.7,0),1000));CHECK(on(h,sam(),body(1,0.95,0),1100));
        // above or below by more than 2 m counts as apart
        Gate k;CHECK(on(k,sam(),body(1,0.3,0,-1.5),1000)==false);   // 1.5 m below, 0.3 m across: overlapping
    }
    {   // a vehicle, the player's flag
        Gate g;CHECK(on(g,sam(),body(1,2,0),1000));CHECK(!on(g,sam(),body(1,2,0,0,true,true),1100));CHECK(on(g,sam(),body(1,2,0),1200));
        // hidden
        CHECK(!on(g,sam(),body(1,2,0,0,false),1300));
        // not read
        Body unread=body(1,2,0);unread.posOk=false;CHECK(!on(g,sam(),unread,1400));
    }
    {   // a vehicle's speed: 12 m/s past the porter is off once the speed has built up; a runner at 7 m/s stays on
        Gate v;uint64_t t=1000;std::vector<bool> ons;
        for(int i=0;i<6;++i)ons.push_back(on(v,sam(),body(1,2,-3.4+1.2*i),t+=100));
        CHECK(ons[0]&&ons[1]&&ons[2]&&!ons[5]);
        Gate r;t=1000;bool all=true;for(int i=0;i<9;++i)all&=on(r,sam(),body(1,2,-3.4+0.7*i),t+=100);
        CHECK(all);
    }
    {   // a jump (a snap, a teleport): off for 0.5 s
        Gate g;uint64_t t=1000;CHECK(on(g,sam(),body(1,2,0),t));
        CHECK(!on(g,sam(),body(1,2,3.5),t+=100));             // 3.5 m in one tick (still within 4 m of the porter)
        CHECK(!on(g,sam(),body(1,2,3.5),t+=300));             // 400 ms later: still held
        CHECK(on(g,sam(),body(1,2,3.5),t+=300));              // 700 ms: free again
    }
    {   // the porter's own gates
        Gate g;CHECK(!on(g,sam(0,0,0,"off: the porter is on a ladder"),body(1,2,0),1000));
        CHECK(on(g,sam(),body(1,2,0),1100));
        Sam unread;CHECK(!g.step(unread,{body(1,2,0)},1200)[0].on);
        // the porter's feet more than 1.6 m above the body's origin
        CHECK(!on(g,sam(0,0,1.7),body(1,2,0),1300));
        CHECK(on(g,sam(0,0,1.5),body(1,2,0),1400));
    }
    {   // the nearest four only; a body that is on keeps its place against one about as near
        Gate g;std::vector<Body> bs;for(uint64_t k=1;k<=5;++k)bs.push_back(body(k,2.9+double(k)*0.1,0));   // 3.0 .. 3.4 m
        bs.push_back(body(6,6,0));                                                                       // not near
        auto v=g.step(sam(),bs,1000);size_t n=0;for(auto& x:v)n+=x.on;
        CHECK(n==MaxCapsules&&v[0].on&&v[1].on&&v[2].on&&v[3].on&&!v[4].on&&!v[5].on);
        bs[4].at={2.9,0,0};v=g.step(sam(),bs,1100);CHECK(!v[4].on&&v[3].on);   // 2.9 m: not nearer than the bonus the others hold
        bs[4].at={1.8,0,0};v=g.step(sam(),bs,1200);n=0;for(auto& x:v)n+=x.on;CHECK(n==MaxCapsules&&v[4].on&&!v[3].on);
    }
    {   // a body no longer given is forgotten, and a new entity under its key starts clean
        Gate g;CHECK(on(g,sam(),body(1,2,0),1000));CHECK(g.tracked()==1);
        g.step(sam(),{},1100);CHECK(g.tracked()==0);
        // a body not near at first, then moved to 2 m: a fresh record starts not close... (hysteresis memory is dropped)
        Gate h;CHECK(on(h,sam(),body(1,3.9,0),1000));CHECK(on(h,sam(),body(1,4.3,0),1100));
        h.step(sam(),{},1200);CHECK(!on(h,sam(),body(1,4.3,0),1300));
    }
    // ---- the driver ----
    {   // attach once when it can go straight in; place each tick; leave: placed first, then out; back: enable, place
        Game g;auto a=g.api();Capsules c;std::map<uint64_t,At> at;std::vector<std::string> log;
        auto say=[&](const std::string& s){log.push_back(s);};
        g.live={0x1001};at[0x1001]={2,0,0};
        c.tick(sam(),{body(1,2,0)},positions(at),a,1000,say);
        CHECK(g.count("attach")==1&&c.inWorld()==1&&g.inWorld[g.comps[0x1001]]);
        CHECK(c.standing()==StandingHeight&&c.radius()==0.35f);   // what the resource the capsule was configured with holds
        c.tick(sam(),{body(1,2,0)},positions(at),a,1100,say);
        CHECK(g.count("attach")==1&&g.count("place")>=1);
        // the porter goes away: placed, then disabled (the removal writes the capsule's place back into the entity)
        g.calls.clear();
        c.tick(sam(10,0),{body(1,2,0)},positions(at),a,1200,say);
        CHECK(g.calls.size()==2&&g.calls[0]=="place"&&g.calls[1]=="disable");
        CHECK(c.inWorld()==0&&!g.inWorld[g.comps[0x1001]]);
        // near again: enabled and placed, never attached twice
        g.calls.clear();
        c.tick(sam(),{body(1,2,0)},positions(at),a,1300,say);
        CHECK(g.count("enable")==1&&g.count("attach")==0&&c.inWorld()==1);
        CHECK(!log.empty());
        // the body goes (its player left): out of the world first, record forgotten
        g.calls.clear();const uint64_t comp=g.comps[0x1001];
        c.tick(sam(),{},positions(at),a,1400,say);
        CHECK(g.count("disable")==1&&c.made()==0&&!g.inWorld[comp]);
    }
    {   // a refused attach is not tried again for that body, and three in a session stop all attaches
        Game g;auto a=g.api();Capsules c;std::map<uint64_t,At> at;g.attachRefused=100;
        for(uint64_t k=1;k<=4;++k){g.live.insert(0x1000+k);at[0x1000+k]={2,double(k)*0.1,0};}
        for(int i=0;i<5;++i)c.tick(sam(),{body(1,2,0.1),body(2,2,0.2)},positions(at),a,1000+100*i,{});
        CHECK(g.count("attach")==2&&c.failed(1)&&c.failed(2)&&c.counters().attachFailures==2);
        c.tick(sam(),{body(3,2,0.3),body(4,2,0.4)},positions(at),a,2000,{});
        CHECK(c.counters().attachFailures==3&&g.count("attach")==3);   // the third failure ends it: the fourth is never tried
        c.tick(sam(),{body(4,2,0.4)},positions(at),a,2100,{});CHECK(g.count("attach")==3);
    }
    {   // a body made again under the same key: nothing is called on the old capsule; the new one gets its own
        Game g;auto a=g.api();Capsules c;std::map<uint64_t,At> at;g.live={0x1001};at[0x1001]={2,0,0};
        c.tick(sam(),{body(1,2,0)},positions(at),a,1000,{});CHECK(g.count("attach")==1);
        g.live={0x1001};Body fresh=body(1,2,0);fresh.entity=0x2001;g.live.insert(0x2001);at[0x2001]={2,0,0};g.calls.clear();
        c.tick(sam(),{fresh},positions(at),a,1100,{});
        CHECK(g.count("attach")==1&&g.count("disable")==0);
    }
    {   // the capsule is no longer the body's component: forgotten and not used again
        Game g;auto a=g.api();Capsules c;std::map<uint64_t,At> at;g.live={0x1001};at[0x1001]={2,0,0};
        c.tick(sam(),{body(1,2,0)},positions(at),a,1000,{});
        g.comps.erase(0x1001);g.calls.clear();
        c.tick(sam(),{body(1,2,0)},positions(at),a,1100,{});
        CHECK(g.calls.empty()&&c.failed(1)&&c.inWorld()==0);
    }
    {   // a failed enable or place ends it for that body; releaseAll takes every capsule out
        Game g;auto a=g.api();Capsules c;std::map<uint64_t,At> at;g.live={0x1001,0x1002};at[0x1001]={2,0,0};at[0x1002]={0,2,0};
        c.tick(sam(),{body(1,2,0),body(2,0,2)},positions(at),a,1000,{});CHECK(c.inWorld()==2);
        g.calls.clear();c.releaseAll(a);CHECK(g.count("disable")==2&&c.inWorld()==0);
        Game h;auto b=h.api();Capsules d;h.live={0x1001};d.tick(sam(),{body(1,2,0)},positions(at),b,1000,{});
        h.failPlace=true;d.tick(sam(),{body(1,2,0)},positions(at),b,1100,{});
        CHECK(d.failed(1)&&d.inWorld()==0);
    }
    // ---- the Xbox app's build ----
    {   // its own table and Humanoid::Init's calls as that build makes them pass on an image laid out so; the pinned table there does not
        auto laid=[](bool steamCalls){
            auto img=std::make_unique<mod::fakexbox::Image>();
            img->put(pins("xbox"));
            if(!steamCalls){
                img->ripAt(HumanoidInit,0,1,5,NewGuid);img->ripAt(HumanoidInit,0xd,3,7,RttiNone);img->ripAt(HumanoidInit,0x14,3,7,CapsuleRtti);
                img->ripAt(HumanoidInit,0x1b,1,5,CreateComponent);img->ripAt(HumanoidInit,0x29,1,5,AddComponent);
            }else img->ripAt(HumanoidInit,0x29,1,5,AddComponentThunk);
            img->ripAt(HumanoidConfigureCall,0,1,5,Configure);
            img->ripAt(DisableInlineAt,9,1,5,AddRemoveWorld);img->ripAt(EnableInlineAt,0x1e,1,5,AddRemoveWorld);
            img->pointer(ListenerVtable+8,ListenerFilterThunk);
            return verify(img->sampler);};
        auto w=laid(false);if(!w.empty())std::fprintf(stderr,"xbox: %s\n",w.c_str());CHECK(w.empty());
        CHECK(!laid(true).empty());
        const auto& x=pins("xbox");
        for(const auto& p:x)CHECK(p.rva!=AddComponentThunk&&p.rva!=Disable&&p.rva!=Enable&&p.rva!=SetVelocity);
        CHECK(x.size()==pins("").size()-4+3);
        // the pinned table says itself which pins this build has no code for: those four, no bytes; every other kept pin has its own
        size_t none=0;for(const auto& p:pins(""))for(const auto& b:p.builds)none+=std::string(b.build)=="xbox"&&b.bytes.empty();
        CHECK(none==4);
        for(const auto& p:x){bool own=false;for(const auto& b:p.builds)own|=std::string(b.build)=="xbox"&&!b.bytes.empty();
            if(p.rva==CreateComponent||p.rva==AddComponent||p.rva==Configure||p.rva==AddRemoveWorld||p.rva==HumanoidFilter||p.rva==ListenerFilterThunk||p.rva==HumanoidInit)CHECK(own);}
    }
    {   // the inlined Disable and Enable: the counter, the owner's in-world flag, AddRemoveWorld's argument
        std::map<uint64_t,int64_t> mem;std::vector<std::pair<uint64_t,bool>> adds;
        Inline m;m.get=[&](uint64_t a){return int32_t(mem[a]);};m.set=[&](uint64_t a,int32_t v){mem[a]=v;};m.q=[&](uint64_t a){return uint64_t(mem[a]);};
        m.add=[&](uint64_t c,bool in){adds.push_back({c,in});};
        const uint64_t comp=0x5000,owner=0x9000;mem[comp+CapOwner]=int64_t(owner);mem[owner+mod::game::Entity::Flags]=int64_t(FlagInWorld|FlagInitialized);
        disableInline(comp,m);CHECK(mem[comp+CapDisable]==1&&adds.size()==1&&adds[0].first==comp&&!adds[0].second);
        disableInline(comp,m);CHECK(mem[comp+CapDisable]==2&&adds.size()==2);
        enableInline(comp,m);CHECK(mem[comp+CapDisable]==1&&adds.size()==3&&!adds[2].second);   // still disabled once
        enableInline(comp,m);CHECK(mem[comp+CapDisable]==0&&adds.size()==4&&adds[3].second);    // back in the world
        mem[owner+mod::game::Entity::Flags]=0;mem[comp+CapDisable]=1;
        enableInline(comp,m);CHECK(mem[comp+CapDisable]==0&&adds.size()==4);                   // the owner is out of the world: counted only
        // A character's body has its collision off for good: its capsule goes in all the same, but not while something holds it out.
        mem[comp+CapDisable]=2;
        enableInline(comp,m,true);CHECK(mem[comp+CapDisable]==1&&adds.size()==5&&!adds[4].second);
        addInline(comp,m);CHECK(adds.size()==5);
        enableInline(comp,m,true);CHECK(mem[comp+CapDisable]==0&&adds.size()==6&&adds[5].second);
        addInline(comp,m);CHECK(mem[comp+CapDisable]==0&&adds.size()==7&&adds[6].first==comp&&adds[6].second);
        mem[comp+CapOwner]=0;mem[comp+CapDisable]=1;enableInline(comp,m,true);CHECK(adds.size()==7);   // nobody owns it
    }
    return failures?1:0;
}
