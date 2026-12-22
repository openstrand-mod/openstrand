#include "bossmirror_hook.h"
#include "image.h"
#include "boss_layout.h"
#include "codepatch.h"
#include "codepins.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <map>
#include <stdexcept>
namespace mod::bossmirror::hook {
namespace {
using namespace mod::game;
uint32_t floatBits(float f){uint32_t u=0;std::memcpy(&u,&f,4);return u;}
float bitsFloat(uint32_t u){float f=0;std::memcpy(&f,&u,4);return f;}
constexpr uint32_t OneBits=0x3f800000u;
std::atomic<bool> hooked{false};
std::atomic<uint64_t> watched[2]{{0},{0}};
std::atomic<uint64_t> scaledTarget[2]{{0},{0}};
std::atomic<uint32_t> scaledBits[2]{{OneBits},{OneBits}};
struct Sent { Kind kind; uint64_t target; bool finish,copy; Arrival state=Arrival::Waiting; };
std::mutex sentLock;
std::map<uint32_t,Sent> sent;
bool accept(Kind kind,uint64_t target,bool copy,uint8_t* entry,bool& finish){
    uint32_t serial=0;
    std::memcpy(&serial,entry+(kind==Kind::Cliff?BossApplier::CliffSerial:BossApplier::HiggsSerial),4);
    std::lock_guard<std::mutex> hold(sentLock);
    auto it=sent.find(serial);
    if(it==sent.end()||it->second.kind!=kind||it->second.target!=target)return true;
    auto& hit=it->second;
#ifndef MUTANT_APPLIER_LATE
    if(hit.state!=Arrival::Waiting)return false;
#ifndef MUTANT_APPLIER_ROLE
    if(hit.copy!=copy)return false;
#endif
#endif
    hit.state=Arrival::Arrived;
    finish=hit.finish;
    return true;
}
std::atomic<uint64_t> droppedCount{0};
std::atomic<uint64_t> scaledCount{0};
std::mutex lock;
std::vector<Captured> captured;
std::mutex readLock;
ApplierRead lastRead;
uint64_t applierCalls=0;
void push(const Captured& c){
    std::lock_guard<std::mutex> l(lock);
    if(captured.size()>=64)captured.erase(captured.begin());
    captured.push_back(c);
}
// Keeps the last non-watched applier entry for the live acceptance read (attack, life damage, the detour's output and target).
void record(ApplierRead r){
#ifdef COOP_RELEASE
    (void)r;
#else
#ifdef MUTANT_APPLIER_READ_RAW
    r.out=r.raw;r.scaled=false;   // the mutant: the read never shows the detour's write
#endif
    std::lock_guard<std::mutex> l(readLock);
    r.calls=++applierCalls;
    lastRead=r;
#endif
}
float clampAmount(float v){return std::isfinite(v)?std::clamp(v,0.f,HitAmountMax):0.f;}
float loadScale(size_t i){return bitsFloat(scaledBits[i].load(std::memory_order_acquire));}
}
// The Xbox build's own first bytes: the same two appliers (same arguments, entry and component offsets; the Higgs one has its
// actor lookup inlined) compiled with other prologues. Both stay whole instructions, none relative, in the stolen 13 and 15 bytes.
const codepins::Table& pinTable(){
    static const codepins::Table pins=[]{
    codepins::Table t={
        {"cliff damage applier",BossApplier::Cliff,{0x48,0x89,0x5c,0x24,0x20,0x56,0x48,0x81,0xec,0x80,0x00,0x00,0x00},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x81,0xec,0x80,0x00,0x00,0x00}}}},
        {"higgs damage applier",BossApplier::Higgs,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x30}}}}};
#ifdef MUTANT_BOSSMIRROR_HOOK_XBOX_BYTES
    for(auto& p:t)p.builds.clear();   // the mutant: the Xbox build is held to the pinned bytes
