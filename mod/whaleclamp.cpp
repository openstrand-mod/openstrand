#include "whaleclamp.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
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
    std::array<uint8_t,9> b{};if(!s.readStrict(s.base+Site,b.data(),9)||b!=SiteBytes)return "the whale's mover call 0x2a512b9 differs from build 13300582";
    std::array<uint8_t,13> p{};if(!s.readStrict(s.base+Pad,p.data(),13))return "the padding 0x2a513ef is unreadable";
    for(auto c:p)if(c!=0xcc)return "the padding 0x2a513ef is in use";
    // rsi is the whale component (0x2a50f38 mov rsi,rcx), r15 the mover (0x2a50f9b mov r15,rax).
    static const uint8_t w[3]={0x48,0x8b,0xf1};std::array<uint8_t,3> g{};if(!s.readStrict(s.base+0x2a50f38,g.data(),3)||std::memcmp(g.data(),w,3))return "the whale component is not rsi there";
#else
    (void)s;
#endif
    return {};
}
std::vector<uint8_t> thunk(uint64_t clampFn,uint64_t){
    std::vector<uint8_t> t;auto b=[&](std::initializer_list<uint8_t> x){t.insert(t.end(),x);};
    b({0x50,0x52,0x41,0x50,0x41,0x51});                 // push rax, rdx, r8, r9
    b({0x48,0x83,0xec,0x28});                          // sub rsp,0x28 (aligned: the call pushed 8, four pushes)
    b({0x48,0x89,0xf1});                               // mov rcx,rsi (the whale component)
    b({0x48,0x8b,0x54,0x24,0x38});                     // mov rdx,[rsp+0x38] (the saved rdx: &transform)
    b({0x48,0xb8});for(int i=0;i<8;++i)t.push_back(uint8_t(clampFn>>(8*i)));b({0xff,0xd0});   // call clamp
    b({0x48,0x83,0xc4,0x28});b({0x41,0x59,0x41,0x58,0x5a,0x58});                         // add rsp; pop r9, r8, rdx, rax
    b({0x4c,0x89,0xf9});b({0xc5,0xf8,0x77});b({0xff,0x60,0x68});                         // mov rcx,r15; vzeroupper; jmp [rax+0x68]
    return t;
}
namespace {
std::atomic<bool> on{false};Code* active=nullptr;
// The code writes of the install, in order, with the bytes each replaced.
struct Patch {uint64_t at;std::vector<uint8_t> old;};std::vector<Patch> patches;
void patch(Code& c,uint64_t at,const void* bytes,size_t n){
    Patch p{at,std::vector<uint8_t>(n)};c.read(at,p.old.data(),n);
    c.write(at,bytes,n);patches.push_back(std::move(p));}
// Newest first; a restore that fails is skipped (the rest still go back).
void undo(Code& c){
#ifndef MUTANT_WHALECLAMP_PARTIAL
    for(auto it=patches.rbegin();it!=patches.rend();++it)try{c.write(it->at,it->old.data(),it->old.size());}catch(...){}
#endif
    patches.clear();}
bool clampThunk(uint64_t whale,double* position){return clamp(whale,position);}
}
void install(discovery::Sampler& s,Code& c){
    if(on.load())return;
    if(auto why=verify(s);!why.empty())throw std::runtime_error(why);
    uint8_t* code=c.thunks();if(!code)throw std::runtime_error("no memory for the thunk");
    const auto t=thunk(reinterpret_cast<uint64_t>(&clampThunk),s.base+Site+9);std::memcpy(code,t.data(),t.size());
#ifdef _WIN32
    FlushInstructionCache(GetCurrentProcess(),code,t.size());
#endif
    try{
        uint8_t pad[13]={0x49,0xbb};const uint64_t to=reinterpret_cast<uint64_t>(code);std::memcpy(pad+2,&to,8);pad[10]=0x41;pad[11]=0xff;pad[12]=0xe3;   // mov r11,thunk; jmp r11
        patch(c,s.base+Pad,pad,13);
        uint8_t call[9]={0xe8,0,0,0,0,0x90,0x90,0x90,0x90};const int32_t rel=int32_t(int64_t(Pad)-int64_t(Site+5));std::memcpy(call+1,&rel,4);
        patch(c,s.base+Site,call,9);
    }catch(...){undo(c);throw;}
    active=&c;on.store(true);
}
void uninstall(){if(!on.exchange(false))return;if(active)undo(*active);active=nullptr;releaseAll();}
bool installed(){return on.load();}
#ifdef _WIN32
namespace {
struct GameCode final:Code {
    uint8_t* page=nullptr;
    void read(uint64_t at,void* out,size_t n) override {std::memcpy(out,reinterpret_cast<const void*>(at),n);}
    void write(uint64_t at,const void* bytes,size_t n) override {
        DWORD old=0,ignored=0;if(!VirtualProtect(reinterpret_cast<void*>(at),n,PAGE_EXECUTE_READWRITE,&old))throw std::runtime_error("code cannot be written");
        std::memcpy(reinterpret_cast<void*>(at),bytes,n);VirtualProtect(reinterpret_cast<void*>(at),n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(at),n);}
    uint8_t* thunks() override {
        if(!page)page=static_cast<uint8_t*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
        return page;}
};
GameCode gameCode;
}
void install(discovery::Sampler& s){install(s,gameCode);}
#else
void install(discovery::Sampler&){throw std::runtime_error("the whale clamp needs the game");}
#endif
}
