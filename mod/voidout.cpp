#include "codepins.h"
#include "buildsel.h"
#include "image.h"
#include "voidout.h"
#include "bt_layout.h"
#include <cmath>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::voidout {
Table read(const discovery::Sampler& s,mod::ImageBase base,bool includePending){
    Table t;uint64_t c=0,list=0;int32_t n=0;
    if(!s.read(base+game::DSCatcherManager::Slot,&c,8)||!c||!s.read(c+game::DSCatcherManager::Craters,&n,4)||!s.read(c+game::DSCatcherManager::Craters+8,&list,8)||!s.read(c+game::DSCatcherManager::CraterCounter,&t.counter,4))return t;
#ifdef MUTANT_GROUPVOIDOUTS_PENDING
    includePending=false;
#endif
    for(unsigned which=0;which<(includePending?2u:1u);++which){
        if(which&&(!s.read(c+game::DSCatcherManager::Pending,&n,4)||!s.read(c+game::DSCatcherManager::Pending+8,&list,8)))return Table{};
        if(n<0||n>512||(n&&!list))return t;
        std::vector<uint8_t> raw(size_t(n)*game::CatcherCrater::Stride);if(n&&!s.read(list,raw.data(),raw.size()))return t;
        for(int i=0;i<n;++i){
            const uint8_t* r=raw.data()+size_t(i)*game::CatcherCrater::Stride;Crater k;uint32_t flags=0;uint32_t area=0;
            std::memcpy(k.position.data(),r+game::CatcherCrater::Position,24);std::memcpy(&k.radius,r+game::CatcherCrater::Radius,4);std::memcpy(&k.id,r+game::CatcherCrater::Id,4);
            std::memcpy(&area,r+game::CatcherCrater::Area,4);std::memcpy(&k.yaw,r+game::CatcherCrater::Yaw,4);std::memcpy(&flags,r+game::CatcherCrater::Flags,4);
            k.area=area&0xffff;k.disabled=flags&1;k.active=r[game::CatcherCrater::Activated]!=0;
            bool sane=std::isfinite(k.radius)&&k.radius>0&&k.radius<1000;for(auto v:k.position)sane=sane&&std::isfinite(v)&&std::fabs(v)<100000;
            if(sane&&!(flags&2))t.craters.push_back(k);
        }
    }
    t.readable=true;return t;
}
ds::CargoEvent encode(const Crater& k){
    ds::CargoEvent e;e.type=WireType;e.item=uint32_t(std::lround(double(k.radius)*100));e.ref=(k.area&0xffff)|(uint64_t(k.disabled)<<16);
    e.position=k.position;e.yaw=std::remainder(double(k.yaw),2*3.14159265358979323846);return e;
}
std::optional<Crater> decode(const ds::CargoEvent& e){
    if(e.type!=WireType||!e.item||e.item>100000)return std::nullopt;
    Crater k;k.radius=float(e.item)/100.f;k.area=uint32_t(e.ref&0xffff);k.disabled=(e.ref>>16)&1;k.position=e.position;k.yaw=float(e.yaw);
    for(auto v:k.position)if(!std::isfinite(v))return std::nullopt;
    return k;
}
std::vector<Crater> Sync::observe(const Table& t){
    std::vector<Crater> out;if(!t.readable)return out;
#ifndef MUTANT_VOIDOUT_LOAD
    if(primed_&&t.counter<counter_)primed_=false;                     // a load rewrote the list and the counter
#endif
    if(!primed_){primed_=true;counter_=t.counter;return out;}
    for(auto& k:t.craters){
        if(k.id<=counter_)continue;
#ifndef MUTANT_VOIDOUT_ECHO
        if(mine_.count(k.id))continue;
#endif
        out.push_back(k);
    }
    counter_=std::max(counter_,t.counter);
    return out;
}
bool Sync::wanted(const Table& t,const Crater& k){
    if(!t.readable)return false;
#ifndef MUTANT_VOIDOUT_TWICE
    for(auto& c:t.craters){double d=0;for(int i=0;i<3;++i){double x=c.position[size_t(i)]-k.position[size_t(i)];d+=x*x;}if(d<25)return false;}
#endif
    return true;
}
static const std::vector<codepins::Pin>& xboxGrowPins(){
    static const std::vector<codepins::Pin> v={
        {"crater alloc",GameAlloc,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x8b,0x15,-1,-1,-1,-1},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x65}}}},
        {"crater record copy",RecordCopy,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x41},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48}}}},
        {"crater free",game::Engine::Free,{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc1,0x48,0x85,0xc9,0x0f,0x84,-1,-1,-1,-1},
            {{"xbox",{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc9,0x48,0x85,0xc9,0x0f,0x84,-1,-1,-1,-1}}}}};
    return v;
}
std::string growDiffers(const discovery::Sampler& s){
#ifndef MUTANT_VOIDOUT_GROW_PINNED
    const bool xbox=buildsel::xbox(s);
#else
    const bool xbox=false;
#endif
    if(xbox){for(const auto& p:xboxGrowPins())if(auto why=codepins::compare(s,p);!why.empty())return why;return {};}
    // The Xbox build's list growth is its own function, checked above, so this pin is refused there.
    static const codepins::Pin grow{"crater list",game::CatcherNative::CraterGrow,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x41},{{"xbox",{}}}};
    return codepins::differs(s,grow);
}
uint64_t growList(const discovery::Sampler& s,uint64_t arr,uint64_t list,int32_t cap,const GrowCalls& calls,const std::function<bool(uint64_t,const void*,size_t)>& poke){
    int32_t n=0;
    if(cap<=0||!s.read(arr,&n,4)||!calls.alloc||!calls.copy||!calls.release||!poke)return 0;
    const uint64_t fresh=calls.alloc(uint64_t(cap)*game::CatcherCrater::Stride);
    if(!fresh)return 0;
#ifndef MUTANT_VOIDOUT_GROW_COUNT
    calls.copy(fresh,list,n<cap?n:cap);
#else
    calls.copy(fresh,list,cap);
#endif
    if(list)calls.release(list);
    if(!poke(arr+4,&cap,4))return 0;
    return fresh;
}
std::function<uint32_t()> nativeArea(discovery::Sampler& s){
#ifdef _WIN32
    static const uint8_t want[12]={0x48,0x85,0xc0,0x74,0x0e,0x80,0xb8,0xa8,0x00,0x00,0x00,0x00};
    if(!mod::codepins::differs(s,"area function",0x262a8c7,want,12).empty())throw std::runtime_error("area function differs");
    mod::ImageBase base=s.base;
    return [&s,base]()->uint32_t{uint64_t module=0;if(!s.read(base+game::GameModule::Slot,&module,8)||!module)return 0xffff;
        return uint32_t(reinterpret_cast<uint16_t(*)(uint64_t)>(base+game::GameModule::AreaId)(module));};
#else
    (void)s;throw std::runtime_error("voidouts need the game");
#endif
}
std::function<uint32_t(const Crater&)> craterAdder(discovery::Sampler& s,Writable writable,Grow grow,Log log){
    mod::ImageBase base=s.base;
    return [&s,base,writable,grow,log,logged=false](const Crater& k) mutable ->uint32_t{
        auto refuse=[&](){if(!logged){logged=true;if(log)log("VOIDOUT refused: crater identity or writable memory changed\n");}return uint32_t(0);};
        uint64_t c=0,resource=0;
        if(!s.read(base+game::DSCatcherManager::Slot,&c,8)||!c)return 0;
#ifndef MUTANT_VOIDOUT_CLASS
        uint64_t v=0;if(!s.read(c,&v,8)||v!=base+game::DSCatcherManager::Vtable)return refuse(); // constructor, game_offsets.md "Detecting and reproducing a voidout"
#endif
#ifndef MUTANT_VOIDOUT_WRITABLE
        if(!writable(c,game::DSCatcherManager::CraterDirty+1))return refuse();
#endif
        if(!s.read(c+game::DSCatcherManager::CraterResource,&resource,8)||!resource)return 0;   // the crater resource is not loaded
        uint64_t arr=c+game::DSCatcherManager::Pending;int32_t n=0,cap=0;uint64_t list=0;
        if(!s.read(arr,&n,4)||!s.read(arr+4,&cap,4)||!s.read(arr+8,&list,8)||n<0||n>64)return 0;
#ifndef MUTANT_VOIDOUT_WRITABLE
        if(n&&(!list||!writable(list,size_t(n)*game::CatcherCrater::Stride)))return refuse();
#endif
        if(n+1>cap||!list){
            auto grown=grow(arr,list,n+1+(n+1)/8+2);
            if(!grown)return 0;
#ifndef MUTANT_VOIDOUT_WRITABLE
            if(!writable(grown,size_t(n+1)*game::CatcherCrater::Stride))return refuse();
#endif
            *reinterpret_cast<uint64_t*>(arr+8)=grown;list=grown;
        }
#ifndef MUTANT_VOIDOUT_WRITABLE
        if(!writable(list,size_t(n+1)*game::CatcherCrater::Stride))return refuse();
#endif
        auto* r=reinterpret_cast<uint8_t*>(list+uint64_t(n)*game::CatcherCrater::Stride);std::memset(r,0,game::CatcherCrater::Stride);
        std::memcpy(r+game::CatcherCrater::Position,k.position.data(),24);std::memcpy(r+game::CatcherCrater::Radius,&k.radius,4);
        uint32_t id=++*reinterpret_cast<volatile uint32_t*>(c+game::DSCatcherManager::CraterCounter);std::memcpy(r+game::CatcherCrater::Id,&id,4);
        uint32_t area=k.area;std::memcpy(r+game::CatcherCrater::Area,&area,4);std::memcpy(r+game::CatcherCrater::Yaw,&k.yaw,4);
        uint32_t flags=k.disabled?1u:0u;std::memcpy(r+game::CatcherCrater::Flags,&flags,4);
        r[game::CatcherCrater::Activated]=1;                                                          // already activated: the crater only, no blast
        *reinterpret_cast<volatile int32_t*>(arr)=n+1;*reinterpret_cast<volatile uint8_t*>(c+game::DSCatcherManager::CraterDirty)=1;
        return id;
    };
}
std::function<uint32_t(const Crater&)> nativeAdd(discovery::Sampler& s,Log log){
#ifdef _WIN32
    if(!growDiffers(s).empty())throw std::runtime_error("crater list function differs");
    auto writable=[](uint64_t at,size_t n){MEMORY_BASIC_INFORMATION info{};
        return at&&at<0x800000000000ULL&&n<=0x800000000000ULL-at
            &&VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof info)==sizeof info&&info.State==MEM_COMMIT&&info.Protect==PAGE_READWRITE
            &&n<=info.RegionSize&&at-reinterpret_cast<uint64_t>(info.BaseAddress)<=info.RegionSize-n;};
    Grow grow=reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,int32_t)>(s.base+game::CatcherNative::CraterGrow);
    if(buildsel::xbox(s)){
        const mod::ImageBase base=s.base;discovery::Sampler* sp=&s;
        GrowCalls calls;
        calls.alloc=[base](uint64_t bytes){return reinterpret_cast<uint64_t(*)(uint64_t)>(base+GameAlloc)(bytes);};
        calls.copy=[base](uint64_t to,uint64_t from,int32_t n){reinterpret_cast<void(*)(uint64_t,uint64_t,int32_t)>(base+RecordCopy)(to,from,n);};
        calls.release=[base](uint64_t p){reinterpret_cast<void(*)(uint64_t)>(base+game::Engine::Free)(p);};
        grow=[sp,calls](uint64_t arr,uint64_t list,int32_t cap){
            return growList(*sp,arr,list,cap,calls,[](uint64_t at,const void* v,size_t n){std::memcpy(reinterpret_cast<void*>(at),v,n);return true;});};
    }
    return craterAdder(s,writable,grow,std::move(log));
#else
    (void)s;(void)log;throw std::runtime_error("voidouts need the game");
#endif
}
}
