#include "codepins.h"
#include "buildsel.h"
#include "moverclamp.h"
#include "gamelayout.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include <optional>
#include <stdexcept>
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
    uint64_t vt=0;return actor&&rd(s,actor,vt)&&vt==s.base+game::DSCatcherGameActor::Vtable;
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
    int32_t n=0;uint64_t arr=0;if(!rd(s,e+game::Entity::ComponentCount,n)||n<0||n>512||!rd(s,e+game::Entity::Components,arr)||(n&&!arr))return false;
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
const codepins::Table& pinTable(){
    static const codepins::Table t={
        {"site",Site,{SiteBytes.begin(),SiteBytes.end()},
#ifndef MUTANT_MOVERCLAMP_PIN_STEAM_BYTES
            {{"xbox",{XboxSiteBytes.begin(),XboxSiteBytes.end()}}}
#endif
        },
        {"owner load",OwnerLoad,{0x4c,0x8b,0x76,0x48},   // mov r14,[rsi+0x48]: the owner entity (Xbox: mov rsi,[r14+0x48])
#ifndef MUTANT_MOVERCLAMP_PIN_STEAM_BYTES
            {{"xbox",{0x49,0x8b,0x76,0x48}}}
#endif
        },
        {"setter site",SetSite,{SetSiteBytes.begin(),SetSiteBytes.end()}},
        {"setter entity load",SetEntityLoad,{0x48,0x8b,0xf9}},   // mov rdi,rcx: the entity
        {"actor setter",ActorSet,{ActorSetBytes.begin(),ActorSetBytes.end()},
#ifndef MUTANT_MOVERCLAMP_PIN_STEAM_BYTES
            {{"xbox",{XboxActorSetBytes.begin(),XboxActorSetBytes.end()}}}
#endif
        }};
    return t;
}
const codepins::Table& ownerPinTable(){
    static const codepins::Table t={
        {"owner site",OwnerSite,{SetSiteBytes.begin(),SetSiteBytes.end()},{{"xbox",{}}}},
        {"owner entity load",OwnerEntityLoad,{0x48,0x8b,0x79,0x48},{{"xbox",{}}}}};   // mov rdi,[rcx+0x48]: the owner entity
    return t;
}
std::string verify(const discovery::Sampler& s){
#ifndef MUTANT_MOVERCLAMP_BYTES
    const bool xbox=buildsel::xbox(s);   // the third writer has no code of its own there (moverclamp.h)
    const auto& pins=pinTable();
    auto padding=[&](uint64_t at,const char* name)->std::string{
        std::array<uint8_t,13> p{};if(!s.readStrict(s.base+at,p.data(),13))return std::string("the padding ")+name+" is unreadable";
        for(auto c:p)if(c!=0xcc)return std::string("the padding ")+name+" is in use";
        return {};};
    if(!codepins::differs(s,pins[0]).empty())return "the mover's commit 0x23b5bfe differs from build 13300582";
    if(auto why=padding(Pad,"0x23b0102");!why.empty())return why;
    if(!codepins::differs(s,pins[1]).empty())return "r14 is not the mover's owner there";
    if(!codepins::differs(s,pins[2]).empty())return "the transform setter's store 0x22dffb6 differs";
    if(auto why=padding(SetPad,"0x22d03bf");!why.empty())return why;
    if(!codepins::differs(s,pins[3]).empty())return "rdi is not the entity in the setter";
    if(!xbox){
        const auto& own=ownerPinTable();
        if(!codepins::differs(s,own[0]).empty())return "the owner transform store 0x22e988f differs";
        if(auto why=padding(OwnerPad,"0x22e0c9b");!why.empty())return why;
        if(!codepins::differs(s,own[1]).empty())return "rdi is not the owner entity at 0x22e97fa";
    }
    if(!codepins::differs(s,pins[4]).empty())return "the actor transform setter 0x22f8aa0 differs";
    uint64_t slot=0,setup=0;
    if(!rd(s,s.base+game::DSCatcherGameActor::Vtable+ActorSetSlot,slot)||slot!=s.base+ActorSet)return "the catcher actor class's setter slot is not 0x22f8aa0";
#ifndef MUTANT_MOVERCLAMP_SLOT
    if(!rd(s,s.base+game::DSCatcherGameActor::Vtable+CatcherSetupSlot,setup)||setup!=s.base+CatcherActorSetup)return "0x3daf3e8 is not the catcher actor class (its +0xb8 is not 0x2a0db30)";
#endif
#else
    (void)s;
#endif
    return {};
}
std::vector<uint8_t> thunk(uint64_t fn,bool xbox){
    std::vector<uint8_t> t;auto b=[&](std::initializer_list<uint8_t> x){t.insert(t.end(),x);};
    b({0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53});   // push rax rcx rdx r8 r9 r10 r11 (aligned: the call's 8 + 56)
    b({0x48,0x83,0xec,0x30});                                     // sub rsp,0x30: shadow + 16 bytes for x, y
#ifndef MUTANT_MOVERCLAMP_XBOX_REGS
    if(xbox)b({0xc5,0x79,0x11,0x44,0x24,0x20});else               // vmovupd [rsp+0x20],xmm8 (Xbox)
#else
    (void)xbox;
#endif
    b({0xc5,0xf9,0x11,0x74,0x24,0x20});                           // vmovupd [rsp+0x20],xmm6
#ifndef MUTANT_MOVERCLAMP_XBOX_REGS
    if(xbox)b({0x48,0x89,0xf1});else                              // mov rcx,rsi (the entity, Xbox)
#endif
    b({0x4c,0x89,0xf1});                                          // mov rcx,r14 (the entity)
    b({0x48,0x8d,0x54,0x24,0x20});                                // lea rdx,[rsp+0x20]
    b({0x48,0xb8});for(int i=0;i<8;++i)t.push_back(uint8_t(fn>>(8*i)));b({0xff,0xd0});   // call clamp
#ifndef MUTANT_MOVERCLAMP_XBOX_REGS
    if(xbox)b({0xc5,0x79,0x10,0x44,0x24,0x20});else               // vmovupd xmm8,[rsp+0x20]
#endif
    b({0xc5,0xf9,0x10,0x74,0x24,0x20});                           // vmovupd xmm6,[rsp+0x20]
    b({0x48,0x83,0xc4,0x30});
    b({0x41,0x5b,0x41,0x5a,0x41,0x59,0x41,0x58,0x5a,0x59,0x58});  // pop r11 r10 r9 r8 rdx rcx rax
#ifndef MUTANT_MOVERCLAMP_XBOX_REGS
    if(xbox)t.insert(t.end(),XboxSiteBytes.begin(),XboxSiteBytes.end());else
#endif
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
namespace {
std::atomic<bool> on{false};std::optional<codepatch::Group> group;
bool clampThunk(uint64_t e,double* p){return clamp(e,p);}
}
void install(discovery::Sampler& s,const Code& c){
    if(on.load())return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    uint8_t* code=c.thunks;if(!code)throw std::runtime_error("no memory for the thunk");
    auto& memory=c.memory?*c.memory:codepatch::process();
    const bool xbox=buildsel::xbox(s);
    const auto t=thunk(reinterpret_cast<uint64_t>(&clampThunk),xbox),t2=setThunk(reinterpret_cast<uint64_t>(&clampThunk));
    std::memcpy(code,t.data(),t.size());std::memcpy(code+256,t2.data(),t2.size());   // the setter's thunk 256 bytes in,
    std::memcpy(code+512,t2.data(),t2.size());                                       // and again for the owner setter's store
    memory.flush(code,1024);
    const uint64_t thunkAt=reinterpret_cast<uint64_t>(code);const mod::ImageBase B=s.base;
    using codepatch::Jump;using codepatch::jump;
    // Each site becomes `call` its padding (`mov r11, thunk; jmp r11`) and nops over the rest of the store. The Xbox build has
    // no third store (its owner setter jumps into the entity setter), so no third site.
    const size_t siteSize=xbox?XboxSiteBytes.size():SiteBytes.size();
    std::vector<codepatch::Item> items={
        codepatch::code("pad",B+Pad,jump(Jump::R11_13,B+Pad,thunkAt)),
        codepatch::code("site",B+Site,jump(Jump::Call5,B+Site,B+Pad,siteSize)),
        codepatch::code("setter pad",B+SetPad,jump(Jump::R11_13,B+SetPad,thunkAt+256)),
        codepatch::code("setter site",B+SetSite,jump(Jump::Call5,B+SetSite,B+SetPad,SetSiteBytes.size()))};
    if(!xbox){
        items.push_back(codepatch::code("owner pad",B+OwnerPad,jump(Jump::R11_13,B+OwnerPad,thunkAt+512)));
        items.push_back(codepatch::code("owner site",B+OwnerSite,jump(Jump::Call5,B+OwnerSite,B+OwnerPad,SetSiteBytes.size())));
    }
    // The catcher actor class's setter slot (one aligned eight-byte store): no other class reaches setActor().
    items.push_back(codepatch::slot("catcher actor setter slot",B+game::DSCatcherGameActor::Vtable+ActorSetSlot,reinterpret_cast<uint64_t>(&setActor)));
    if(c.memory&&c.table)group.emplace("moverclamp",*c.memory,*c.table);else group.emplace("moverclamp");
    std::string why;if(!group->apply(items,why))throw std::runtime_error(why);
    on.store(true);
}
void uninstall(){if(!on.exchange(false))return;if(group)group->restore();releaseAll();}
bool installed(){return on.load();}
#ifdef _WIN32
void install(discovery::Sampler& s){
    static uint8_t* thunks=codepatch::arena().take(1024);   // kept for the process: a thread may still be in a thunk
    Code c;c.thunks=thunks;install(s,c);}
#else
void install(discovery::Sampler&){throw std::runtime_error("the mover clamp needs the game");}
#endif
}