#endif
    return t;}();
    return pins;
}
namespace {
const codepins::Table& applierPins(){return pinTable();}
}
bool verifyPins(discovery::Sampler& s,std::string& why){
    why=codepins::check(s,applierPins());
    return why.empty();
}
void watch(Kind k,uint64_t actor){watched[k==Kind::Cliff?0:1].store(actor,std::memory_order_release);}
void scale(Kind k,uint64_t target,float factor){
    const size_t i=k==Kind::Cliff?0:1;
    const float s=sanitizeScale(factor);
    if(!target||!(s<1.f)){
        scaledTarget[i].store(0,std::memory_order_release);
        scaledBits[i].store(OneBits,std::memory_order_release);
        return;
    }
    scaledBits[i].store(floatBits(s),std::memory_order_release);
    scaledTarget[i].store(target,std::memory_order_release);
}
void worldChanged(){std::lock_guard<std::mutex> hold(sentLock);sent.clear();}
void expect(uint32_t serial,Kind k,uint64_t target,bool finish,bool copy){
    std::lock_guard<std::mutex> hold(sentLock);
    sent[serial]={k,target,finish,copy};
}
Arrival receipt(uint32_t serial,bool close){
    std::lock_guard<std::mutex> hold(sentLock);
    auto it=sent.find(serial);
    if(it==sent.end())return Arrival::Missing;
    auto state=it->second.state;
    if(state==Arrival::Arrived)sent.erase(it);
    else if(close)state=it->second.state=Arrival::Missing;
    return state;
}
Action dispatchCliff(uint64_t actualActor,bool watchedMatch,uint8_t* entry){
    if(!entry)return Action::Pass;
    bool finish=false;
    if(!accept(Kind::Cliff,actualActor,watchedMatch,entry,finish))return Action::Drop;
    if(watchedMatch){
#ifndef MUTANT_APPLIER_SCALE_WATCHED
        Captured c;c.kind=Kind::Cliff;
        float f0=0,pt[3]={};uint16_t a=0;
        std::memcpy(&f0,entry+BossApplier::CliffDamage,4);std::memcpy(&a,entry+BossApplier::CliffAttack,2);
        std::memcpy(pt,entry+BossApplier::CliffPoint,12);
        c.attack=a;c.amount=clampAmount(f0);
        c.hasPoint=pointUsable(pt[0],pt[1],pt[2]);if(c.hasPoint)c.point={pt[0],pt[1],pt[2]};
        push(c);++droppedCount;return Action::Drop;
#endif
    }
    const uint64_t target=scaledTarget[0].load(std::memory_order_acquire);
#ifdef MUTANT_APPLIER_ANY_TARGET
    const bool match=target!=0;
#else
    const bool match=target!=0&&actualActor==target;
#endif
#ifdef COOP_RELEASE
    if(!match)return Action::Pass;
#endif
    ApplierRead r;r.valid=true;r.kind=Kind::Cliff;r.targetMatch=match;r.factor=loadScale(0);
    std::memcpy(&r.attack,entry+BossApplier::CliffAttack,2);
    std::memcpy(&r.raw,entry+BossApplier::CliffDamage,4);r.out=r.raw;
    if(match){
#ifndef MUTANT_APPLIER_NO_SCALE
        if(r.factor<1.f){
            const float out=scaleDamage(r.raw,r.factor);
            if(out!=r.raw){std::memcpy(entry+BossApplier::CliffDamage,&out,4);++scaledCount;r.out=out;r.scaled=true;}
        }
#endif
    }
    record(r);
    return r.scaled?Action::Scaled:Action::Pass;
}
Action dispatchHiggs(uint64_t actualEntity,bool watchedMatch,uint8_t* entry){
    if(!entry)return Action::Pass;
    bool finishMarked=false;
    if(!accept(Kind::Higgs,actualEntity,watchedMatch,entry,finishMarked))return Action::Drop;
#ifndef MUTANT_APPLIER_FINISH
    if(finishMarked){
        const uint32_t k=BossApplier::HiggsKindSpecial;
        std::memcpy(entry+BossApplier::HiggsKind,&k,4);
    }
#endif
    if(watchedMatch){
#ifndef MUTANT_APPLIER_SCALE_WATCHED
        Captured c;c.kind=Kind::Higgs;float d=0;uint16_t a=0;uint32_t k=0;
        std::memcpy(&d,entry+BossApplier::HiggsDamage,4);std::memcpy(&a,entry+BossApplier::HiggsAttack,2);
        std::memcpy(&k,entry+BossApplier::HiggsKind,4);
        c.attack=a;c.amount=clampAmount(d);
#ifndef MUTANT_APPLIER_CAPTURE_KIND
        if(k==BossApplier::HiggsKindSpecial)c.hitKind=uint8_t(k);
#endif
        push(c);++droppedCount;return Action::Drop;
#endif
    }
    const uint64_t target=scaledTarget[1].load(std::memory_order_acquire);
#ifdef MUTANT_APPLIER_ANY_TARGET
    const bool match=target!=0;
#else
    const bool match=target!=0&&actualEntity==target;
#endif
#ifdef COOP_RELEASE
    if(!match)return Action::Pass;
#endif
    ApplierRead r;r.valid=true;r.kind=Kind::Higgs;r.targetMatch=match;r.factor=loadScale(1);r.finish=finishMarked;
    std::memcpy(&r.attack,entry+BossApplier::HiggsAttack,2);
    std::memcpy(&r.raw,entry+BossApplier::HiggsDamage,4);r.out=r.raw;
    if(match){
        uint32_t kind=0;std::memcpy(&kind,entry+BossApplier::HiggsKind,4);
#ifndef MUTANT_APPLIER_SCALE_SPECIAL
        if(kind!=BossApplier::HiggsKindSpecial)
#endif
        {
#ifndef MUTANT_APPLIER_NO_SCALE
            if(r.factor<1.f){
                const float out=scaleDamage(r.raw,r.factor);
                if(out!=r.raw){std::memcpy(entry+BossApplier::HiggsDamage,&out,4);++scaledCount;r.out=out;r.scaled=true;}
            }
#endif
        }
    }
    record(r);
    return r.scaled?Action::Scaled:Action::Pass;
}
std::vector<Captured> take(){std::lock_guard<std::mutex> l(lock);auto out=std::move(captured);captured.clear();return out;}
uint64_t dropped(){return droppedCount.load();}
uint64_t scaled(){return scaledCount.load();}
bool installed(){return hooked.load();}
ApplierRead lastApplier(){std::lock_guard<std::mutex> l(readLock);return lastRead;}
void resetState(){
    watched[0].store(0,std::memory_order_release);watched[1].store(0,std::memory_order_release);
    scale(Kind::Cliff,0,1.f);scale(Kind::Higgs,0,1.f);
    worldChanged();
    droppedCount.store(0);scaledCount.store(0);
    {std::lock_guard<std::mutex> l(lock);captured.clear();}
    {std::lock_guard<std::mutex> l(readLock);lastRead=ApplierRead{};applierCalls=0;}
}
#ifdef _WIN32
namespace {
mod::ImageBase image={};
uint8_t* cliffTrampoline=nullptr;uint8_t* higgsTrampoline=nullptr;
codepatch::Group group("bossmirror");
constexpr size_t CliffBytes=13,HiggsBytes=15;   // the prologues' whole instructions (no rip-relative byte in either)
// The entry's first n bytes, then `jmp [rip]` back to the rest of it (an arena piece taken once; it stays: a game call can still be
// returning through it after shutdown put the entry back).
uint8_t* trampoline(uint8_t*& piece,uint64_t at,const uint8_t* bytes,size_t n){
    if(!piece)piece=codepatch::arena().take(48);
    if(!piece)throw std::runtime_error("boss copy trampoline allocation failed");
    std::memcpy(piece,bytes,n);const auto back=codepatch::jump(codepatch::Jump::Ind14,reinterpret_cast<uint64_t>(piece)+n,at+n);
    std::memcpy(piece+n,back.data(),back.size());codepatch::process().flush(piece,n+back.size());return piece;}
codepatch::Item patch(const char* what,uint64_t at,uint64_t to,size_t n){return codepatch::code(what,at,codepatch::jump(codepatch::Jump::Rax12,at,to,n));}
// Cliff: applier(comp, entry): the actor is comp+0x60; entry floats +0 (life damage) +4 +8 (stamina), attack u16 +0xc, hit point +0x50.
void cliffApply(uint64_t comp,uint8_t* entry){
    const uint64_t actor=*reinterpret_cast<uint64_t*>(comp+DSCliffDamageComponent::Actor);
    const uint64_t want=watched[0].load(std::memory_order_acquire);
    if(dispatchCliff(actor,want!=0&&actor==want,entry)==Action::Drop)return;
    reinterpret_cast<void(*)(uint64_t,uint8_t*)>(cliffTrampoline)(comp,entry);
}
// Higgs: applier(comp, entry): the entity is comp+0x48 (its id at +0x314 names the actor); life damage float +0x40, attack u16 +0x5c, kind +0x68.
void higgsApply(uint64_t comp,uint8_t* entry){
    const uint64_t entity=*reinterpret_cast<uint64_t*>(comp+BossApplier::HiggsComponentEntity);
    const uint64_t want=watched[1].load(std::memory_order_acquire);
    bool isWatched=false;
    if(want&&entity){
        // The actor of this component: the copy's entity (comp+0x48) must be the watched actor's entity (its id +0x314 = the actor's id +0x8).
        uint32_t id=0,mine=0;
        std::memcpy(&id,reinterpret_cast<void*>(entity+Entity::ActorId),4);
        std::memcpy(&mine,reinterpret_cast<void*>(want+GameActor::Id),4);
        isWatched=(id==mine);
    }
    if(dispatchHiggs(entity,isWatched,entry)==Action::Drop)return;
    reinterpret_cast<void(*)(uint64_t,uint8_t*)>(higgsTrampoline)(comp,entry);
}
}
void install(discovery::Sampler& s){
    if(installed())return;
    static codepins::Once checked;checked.require(s,applierPins(),"boss damage appliers");
    image=s.base;
    uint8_t cb[CliffBytes],hb[HiggsBytes];
    if(!s.read(image+BossApplier::Cliff,cb,sizeof cb)||!s.read(image+BossApplier::Higgs,hb,sizeof hb))throw std::runtime_error("boss damage appliers are not readable");
    trampoline(cliffTrampoline,image+BossApplier::Cliff,cb,sizeof cb);trampoline(higgsTrampoline,image+BossApplier::Higgs,hb,sizeof hb);
    std::string why;
    if(!group.apply({patch("cliff applier entry",image+BossApplier::Cliff,reinterpret_cast<uint64_t>(&cliffApply),CliffBytes),
                     patch("higgs applier entry",image+BossApplier::Higgs,reinterpret_cast<uint64_t>(&higgsApply),HiggsBytes)},why))
        throw std::runtime_error(why);
    hooked=true;
}
void uninstall(){
    if(!hooked.exchange(false))return;
    watched[0].store(0,std::memory_order_release);watched[1].store(0,std::memory_order_release);
    scale(Kind::Cliff,0,1.f);scale(Kind::Higgs,0,1.f);
    group.restore();
}
#else
void install(discovery::Sampler&){throw std::runtime_error("the boss damage hooks need the game");}
void uninstall(){hooked=false;watched[0]=0;watched[1]=0;scale(Kind::Cliff,0,1.f);scale(Kind::Higgs,0,1.f);}
#endif
}
