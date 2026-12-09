#include "bossmirror_hook.h"
#include "boss_layout.h"
#include "codepatch.h"
#include "codepins.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <stdexcept>
namespace mod::bossmirror::hook {
namespace {
std::atomic<bool> hooked{false};
std::atomic<uint64_t> watched[2]{{0},{0}};
std::atomic<uint64_t> droppedCount{0};
std::mutex lock;
std::vector<Captured> captured;
void push(const Captured& c){
    std::lock_guard<std::mutex> l(lock);
    if(captured.size()>=64)captured.erase(captured.begin());
    captured.push_back(c);
}
}
void watch(Kind k,uint64_t actor){watched[k==Kind::Cliff?0:1].store(actor);}
std::vector<Captured> take(){std::lock_guard<std::mutex> l(lock);auto out=std::move(captured);captured.clear();return out;}
uint64_t dropped(){return droppedCount.load();}
bool installed(){return hooked.load();}
#ifdef _WIN32
namespace {
using namespace mod::game;
uint64_t image=0;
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
float clampAmount(float v){return std::isfinite(v)?std::clamp(v,0.f,HitAmountMax):0.f;}
// Cliff: applier(comp, entry): the actor is comp+0x60; entry floats +0 (life damage) +4 +8 (stamina), attack u16 +0xc, hit point +0x50.
void cliffApply(uint64_t comp,uint8_t* entry){
    const uint64_t want=watched[0].load();
    if(want&&*reinterpret_cast<uint64_t*>(comp+DSCliffDamageComponent::Actor)==want){
        Captured c;c.kind=Kind::Cliff;
        float f0=0,pt[3]={};uint16_t a=0;
        std::memcpy(&f0,entry+BossApplier::CliffDamage,4);std::memcpy(&a,entry+BossApplier::CliffAttack,2);
        std::memcpy(pt,entry+BossApplier::CliffPoint,12);
        c.attack=a;c.amount=clampAmount(f0);
        c.hasPoint=std::isfinite(pt[0])&&std::isfinite(pt[1])&&std::isfinite(pt[2]);if(c.hasPoint)c.point={pt[0],pt[1],pt[2]};
        push(c);++droppedCount;return;
    }
    reinterpret_cast<void(*)(uint64_t,uint8_t*)>(cliffTrampoline)(comp,entry);
}
// Higgs: applier(comp, entry): the entity is comp+0x48 (its id at +0x314 names the actor); life damage float +0x40, attack u16 +0x5c.
void higgsApply(uint64_t comp,uint8_t* entry){
    const uint64_t want=watched[1].load();
    if(want){
        // The actor of this component: the copy's entity (comp+0x48) must be the watched actor's entity (its id +0x314 = the actor's id +0x8).
        uint64_t entity=*reinterpret_cast<uint64_t*>(comp+BossApplier::HiggsComponentEntity);
        uint32_t id=0,mine=0;
        if(entity)std::memcpy(&id,reinterpret_cast<void*>(entity+Entity::ActorId),4);
        std::memcpy(&mine,reinterpret_cast<void*>(want+GameActor::Id),4);
        if(entity&&id==mine){
            Captured c;c.kind=Kind::Higgs;float d=0;uint16_t a=0;
            std::memcpy(&d,entry+BossApplier::HiggsDamage,4);std::memcpy(&a,entry+BossApplier::HiggsAttack,2);
            c.attack=a;c.amount=clampAmount(d);push(c);++droppedCount;return;
        }
    }
    reinterpret_cast<void(*)(uint64_t,uint8_t*)>(higgsTrampoline)(comp,entry);
}
}
void install(discovery::Sampler& s){
    if(installed())return;
    static const codepins::Table pins={
        {"cliff damage applier",BossApplier::Cliff,{0x48,0x89,0x5c,0x24,0x20,0x56,0x48,0x81,0xec,0x80,0x00,0x00,0x00}},
        {"higgs damage applier",BossApplier::Higgs,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20}}};
    static codepins::Once checked;checked.require(s,pins,"boss damage appliers");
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
    watched[0]=0;watched[1]=0;group.restore();
}
#else
void install(discovery::Sampler&){throw std::runtime_error("the boss damage hooks need the game");}
void uninstall(){hooked=false;watched[0]=0;watched[1]=0;}
#endif
}
