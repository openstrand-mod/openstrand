// perception_hooks.h: the notice filter the game calls, guarded memory, never-freed memory and the stimulus export.
#include "perception_hooks.h"
#include <cstring>
#if defined(_WIN32)&&!defined(COOP_RELEASE)
#include <windows.h>
#define PERCEPTION_HOOKS 1
#endif
namespace mod::perception::hooks {
Filters& filters(){static Filters f;return f;}
Mutes& mutes(){static Mutes m;return m;}
#ifdef PERCEPTION_HOOKS
bool peek(uint64_t at,void* out,size_t n){SIZE_T c=0;return at&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),out,n,&c)&&c==n;}
bool poke(uint64_t at,const void* in,size_t n){SIZE_T c=0;return at&&WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),in,n,&c)&&c==n;}
namespace {
const Read reader=[](uint64_t a,void* o,size_t n){return peek(a,o,n);};
const Write writer=[](uint64_t a,const void* i,size_t n){return poke(a,i,n);};
using Filter=bool(*)(uint8_t,uint64_t,uint64_t,uint64_t);
// The game calls this as N+0x560: `call r10` with cl = kind, rdx = the entry, r8 = N, r9 = the AI's request context;
// al = keep the entry. A slot that is not live any more (put back while a worker was on its way here) still goes on to
// the AI's own filter.
bool perceptionNoticeFilter(uint8_t kind,uint64_t entry,uint64_t n,uint64_t ctx) noexcept {
    FilterSlot* s=filterFind(filters(),n);
    if(!s)return true;   // never ours: what a null filter means
    try{if(decide(*s,kind,entry,n,reader,writer)==Verdict::Reject)return false;}catch(...){}
    const uint64_t o=s->original.load(std::memory_order_acquire);
    return o?reinterpret_cast<Filter>(o)(kind,entry,n,ctx):true;
}
}
bool available(std::string&){return true;}
uint64_t filterFunction(){return reinterpret_cast<uint64_t>(&perceptionNoticeFilter);}
uint8_t* allocate(size_t n,bool executable){
    return static_cast<uint8_t*>(VirtualAlloc(nullptr,n,MEM_COMMIT|MEM_RESERVE,executable?PAGE_EXECUTE_READWRITE:PAGE_READWRITE));}
bool createStimulus(uint64_t base,uint64_t resource,uint64_t entity,std::string& why){
    std::array<uint8_t,CreateBytes.size()> pin{};
    if(!peek(base+CreateVisualStimulus,pin.data(),pin.size())||pin!=CreateBytes){why="the stimulus export's first bytes differ";return false;}
    using Create=bool(*)(uint64_t,uint64_t);
    if(!reinterpret_cast<Create>(base+CreateVisualStimulus)(resource,entity)){why="the game made no node";return false;}
    return true;}
bool shutdown(){
    bool any=false;for(const auto& s:filters())any=any||s.live;for(const auto& s:mutes())any=any||s.live;
    filterRestore(filters(),filterFunction(),reader,writer);muteRestore(mutes(),reader,writer);return any;}
#else
bool peek(uint64_t,void*,size_t){return false;}
bool poke(uint64_t,const void*,size_t){return false;}
bool available(std::string& why){
#ifdef COOP_RELEASE
    why="a release build has no lab instruments";
#else
    why="Windows only";
#endif
    return false;}
uint64_t filterFunction(){return 0;}
uint8_t* allocate(size_t,bool){return nullptr;}
bool createStimulus(uint64_t,uint64_t,uint64_t,std::string& why){why="Windows lab builds only";return false;}
bool shutdown(){return false;}
#endif
}
