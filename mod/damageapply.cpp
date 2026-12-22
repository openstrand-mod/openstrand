#include "damageapply.h"
#include "image.h"
#include "boss_layout.h"
#include "codepins.h"
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace mod::damageapply {
using namespace mod::game;
bool requestOk(const Request& r){
    if(r.attack<1||r.attack>0x18c||r.attack==0x180)return false;
    if(!std::isfinite(r.amount)||r.amount<0.f||r.amount>1000.f)return false;
    if(!std::isfinite(r.mult)||r.mult<0.f||r.mult>4.f||!std::isfinite(r.a20))return false;
    for(double c:r.point)if(!std::isfinite(c))return false;
    for(float c:r.normal)if(!std::isfinite(c))return false;
    for(float c:r.impulse)if(!std::isfinite(c))return false;
    return true;
}
const char* text(Step s){
    static const char* const k[]={"ready","no attack context","not an attack context","no attack resource","its receiver is not an entity receiver with OnHit","delivered","attack serial write failed"};
    return k[unsigned(s)<7?unsigned(s):0];
}
namespace {
template<class T> T get(const Ops& o,uint64_t at,T dflt=T{}){T v=dflt;if(!o.read||!o.read(at,&v,sizeof v))return dflt;return v;}
template<class T> void put(const Ops& o,uint64_t at,T v){if(o.write)o.write(at,&v,sizeof v);}
}
void Finisher::world(uint64_t identity){
#ifndef MUTANT_FINISH_OLD_WORLD
    if(identity!=world_)jobs_.clear();
#endif
    world_=identity;
}
bool Finisher::start(uint64_t entity,uint64_t life,uint64_t now,const std::function<bool(uint64_t,uint16_t)>& hit,const std::function<bool()>& live){
    for(auto& j:jobs_)if(j.entity==entity)return false;                 // one at a time per catcher
    if(!live||!live())return false;
    Job j;j.entity=entity;j.life=life;j.tries=1;j.nextAt=now+FinishWaitMs;j.live=live;
    jobs_.push_back(j);
    return hit(entity,finishAttack(0));
}
void Finisher::tick(uint64_t now,const std::function<bool(uint64_t,float&)>& readLife,const std::function<bool(uint64_t,uint16_t)>& hit){
    for(size_t i=0;i<jobs_.size();){
        Job& j=jobs_[i];
#ifndef MUTANT_FINISH_STALE_ENTITY
        if(!j.live()){jobs_.erase(jobs_.begin()+long(i));continue;}
#endif
        float life=0;
        if(!readLife(j.life,life)||!(life>0.011f)){++ended;jobs_.erase(jobs_.begin()+long(i));continue;}   // ended (or no longer there)
        if(now<j.nextAt){++i;continue;}
#ifndef MUTANT_FINISH_FOREVER
        if(j.tries>=FinishTries){++gaveUp;jobs_.erase(jobs_.begin()+long(i));continue;}   // his own hit ends it
#endif
        hit(j.entity,finishAttack(j.tries));
        ++j.tries;j.nextAt=now+FinishWaitMs;++i;
    }
}
Result apply(const Ops& o,uint64_t entity,uint64_t owner,uint32_t credit,const Request& r,uint32_t& serial){
    Result res;
    if(!requestOk(r)||!entity||!o.ctxCreate||!o.ctxParams||!o.attackEntry||!o.read||!o.write||!o.damageInfoInit||!o.onHit||!o.release)return res;
    // The receiver must be an entity receiver whose OnHit is the game's own (a stub shared by 82 classes), as checked by Stranded Together.
    const uint64_t recv=entity+DamageApply::ReceiverOfEntity;
    uint8_t tag=get<uint8_t>(o,recv+DamageApply::ReceiverTag);
    const uint64_t vt=get<uint64_t>(o,recv);
#ifndef MUTANT_DAMAGE_RECEIVER
    if(!tag||!vt||get<uint64_t>(o,vt+DamageApply::ReceiverVt)!=o.onHitAddress){res.step=Step::NoReceiver;return res;}
#endif
    res.step=Step::NoContext;
    const uint64_t ctx=o.ctxCreate(owner,r.attack);
    if(!ctx)return res;
    res.step=Step::NotContext;
    const uint64_t P=o.ctxParams(ctx);
    if(P!=ctx+DamageApply::ParamsFromCtx)return res;
    if(get<uint16_t>(o,P+DamageApply::ParamAttack)!=r.attack)put<uint16_t>(o,P+DamageApply::ParamAttack,r.attack);
    res.step=Step::NoAttack;
    uint64_t resource=get<uint64_t>(o,P+DamageApply::ParamResource);
    if(!resource||get<uint16_t>(o,resource+DamageApply::AttackId)!=r.attack){
        const uint64_t e=o.attackEntry(r.attack);
        if(!e)return res;
        put<uint64_t>(o,P+DamageApply::ParamResource,e);
        resource=e;
    }
    // A fresh serial per hit (the handler remembers the serials it saw, and capture ignores synthetic prefixes).
    serial=(serial+1)&0x00ffffffu;if(!serial)serial=1;
    const uint32_t prefix=(r.serialPrefix&0xff000000u)?(r.serialPrefix&0xff000000u):SerialPrefix;
#ifndef MUTANT_DAMAGE_SERIAL
    res.serial=prefix|serial;
#else
    res.serial=0;
#endif
    put<uint32_t>(o,P+DamageApply::ParamSerial,res.serial);
    if(r.trackArrival){
#ifndef MUTANT_APPLIER_STAMP
        if(!res.serial||get<uint32_t>(o,P+DamageApply::ParamSerial)!=res.serial){res.step=Step::NoSerial;return res;}
#endif
        res.mayMerge=(get<uint32_t>(o,resource+DamageApply::AttackFlags,~0u)&(1u<<22))!=0;
    }
    if(o.noteSynthetic)o.noteSynthetic(res.serial);   // before OnHit: a synchronous capture of this hit sees the exact serial
    put<uint8_t>(o,P+DamageApply::ParamB12e,0);
    put<uint32_t>(o,P+DamageApply::ParamV130,0);
    put<uint8_t>(o,P+DamageApply::ParamB180,0);
    put<uint32_t>(o,P+DamageApply::ParamPower,0x3f800000u);
    put<uint32_t>(o,P+DamageApply::ParamV188,0);
#ifndef MUTANT_DAMAGE_CREDIT
    put<uint32_t>(o,P+DamageApply::ParamCredit,credit);      // the player's attacker id: the boss's handler drops a hit without it
#endif
    alignas(16) uint8_t di[DamageApply::DamageInfoBytes];std::memset(di,0,sizeof di);
    alignas(16) float imp[4]={r.impulse[0],r.impulse[1],r.impulse[2],0};
    o.damageInfoInit(di,get<uint64_t>(o,ctx+DamageApply::CtxRef),r.amount,imp,r.a20,r.part);
    std::memcpy(di+DamageApply::DiPoint,r.point,24);
    di[DamageApply::DiFlag]=1;
    float n4[4]={r.normal[0],r.normal[1],r.normal[2],0};
    std::memcpy(di+DamageApply::DiNormal,n4,16);
    std::memcpy(di+DamageApply::DiMult,&r.mult,4);
    std::memset(di+DamageApply::DiZero,0,8);
    o.onHit(recv,di);
    o.release(di+DamageApply::DiHandle);
    res.delivered=true;res.step=Step::Delivered;
    return res;
}
// The game's calls, checked by their first bytes once per image (codepins.h): the pinned build 13300582, and the Xbox build's own bytes
// where its compile differs (the same functions, other prologues or registers).
const codepins::Table& pinTable(){
    static const codepins::Table pins=[]{
    codepins::Table t={
        {"attack context",DamageApply::CtxCreate,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x55,0x57,0x41,0x56,0x48,0x8d},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x55,0x57,0x41,0x54,0x41,0x56}}}},
        {"attack parameters",DamageApply::CtxParams,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x85,0xc9,0x74,0x49,0x48,0x8b},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x85,0xc9,0x74,0x6f,0x48,0x8b}}}},
        {"DamageInfo init",DamageApply::DamageInfoInit,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57},
            {{"xbox",{0x40,0x53,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x40,0xc4,0xc1,0x78,0x10}}}},
        {"DamageInfo release",DamageApply::Release,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0x49,0x18,0x48,0x85,0xc9}},
        {"entity OnHit",DamageApply::OnHit,{0x48,0x8b,0x05,-1,-1,-1,-1,0x4c,0x8b,0xc2,0x48,0x8d,0x51,0xc8,0x48,0x8b}}};
