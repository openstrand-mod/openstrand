#include "mulepool.h"
#include "gamelayout.h"
#include <algorithm>
#include <array>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::mulepool {
namespace {
constexpr std::array<uint8_t,5> Imm256{{0xba,0x00,0x01,0x00,0x00}};   // mov edx,0x100
}
uint32_t clamp(uint32_t want){
#ifndef MUTANT_MULEPOOL_CLAMP
    return std::clamp<uint32_t>(want,Default,Max);
#else
    return std::max<uint32_t>(want,Default);
#endif
}
std::string check(const discovery::Sampler& s){
#ifndef MUTANT_MULEPOOL_BYTES
    for(uint64_t at:{CtorImm,InitImm}){std::array<uint8_t,5> b{};if(!s.readStrict(s.base+at,b.data(),5)||b!=Imm256)return "the pool size at "+std::to_string(at)+" is not `mov edx,0x100`";}
#endif
#ifndef MUTANT_MULEPOOL_EARLY
    for(uint64_t slot:{game::MuleManager::Slot,RegistrySlot}){uint64_t v=1;if(!s.readStrict(s.base+slot,&v,8))return "a global slot is unreadable";
        if(v)return "too late: the MULE manager or the object registry exists already (the patch must land before the game's init)";}
#endif
    return {};
}
std::string install(discovery::Sampler& s,uint32_t want,uint32_t& wrote){
    wrote=Default;const uint32_t n=clamp(want);if(n==Default)return {};
    if(auto why=check(s);!why.empty())return why;
#ifdef _WIN32
    for(uint64_t at:{CtorImm,InitImm}){DWORD old=0,ignored=0;void* p=reinterpret_cast<void*>(s.base+at+1);
        if(!VirtualProtect(p,4,PAGE_EXECUTE_READWRITE,&old))return "the code cannot be written";
        std::memcpy(p,&n,4);VirtualProtect(p,4,old,&ignored);FlushInstructionCache(GetCurrentProcess(),p,4);}
    wrote=n;return {};
#else
    return "the pool patch needs the game";
#endif
}
}
