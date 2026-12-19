// The game's own damage path for one hit (damageapply.h) run over a fake memory: the receiver is checked, the context is stamped
// (attack, resource, serial, credit), one DamageInfo is built and handed to OnHit, then released. Refusals stop before any call.
#include "damageapply.h"
#include "xboxpins_test.h"
#include "boss_layout.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include "../common/test_support.h"
using namespace mod::damageapply;
namespace DamageApply=mod::game::DamageApply;
namespace {
struct World {
    std::map<uint64_t,uint8_t> mem;
    std::vector<std::string> calls;
    uint64_t ctx=0x10000,params=0x10000+DamageApply::ParamsFromCtx,entity=0x50000,onHit=0x7000,resource=0x30000;
    bool noCtx=false,badParams=false,noEntry=false;
    uint8_t lastDi[DamageApply::DamageInfoBytes]={};
    uint64_t hitAt=0;
    std::vector<uint32_t> notes;bool noteBeforeHit=false;
    template<class T> void set(uint64_t a,T v){std::memcpy(&v,&v,0);for(size_t i=0;i<sizeof v;++i)mem[a+i]=reinterpret_cast<uint8_t*>(&v)[i];}
    template<class T> T get(uint64_t a){T v{};for(size_t i=0;i<sizeof v;++i)reinterpret_cast<uint8_t*>(&v)[i]=mem[a+i];return v;}
    Ops ops(){
        Ops o;
        o.read=[this](uint64_t a,void* out,size_t n){for(size_t i=0;i<n;++i)reinterpret_cast<uint8_t*>(out)[i]=mem[a+i];return true;};
        o.write=[this](uint64_t a,const void* in,size_t n){for(size_t i=0;i<n;++i)mem[a+i]=reinterpret_cast<const uint8_t*>(in)[i];return true;};
        o.ctxCreate=[this](uint64_t owner,uint16_t a){calls.push_back("ctx "+std::to_string(owner)+" "+std::to_string(a));return noCtx?0:ctx;};
        o.ctxParams=[this](uint64_t c){calls.push_back("params");return badParams?c+1:params;};
        o.attackEntry=[this](uint16_t){calls.push_back("entry");return noEntry?0:resource;};
        o.damageInfoInit=[this](void*,uint64_t,float,const float*,float,uint32_t){calls.push_back("init");};
        o.noteSynthetic=[this](uint32_t s){notes.push_back(s);};
        o.onHit=[this](uint64_t r,void* di){calls.push_back("onhit");noteBeforeHit=notes.size()==1;hitAt=r;std::memcpy(lastDi,di,sizeof lastDi);};
        o.release=[this](void*){calls.push_back("release");};
        o.onHitAddress=onHit;
        return o;
    }
    void receiver(bool ok=true){
        const uint64_t recv=entity+DamageApply::ReceiverOfEntity,vt=0x60000;
        set<uint64_t>(recv,vt);set<uint8_t>(recv+DamageApply::ReceiverTag,ok?1:0);set<uint64_t>(vt+DamageApply::ReceiverVt,onHit);
    }
};
Request req(){Request r;r.attack=FinishAttack;r.amount=FinishAmount;r.point[0]=1;r.point[1]=2;r.point[2]=3;return r;}
void delivers(){
    World f;f.receiver();uint32_t serial=0;
    auto r=apply(f.ops(),f.entity,0,0x1234,req(),serial);
    CHECK(r.delivered&&r.step==Step::Delivered);
    CHECK(f.calls==std::vector<std::string>({"ctx 0 360","params","entry","init","onhit","release"}));
    CHECK(f.hitAt==f.entity+DamageApply::ReceiverOfEntity);
    CHECK((r.serial&0xff000000u)==SerialPrefix&&(r.serial&0xffffff)==1);                       // a boss's serial
    CHECK(f.get<uint32_t>(f.params+DamageApply::ParamSerial)==r.serial);
    CHECK(f.get<uint32_t>(f.params+DamageApply::ParamCredit)==0x1234);                         // credit: the player's id
    CHECK(f.notes.size()==1&&f.notes[0]==r.serial&&f.noteBeforeHit);                             // noted before OnHit, exact serial
    CHECK(f.get<uint16_t>(f.params+DamageApply::ParamAttack)==FinishAttack);
    CHECK(f.get<uint64_t>(f.params+DamageApply::ParamResource)==f.resource);
    CHECK(f.get<uint32_t>(f.params+DamageApply::ParamPower)==0x3f800000u);
    double pt[3];std::memcpy(pt,f.lastDi+DamageApply::DiPoint,24);CHECK(pt[0]==1&&pt[1]==2&&pt[2]==3);
    CHECK(f.lastDi[DamageApply::DiFlag]==1);
    r=apply(f.ops(),f.entity,0,0x1234,req(),serial);
    CHECK((r.serial&0xffffff)==2&&serial==2);                                                  // a fresh one each time
    auto mr=req();mr.serialPrefix=MuleSerialPrefix;mr.noOwner=true;
    f.calls.clear();
    r=apply(f.ops(),f.entity,0x9999,0x1234,mr,serial);
    CHECK(r.delivered&&(r.serial&0xff000000u)==MuleSerialPrefix&&(r.serial&0xffffff)==3);
    CHECK(!f.calls.empty()&&f.calls[0]=="ctx "+std::to_string(uint64_t(0x9999))+" 360");   // noOwner does not rewrite the caller's owner
}
void resourceKept(){
    World f;f.receiver();uint32_t serial=0;
    f.set<uint64_t>(f.params+DamageApply::ParamResource,0x30000);f.set<uint16_t>(0x30000+DamageApply::AttackId,FinishAttack);
    auto r=apply(f.ops(),f.entity,0,1,req(),serial);
    CHECK(r.delivered);
    for(auto& c:f.calls)CHECK(c!="entry");                                                     // the context's own resource is right: kept
}
void refused(){
    uint32_t serial=0;
    { World f;f.receiver(false);auto r=apply(f.ops(),f.entity,0,1,req(),serial);
      CHECK(!r.delivered&&r.step==Step::NoReceiver&&f.calls.empty()); }                        // not an entity receiver: nothing called
    { World f;f.receiver();f.set<uint64_t>(0x60000+DamageApply::ReceiverVt,0x1);auto r=apply(f.ops(),f.entity,0,1,req(),serial);
      CHECK(!r.delivered&&r.step==Step::NoReceiver&&f.calls.empty()); }                        // another OnHit
    { World f;f.receiver();f.noCtx=true;auto r=apply(f.ops(),f.entity,0,1,req(),serial);CHECK(!r.delivered&&r.step==Step::NoContext); }
    { World f;f.receiver();f.badParams=true;auto r=apply(f.ops(),f.entity,0,1,req(),serial);CHECK(!r.delivered&&r.step==Step::NotContext); }
    { World f;f.receiver();f.noEntry=true;auto r=apply(f.ops(),f.entity,0,1,req(),serial);CHECK(!r.delivered&&r.step==Step::NoAttack); }
    { World f;f.receiver();auto q=req();q.attack=0x180;CHECK(!apply(f.ops(),f.entity,0,1,q,serial).delivered&&f.calls.empty()); }
    { World f;f.receiver();auto q=req();q.amount=NAN;CHECK(!apply(f.ops(),f.entity,0,1,q,serial).delivered); }
    { World f;f.receiver();CHECK(!apply(f.ops(),0,0,1,req(),serial).delivered); }
    CHECK(!requestOk([]{Request r;r.attack=0;r.amount=1;return r;}())&&!requestOk([]{Request r;r.attack=1;r.amount=-1;return r;}())&&requestOk(req()));
}
void finisher(){
    // Mapped old addresses must not survive a world change or a changed catcher identity.
    for(bool worldChange:{false,true}){
        Finisher stale;unsigned hits=0,reads=0;bool live=true;
        auto hit=[&](uint64_t,uint16_t){++hits;return true;};
        stale.world(42);CHECK(stale.start(7,0x100,0,hit,[&]{return live;}));
        stale.world(42);CHECK(stale.pending()==1);
        if(worldChange)stale.world(43);else live=false;
        stale.tick(1000,[&](uint64_t,float& out){++reads;out=50;return true;},hit);
        CHECK(stale.pending()==0&&hits==1&&reads==0);
    }
    {Finisher f;unsigned hits=0;f.world(42);
     auto hit=[&](uint64_t,uint16_t){++hits;return true;};
     CHECK(f.start(7,0x100,0,hit,[]{return true;}));f.world(0);CHECK(f.pending()==0&&hits==1);}

    Finisher f;float life=50;std::vector<uint16_t> hits;
    auto hit=[&](uint64_t,uint16_t a){hits.push_back(a);return true;};
    auto read=[&](uint64_t,float& out){out=life;return true;};
    CHECK(f.start(7,0x100,0,hit,[]{return true;})&&hits.size()==1&&hits[0]==FinishAttack&&f.pending()==1);
    CHECK(!f.start(7,0x100,10,hit,[]{return true;})&&hits.size()==1);                                   // one job per catcher
    f.tick(500,read,hit);CHECK(hits.size()==1);                                        // not before a second
    f.tick(1000,read,hit);CHECK(hits.size()==2&&hits[1]==FinishAttack);
    f.tick(2000,read,hit);CHECK(hits.size()==3&&hits[2]==FinishAttackAlt);             // the third try: the alternate attack
    f.tick(3000,read,hit);CHECK(hits.size()==3&&f.pending()==0&&f.gaveUp==1);          // three tries, then his own hit ends it
    hits.clear();Finisher g;g.start(8,0x200,0,hit,[]{return true;});life=0;g.tick(1000,read,hit);       // ended by the first hit: nothing more
    CHECK(hits.size()==1&&g.pending()==0&&g.ended==1);
    life=50;Finisher h;h.start(9,0x300,0,hit,[]{return true;});g.tick(0,[](uint64_t,float&){return false;},hit);
    h.tick(1000,[](uint64_t,float&){return false;},hit);CHECK(h.pending()==0);        // unreadable: done, never hit again
}
}
// The Xbox build: the attack context, its parameter block and the DamageInfo init hold its own prologues and refuse the pinned ones there.
void xboxBuild(){
    const auto& t=pinTable();
    CHECK(t.size()==5&&mod::xboxpins::withXbox(t)==3);
    const std::string why=mod::xboxpins::problems(t);
    if(!why.empty())std::fprintf(stderr,"%s\n",why.c_str());
    CHECK(why.empty());
}
int main(){xboxBuild();delivers();resourceKept();refused();finisher();
    if(failures){std::fprintf(stderr,"damageapply: %u failure(s)\n",failures);return 1;}
    std::puts("damageapply: one hit goes through the game's own damage path, refusals stop before a call");return 0;}