#ifdef MUTANT_DAMAGE_XBOX_BYTES
    for(auto& p:t)p.builds.clear();   // the mutant: the Xbox build is held to the pinned bytes
#endif
    return t;}();
    return pins;
}
Ops nativeOps(discovery::Sampler& s){
#ifdef _WIN32
    static codepins::Once checked;checked.require(s,pinTable(),"damage apply functions");
    const mod::ImageBase base=s.base;
    Ops o;
    o.ctxCreate=[base](uint64_t owner,uint16_t attack){return reinterpret_cast<uint64_t(*)(uint64_t,uint16_t)>(base+DamageApply::CtxCreate)(owner,attack);};
    o.ctxParams=[base](uint64_t ctx){return reinterpret_cast<uint64_t(*)(uint64_t)>(base+DamageApply::CtxParams)(ctx);};
    o.attackEntry=[&s](uint16_t attack)->uint64_t{
        uint64_t reg=0;int32_t n=0;
        if(!s.read(s.base+DamageApply::AttackRegistry,&reg,8)||!reg||!s.read(reg+DamageApply::RegistryCount,&n,4)||n<=0||n>4096)return 0;
        uint64_t list=0;if(!s.read(reg+DamageApply::RegistryList,&list,8)||!list)return 0;
        for(int32_t i=0;i<n;++i){
            uint64_t e=0;uint16_t a=0;
            if(s.read(list+8ull*unsigned(i),&e,8)&&e&&s.read(e+DamageApply::AttackId,&a,2)&&a==attack)return e;
        }
        return 0;};
    o.read=[&s](uint64_t at,void* out,size_t n){return s.read(at,out,n);};
    // The writes are to the context the game just made (checked readable first), never to an address read from elsewhere.
    o.write=[&s](uint64_t at,const void* in,size_t n){
        uint8_t probe[16];if(n>sizeof probe||!s.read(at,probe,n))return false;
        std::memcpy(reinterpret_cast<void*>(at),in,n);return true;};
    o.damageInfoInit=[&s,base](void* di,uint64_t ref,float amount,const float* imp,float a20,uint32_t part){
        reinterpret_cast<void*(*)(void*,uint64_t,const void*,float,const float*,float,float,uint32_t)>(base+DamageApply::DamageInfoInit)(
            di,ref,reinterpret_cast<const void*>(base+DamageApply::Sixteen),amount,imp,a20,-1.0f,part);
        (void)s;};
    o.onHit=[](uint64_t receiver,void* di){
        auto vt10=*reinterpret_cast<uint64_t*>(*reinterpret_cast<uint64_t*>(receiver)+DamageApply::ReceiverVt);
        reinterpret_cast<void(*)(uint64_t,void*)>(vt10)(receiver,di);};
    o.release=[base](void* handle){reinterpret_cast<void(*)(void*)>(base+DamageApply::Release)(handle);};
    o.onHitAddress=base+DamageApply::OnHit;
    return o;
#else
    (void)s;throw std::runtime_error("native damage apply needs the game");
#endif
}
uint32_t creditId(discovery::Sampler& s){
    uint32_t id=0;
    return s.read(s.base+PorterActor::IdSlot,&id,4)?id:0;
}
}
