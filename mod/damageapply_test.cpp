// The game's own damage path for one hit (damageapply.h) run over a fake memory: the receiver is checked, the context is stamped
// (attack, resource, serial, credit), one DamageInfo is built and handed to OnHit, then released. Refusals stop before any call.
#include "damageapply.h"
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
struct Fake {
    std::map<uint64_t,uint8_t> mem;
    std::vector<std::string> calls;
    uint64_t ctx=0x10000,params=0x10000+DamageApply::ParamsFromCtx,entity=0x50000,onHit=0x7000,resource=0x30000;
    bool noCtx=false,badParams=false,noEntry=false;
    uint8_t lastDi[DamageApply::DamageInfoBytes]={};
    uint64_t hitAt=0;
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
        o.onHit=[this](uint64_t r,void* di){calls.push_back("onhit");hitAt=r;std::memcpy(lastDi,di,sizeof lastDi);};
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
    Fake f;f.receiver();uint32_t serial=0;
    auto r=apply(f.ops(),f.entity,0,0x1234,req(),serial);
    CHECK(r.delivered&&r.step==Step::Delivered);
    CHECK(f.calls==std::vector<std::string>({"ctx 0 360","params","entry","init","onhit","release"}));
    CHECK(f.hitAt==f.entity+DamageApply::ReceiverOfEntity);
    CHECK((r.serial&0xff000000u)==SerialPrefix&&(r.serial&0xffffff)==1);                       // a boss's serial
    CHECK(f.get<uint32_t>(f.params+DamageApply::ParamSerial)==r.serial);
    CHECK(f.get<uint32_t>(f.params+DamageApply::ParamCredit)==0x1234);                         // credit: the player's id
    CHECK(f.get<uint16_t>(f.params+DamageApply::ParamAttack)==FinishAttack);
    CHECK(f.get<uint64_t>(f.params+DamageApply::ParamResource)==f.resource);
    CHECK(f.get<uint32_t>(f.params+DamageApply::ParamPower)==0x3f800000u);
    double pt[3];std::memcpy(pt,f.lastDi+DamageApply::DiPoint,24);CHECK(pt[0]==1&&pt[1]==2&&pt[2]==3);
    CHECK(f.lastDi[DamageApply::DiFlag]==1);
    r=apply(f.ops(),f.entity,0,0x1234,req(),serial);
    CHECK((r.serial&0xffffff)==2&&serial==2);                                                  // a fresh one each time
}
void resourceKept(){
    Fake f;f.receiver();uint32_t serial=0;
    f.set<uint64_t>(f.params+DamageApply::ParamResource,0x30000);f.set<uint16_t>(0x30000+DamageApply::AttackId,FinishAttack);
    auto r=apply(f.ops(),f.entity,0,1,req(),serial);
    CHECK(r.delivered);
    for(auto& c:f.calls)CHECK(c!="entry");                                                     // the context's own resource is right: kept
}
void refused(){
    uint32_t serial=0;
    { Fake f;f.receiver(false);auto r=apply(f.ops(),f.entity,0,1,req(),serial);
      CHECK(!r.delivered&&r.step==Step::NoReceiver&&f.calls.empty()); }                        // not an entity receiver: nothing called
    { Fake f;f.receiver();f.set<uint64_t>(0x60000+DamageApply::ReceiverVt,0x1);auto r=apply(f.ops(),f.entity,0,1,req(),serial);
      CHECK(!r.delivered&&r.step==Step::NoReceiver&&f.calls.empty()); }                        // another OnHit
    { Fake f;f.receiver();f.noCtx=true;auto r=apply(f.ops(),f.entity,0,1,req(),serial);CHECK(!r.delivered&&r.step==Step::NoContext); }
    { Fake f;f.receiver();f.badParams=true;auto r=apply(f.ops(),f.entity,0,1,req(),serial);CHECK(!r.delivered&&r.step==Step::NotContext); }
    { Fake f;f.receiver();f.noEntry=true;auto r=apply(f.ops(),f.entity,0,1,req(),serial);CHECK(!r.delivered&&r.step==Step::NoAttack); }
    { Fake f;f.receiver();auto q=req();q.attack=0x180;CHECK(!apply(f.ops(),f.entity,0,1,q,serial).delivered&&f.calls.empty()); }
    { Fake f;f.receiver();auto q=req();q.amount=NAN;CHECK(!apply(f.ops(),f.entity,0,1,q,serial).delivered); }
    { Fake f;f.receiver();CHECK(!apply(f.ops(),0,0,1,req(),serial).delivered); }
    CHECK(!requestOk([]{Request r;r.attack=0;r.amount=1;return r;}())&&!requestOk([]{Request r;r.attack=1;r.amount=-1;return r;}())&&requestOk(req()));
}
}
int main(){delivers();resourceKept();refused();
    if(failures){std::fprintf(stderr,"damageapply: %u failure(s)\n",failures);return 1;}
    std::puts("damageapply: one hit goes through the game's own damage path, refusals stop before a call");return 0;}
