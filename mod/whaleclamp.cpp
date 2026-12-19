#include "codepins.h"
#include "whaleclamp.h"
#include "buildsel.h"
#include "image.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include <optional>
#include <stdexcept>
namespace mod::whaleclamp {
namespace {
struct Entry {std::atomic<uint64_t> whale{0};std::atomic<double> x{0},y{0},z{0},radius{0};};
std::array<Entry,MaxHeld> table;std::atomic<uint64_t> moved{0};
}
bool hold(uint64_t whale,double x,double y,double z,double radius){
    if(!whale||!std::isfinite(x)||!std::isfinite(y)||!(radius>0))return false;
    Entry* slot=nullptr;
    for(auto& e:table)if(e.whale.load()==whale){slot=&e;break;}
    if(!slot)for(auto& e:table)if(!e.whale.load()){slot=&e;break;}
    if(!slot)return false;
    slot->whale.store(0,std::memory_order_release);   // not read while it changes
    slot->x.store(x);slot->y.store(y);slot->z.store(z);slot->radius.store(radius);
    slot->whale.store(whale,std::memory_order_release);return true;
}
void release(uint64_t whale){for(auto& e:table)if(e.whale.load()==whale)e.whale.store(0,std::memory_order_release);}
void releaseAll(){for(auto& e:table)e.whale.store(0,std::memory_order_release);}
size_t held(){size_t n=0;for(auto& e:table)n+=e.whale.load()!=0;return n;}
bool clamp(uint64_t whale,double* p){
    if(!whale||!p)return false;
    for(auto& e:table){
#ifndef MUTANT_WHALECLAMP_LOOKUP
        if(e.whale.load(std::memory_order_acquire)!=whale)continue;
#else
        if(!e.whale.load(std::memory_order_acquire))continue;
#endif
        const double ax=e.x.load(),ay=e.y.load(),r=e.radius.load();
        const double dx=p[0]-ax,dy=p[1]-ay,d=std::hypot(dx,dy);
        if(!std::isfinite(d)||d<=r)return false;
#ifndef MUTANT_WHALECLAMP_MATH
        p[0]=ax+dx*r/d;p[1]=ay+dy*r/d;
#else
        p[0]=ax;
#endif
        moved.fetch_add(1,std::memory_order_relaxed);return true;}
    return false;
}
uint64_t clamped(){return moved.load();}
std::string verify(const discovery::Sampler& s){
#ifndef MUTANT_WHALECLAMP_BYTES
    const codepins::Pin site{"site",Site,{SiteBytes.begin(),SiteBytes.end()},{{"xbox",{XboxSiteBytes.begin(),XboxSiteBytes.end()}}}};
    if(!codepins::differs(s,site).empty())return "the whale's mover call 0x2a512b9 differs from build 13300582";
    std::array<uint8_t,13> p{};if(!s.readStrict(s.base+Pad,p.data(),13))return "the padding 0x2a513ef is unreadable";
    for(auto c:p)if(c!=0xcc)return "the padding 0x2a513ef is in use";
    // The whale component's register: rsi on the pinned build (0x2a50f38 mov rsi,rcx; r15 the mover, 0x2a50f9b mov
    // r15,rax), rbx on the Xbox app's (mov rbx,rcx; r14 the mover).
    const codepins::Pin load{"whale component load",ComponentLoad,{0x48,0x8b,0xf1},{{"xbox",{0x48,0x8b,0xd9}}}};
    if(!codepins::differs(s,load).empty())return "the whale component is not in the register the thunk reads";
#else
    (void)s;
#endif
    return {};
}
std::vector<uint8_t> thunk(uint64_t clampFn,uint64_t,bool xbox){
    std::vector<uint8_t> t;auto b=[&](std::initializer_list<uint8_t> x){t.insert(t.end(),x);};
    b({0x50,0x52,0x41,0x50,0x41,0x51});                 // push rax, rdx, r8, r9
    b({0x48,0x83,0xec,0x28});                          // sub rsp,0x28 (aligned: the call pushed 8, four pushes)
#ifndef MUTANT_WHALECLAMP_XBOX_REGS
    if(xbox)b({0x48,0x89,0xd9});else                   // mov rcx,rbx (the whale component, Xbox)
#else
    (void)xbox;
#endif
    b({0x48,0x89,0xf1});                               // mov rcx,rsi (the whale component)
    b({0x48,0x8b,0x54,0x24,0x38});                     // mov rdx,[rsp+0x38] (the saved rdx: &transform)
    b({0x48,0xb8});for(int i=0;i<8;++i)t.push_back(uint8_t(clampFn>>(8*i)));b({0xff,0xd0});   // call clamp
    b({0x48,0x83,0xc4,0x28});b({0x41,0x59,0x41,0x58,0x5a,0x58});                         // add rsp; pop r9, r8, rdx, rax
#ifndef MUTANT_WHALECLAMP_XBOX_REGS
    if(xbox)b({0x4c,0x89,0xf1});else                   // mov rcx,r14 (the mover, Xbox)
#endif
    b({0x4c,0x89,0xf9});                               // mov rcx,r15 (the mover)
    b({0xc5,0xf8,0x77});b({0xff,0x60,0x68});           // vzeroupper; jmp [rax+0x68]
    return t;
}
namespace {
std::atomic<bool> on{false};std::optional<codepatch::Group> group;
bool clampThunk(uint64_t whale,double* position){return clamp(whale,position);}
}
void install(discovery::Sampler& s,const Code& c){
    if(on.load())return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    uint8_t* code=c.thunks;if(!code)throw std::runtime_error("no memory for the thunk");
    auto& memory=c.memory?*c.memory:codepatch::process();
    const auto t=thunk(reinterpret_cast<uint64_t>(&clampThunk),s.base+Site+9,buildsel::xbox(s));std::memcpy(code,t.data(),t.size());
    memory.flush(code,t.size());
    using codepatch::Jump;using codepatch::jump;const mod::ImageBase B=s.base;
    // The padding becomes `mov r11, thunk; jmp r11`, the site `call` the padding and four nops.
    const std::vector<codepatch::Item> items={
        codepatch::code("pad",B+Pad,jump(Jump::R11_13,B+Pad,reinterpret_cast<uint64_t>(code))),
        codepatch::code("site",B+Site,jump(Jump::Call5,B+Site,B+Pad,SiteBytes.size()))};
    if(c.memory&&c.table)group.emplace("whaleclamp",*c.memory,*c.table);else group.emplace("whaleclamp");
    std::string why;if(!group->apply(items,why))throw std::runtime_error(why);
    on.store(true);
}
void uninstall(){if(!on.exchange(false))return;if(group)group->restore();releaseAll();}
bool installed(){return on.load();}
#ifdef _WIN32
void install(discovery::Sampler& s){
    static uint8_t* thunks=codepatch::arena().take(256);   // kept for the process: a thread may still be in the thunk
    Code c;c.thunks=thunks;install(s,c);}
#else
void install(discovery::Sampler&){throw std::runtime_error("the whale clamp needs the game");}
#endif
}
