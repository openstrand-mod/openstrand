#include "moverclamp.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::moverclamp {
namespace {
struct Entry {std::atomic<uint64_t> entity{0};std::atomic<double> x{0},y{0},radius{0};};
std::array<Entry,MaxHeld> table;std::atomic<uint64_t> moved{0};
template<class T>bool rd(const discovery::Sampler& s,uint64_t a,T& v){return a&&s.readStrict(a,&v,sizeof v);}
uint64_t typeOf(const discovery::Sampler& s,uint64_t object){
    uint64_t vt=0,fn=0;uint8_t code[8]{};
    if(!rd(s,object,vt)||!rd(s,vt,fn)||!s.readStrict(fn,code,8)||code[0]!=0x48||code[1]!=0x8d||code[2]!=0x05||code[7]!=0xc3)return 0;
    int32_t disp=0;std::memcpy(&disp,code+3,4);return uint64_t(int64_t(fn)+7+disp);
}
}
bool hold(uint64_t e,double x,double y,double r){
    if(!e||!std::isfinite(x)||!std::isfinite(y)||!(r>0))return false;
    Entry* slot=nullptr;for(auto& t:table)if(t.entity.load()==e){slot=&t;break;}
    if(!slot)for(auto& t:table)if(!t.entity.load()){slot=&t;break;}
    if(!slot)return false;
    slot->entity.store(0,std::memory_order_release);slot->x.store(x);slot->y.store(y);slot->radius.store(r);slot->entity.store(e,std::memory_order_release);return true;
}
void release(uint64_t e){for(auto& t:table)if(t.entity.load()==e)t.entity.store(0,std::memory_order_release);}
void releaseAll(){for(auto& t:table)t.entity.store(0,std::memory_order_release);}
size_t held(){size_t n=0;for(auto& t:table)n+=t.entity.load()!=0;return n;}
bool holding(uint64_t e){if(!e)return false;for(auto& t:table)if(t.entity.load()==e)return true;return false;}
bool clamp(uint64_t e,double* p){
    if(!e||!p)return false;
    for(auto& t:table){
#ifndef MUTANT_MOVERCLAMP_LOOKUP
        if(t.entity.load(std::memory_order_acquire)!=e)continue;
#else
        if(!t.entity.load(std::memory_order_acquire))continue;
#endif
        const double ax=t.x.load(),ay=t.y.load(),r=t.radius.load(),dx=p[0]-ax,dy=p[1]-ay,d=std::hypot(dx,dy);
        if(!std::isfinite(d)||d<=r)return false;
#ifndef MUTANT_MOVERCLAMP_MATH
        p[0]=ax+dx*r/d;p[1]=ay+dy*r/d;
#else
        p[0]=ax;
#endif
        moved.fetch_add(1,std::memory_order_relaxed);return true;}
    return false;
}
uint64_t clamped(){return moved.load();}
bool catcherActor(const discovery::Sampler& s,uint64_t actor){
#ifndef MUTANT_MOVERCLAMP_CLASS
    uint64_t vt=0;return actor&&rd(s,actor,vt)&&vt==s.base+CatcherActorVtable;
#else
    (void)s;return actor!=0;
#endif
}
void setActor(uint64_t actor,const uint8_t* src){
    uint8_t* a=reinterpret_cast<uint8_t*>(actor);
    std::memmove(a+ActorPlace,src,24);
    if(a+ActorBasis!=src+24)std::memmove(a+ActorBasis,src+24,36);
#ifndef MUTANT_MOVERCLAMP_ACTOR
    double xy[2];std::memcpy(xy,a+ActorPlace,16);if(clamp(actor,xy))std::memcpy(a+ActorPlace,xy,16);
#endif
}
bool hasMover(const discovery::Sampler& s,uint64_t e){
    int32_t n=0;uint64_t arr=0;if(!rd(s,e+0x90,n)||n<0||n>512||!rd(s,e+0x98,arr)||(n&&!arr))return false;
    uint16_t lo=0xffff,span=0;rd(s,s.base+MoverType,lo);rd(s,s.base+MoverType+2,span);
    for(int32_t i=0;i<n;++i){uint64_t c=0;if(!rd(s,arr+8*uint64_t(i),c)||!c)continue;const uint64_t t=typeOf(s,c);if(!t)continue;
#ifndef MUTANT_MOVERCLAMP_MOVER
        if(t==s.base+MoverType)return true;
        uint16_t id=0xffff;if(lo!=0xffff&&rd(s,t,id)&&id!=0xffff&&uint16_t(id-lo)<=span)return true;
#else
        return true;
#endif
    }
    return false;
}
std::string verify(const discovery::Sampler& s){
#ifndef MUTANT_MOVERCLAMP_BYTES
    std::array<uint8_t,9> b{};if(!s.readStrict(s.base+Site,b.data(),9)||b!=SiteBytes)return "the mover's commit 0x23b5bfe differs from build 13300582";
    std::array<uint8_t,13> p{};if(!s.readStrict(s.base+Pad,p.data(),13))return "the padding 0x23b0102 is unreadable";
    for(auto c:p)if(c!=0xcc)return "the padding 0x23b0102 is in use";
    static const uint8_t owner[4]={0x4c,0x8b,0x76,0x48};std::array<uint8_t,4> o{};   // mov r14,[rsi+0x48]: the owner entity
    if(!s.readStrict(s.base+OwnerLoad,o.data(),4)||std::memcmp(o.data(),owner,4))return "r14 is not the mover's owner there";
    std::array<uint8_t,8> b2{};if(!s.readStrict(s.base+SetSite,b2.data(),8)||b2!=SetSiteBytes)return "the transform setter's store 0x22dffb6 differs";
    if(!s.readStrict(s.base+SetPad,p.data(),13))return "the padding 0x22d03bf is unreadable";
    for(auto c:p)if(c!=0xcc)return "the padding 0x22d03bf is in use";
    static const uint8_t ent[3]={0x48,0x8b,0xf9};std::array<uint8_t,3> e{};   // mov rdi,rcx: the entity
    if(!s.readStrict(s.base+SetEntityLoad,e.data(),3)||std::memcmp(e.data(),ent,3))return "rdi is not the entity in the setter";
    std::array<uint8_t,8> b3{};if(!s.readStrict(s.base+OwnerSite,b3.data(),8)||b3!=SetSiteBytes)return "the owner transform store 0x22e988f differs";
    if(!s.readStrict(s.base+OwnerPad,p.data(),13))return "the padding 0x22e0c9b is unreadable";
    for(auto c:p)if(c!=0xcc)return "the padding 0x22e0c9b is in use";
    static const uint8_t own3[4]={0x48,0x8b,0x79,0x48};std::array<uint8_t,4> o3{};   // mov rdi,[rcx+0x48]: the owner entity
    if(!s.readStrict(s.base+OwnerEntityLoad,o3.data(),4)||std::memcmp(o3.data(),own3,4))return "rdi is not the owner entity at 0x22e97fa";
    std::array<uint8_t,0x32> as{};if(!s.readStrict(s.base+ActorSet,as.data(),as.size())||as!=ActorSetBytes)return "the actor transform setter 0x22f8aa0 differs";
    uint64_t slot=0,setup=0;
    if(!rd(s,s.base+CatcherActorVtable+ActorSetSlot,slot)||slot!=s.base+ActorSet)return "the catcher actor class's setter slot is not 0x22f8aa0";
#ifndef MUTANT_MOVERCLAMP_SLOT
    if(!rd(s,s.base+CatcherActorVtable+CatcherSetupSlot,setup)||setup!=s.base+CatcherActorSetup)return "0x3daf3e8 is not the catcher actor class (its +0xb8 is not 0x2a0db30)";
#endif
#else
    (void)s;
#endif
    return {};
}
std::vector<uint8_t> thunk(uint64_t fn){
    std::vector<uint8_t> t;auto b=[&](std::initializer_list<uint8_t> x){t.insert(t.end(),x);};
    b({0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53});   // push rax rcx rdx r8 r9 r10 r11 (aligned: the call's 8 + 56)
    b({0x48,0x83,0xec,0x30});                                     // sub rsp,0x30: shadow + 16 bytes for x, y
    b({0xc5,0xf9,0x11,0x74,0x24,0x20});                           // vmovupd [rsp+0x20],xmm6
    b({0x4c,0x89,0xf1});                                          // mov rcx,r14 (the entity)
    b({0x48,0x8d,0x54,0x24,0x20});                                // lea rdx,[rsp+0x20]
    b({0x48,0xb8});for(int i=0;i<8;++i)t.push_back(uint8_t(fn>>(8*i)));b({0xff,0xd0});   // call clamp
    b({0xc5,0xf9,0x10,0x74,0x24,0x20});                           // vmovupd xmm6,[rsp+0x20]
    b({0x48,0x83,0xc4,0x30});
    b({0x41,0x5b,0x41,0x5a,0x41,0x59,0x41,0x58,0x5a,0x59,0x58});  // pop r11 r10 r9 r8 rdx rcx rax
    t.insert(t.end(),SiteBytes.begin(),SiteBytes.end());          // the original store
    b({0xc3});
    return t;
}
std::vector<uint8_t> setThunk(uint64_t fn){
    std::vector<uint8_t> t;auto b=[&](std::initializer_list<uint8_t> x){t.insert(t.end(),x);};
    b({0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53});
    b({0x48,0x83,0xec,0x30});
    b({0xc5,0xf9,0x11,0x44,0x24,0x20});                           // vmovupd [rsp+0x20],xmm0
    b({0x48,0x89,0xf9});                                          // mov rcx,rdi (the entity)
    b({0x48,0x8d,0x54,0x24,0x20});
    b({0x48,0xb8});for(int i=0;i<8;++i)t.push_back(uint8_t(fn>>(8*i)));b({0xff,0xd0});
    b({0xc5,0xf9,0x10,0x44,0x24,0x20});                           // vmovupd xmm0,[rsp+0x20]
    b({0x48,0x83,0xc4,0x30});
    b({0x41,0x5b,0x41,0x5a,0x41,0x59,0x41,0x58,0x5a,0x59,0x58});
    t.insert(t.end(),SetSiteBytes.begin(),SetSiteBytes.end());b({0xc3});
    return t;
}
#ifdef _WIN32
namespace {
std::atomic<bool> on{false};uint64_t base=0;uint8_t* code=nullptr;std::array<uint8_t,9> savedSite{};std::array<uint8_t,13> savedPad{};std::array<uint8_t,8> savedSet{};std::array<uint8_t,13> savedSetPad{};uint64_t savedSlot=0;std::array<uint8_t,8> savedOwner{};std::array<uint8_t,13> savedOwnerPad{};
bool clampThunk(uint64_t e,double* p){return clamp(e,p);}
void writeCode(uint64_t at,const void* bytes,size_t n){
    DWORD old=0,ignored=0;if(!VirtualProtect(reinterpret_cast<void*>(at),n,PAGE_EXECUTE_READWRITE,&old))throw std::runtime_error("code cannot be written");
    std::memcpy(reinterpret_cast<void*>(at),bytes,n);VirtualProtect(reinterpret_cast<void*>(at),n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(at),n);}
}
void install(discovery::Sampler& s){
    if(on.load())return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    base=s.base;const auto t=thunk(reinterpret_cast<uint64_t>(&clampThunk));
    if(!code){code=static_cast<uint8_t*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!code)throw std::runtime_error("no memory for the thunk");}
    std::memcpy(code,t.data(),t.size());FlushInstructionCache(GetCurrentProcess(),code,t.size());
    std::memcpy(savedSite.data(),reinterpret_cast<void*>(s.base+Site),9);std::memcpy(savedPad.data(),reinterpret_cast<void*>(s.base+Pad),13);
    uint8_t pad[13]={0x49,0xbb};const uint64_t to=reinterpret_cast<uint64_t>(code);std::memcpy(pad+2,&to,8);pad[10]=0x41;pad[11]=0xff;pad[12]=0xe3;
    writeCode(s.base+Pad,pad,13);
    uint8_t call[9]={0xe8,0,0,0,0,0x90,0x90,0x90,0x90};const int32_t rel=int32_t(int64_t(Pad)-int64_t(Site+5));std::memcpy(call+1,&rel,4);
    writeCode(s.base+Site,call,9);
    // The setter's site: its own thunk 256 bytes further in the same page.
    const auto t2=setThunk(reinterpret_cast<uint64_t>(&clampThunk));std::memcpy(code+256,t2.data(),t2.size());FlushInstructionCache(GetCurrentProcess(),code+256,t2.size());
    std::memcpy(savedSet.data(),reinterpret_cast<void*>(s.base+SetSite),8);std::memcpy(savedSetPad.data(),reinterpret_cast<void*>(s.base+SetPad),13);
    uint8_t pad2[13]={0x49,0xbb};const uint64_t to2=reinterpret_cast<uint64_t>(code+256);std::memcpy(pad2+2,&to2,8);pad2[10]=0x41;pad2[11]=0xff;pad2[12]=0xe3;
    writeCode(s.base+SetPad,pad2,13);
    uint8_t call2[8]={0xe8,0,0,0,0,0x90,0x90,0x90};const int32_t rel2=int32_t(int64_t(SetPad)-int64_t(SetSite+5));std::memcpy(call2+1,&rel2,4);
    writeCode(s.base+SetSite,call2,8);
    // The component-owner setter's store: the setter's thunk again, 512 bytes in.
    std::memcpy(code+512,t2.data(),t2.size());FlushInstructionCache(GetCurrentProcess(),code+512,t2.size());
    std::memcpy(savedOwner.data(),reinterpret_cast<void*>(s.base+OwnerSite),8);std::memcpy(savedOwnerPad.data(),reinterpret_cast<void*>(s.base+OwnerPad),13);
    {uint8_t pad3[13]={0x49,0xbb};const uint64_t to3=reinterpret_cast<uint64_t>(code+512);std::memcpy(pad3+2,&to3,8);pad3[10]=0x41;pad3[11]=0xff;pad3[12]=0xe3;
     writeCode(s.base+OwnerPad,pad3,13);
     uint8_t call3[8]={0xe8,0,0,0,0,0x90,0x90,0x90};const int32_t rel3=int32_t(int64_t(OwnerPad)-int64_t(OwnerSite+5));std::memcpy(call3+1,&rel3,4);
     writeCode(s.base+OwnerSite,call3,8);}
    // The catcher actor class's setter slot (one aligned eight-byte store): no other class reaches setActor().
    savedSlot=*reinterpret_cast<const uint64_t*>(s.base+CatcherActorVtable+ActorSetSlot);
    const uint64_t fn=reinterpret_cast<uint64_t>(&setActor);writeCode(s.base+CatcherActorVtable+ActorSetSlot,&fn,8);on.store(true);
}
void uninstall(){if(!on.exchange(false))return;writeCode(base+Site,savedSite.data(),9);writeCode(base+Pad,savedPad.data(),13);
    writeCode(base+SetSite,savedSet.data(),8);writeCode(base+SetPad,savedSetPad.data(),13);writeCode(base+CatcherActorVtable+ActorSetSlot,&savedSlot,8);
    writeCode(base+OwnerSite,savedOwner.data(),8);writeCode(base+OwnerPad,savedOwnerPad.data(),13);releaseAll();}
bool installed(){return on.load();}
#else
void install(discovery::Sampler&){throw std::runtime_error("the mover clamp needs the game");}
void uninstall(){releaseAll();}
bool installed(){return false;}
#endif
}
