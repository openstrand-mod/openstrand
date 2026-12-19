#include "mulepool.h"
#include "buildsel.h"
#include "codepins.h"
#include "gamelayout.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include "codepatch.h"
namespace mod::mulepool {
namespace {
// The six inlined constants of the Xbox init (mulepool.h XboxInit), each the pinned build's instruction and the Xbox's.
const codepins::Pin XboxPins[]={
    {"pool block size",PoolBlockSizeAt,{0xb8,0x40,0x00,0x00,0x00},{{"xbox",{0xb9,0x10,0x40,0x00,0x00}}}},            // mov ecx,0x4010
    {"pool count",PoolCountAt,{0x48,0x89,0x18},{{"xbox",{0x48,0xc7,0x00,0x00,0x01,0x00,0x00}}}},                   // mov qword [rax],0x100
    {"pool constructor loop",PoolConstructorLoopAt,{0x45,0x85,0xff},{{"xbox",{0xb9,0x00,0x01,0x00,0x00}}}},                // mov ecx,0x100
    {"pool registry loop",PoolRegistryLoopAt,{0x4d,0x8b,0xd7},{{"xbox",{0x41,0xb9,0x00,0x01,0x00,0x00}}}},               // mov r9d,0x100
    {"pool group size",PoolGroupSizeAt,{0x44,0x89,0xbe,0x7c,0x5e,0x00,0x00},{{"xbox",{0xc7,0x83,0x7c,0x5e,0x00,0x00,0x00,0x01,0x00,0x00}}}},
    {"pool registry count",PoolRegistryCountAt,{0x44,0x01,0xbe,0xc0,0x5d,0x00,0x00},{{"xbox",{0x81,0x83,0xc0,0x5d,0x00,0x00,0x00,0x01,0x00,0x00}}}},
};
static_assert(sizeof(XboxPins)/sizeof(XboxPins[0])==sizeof(XboxInit)/sizeof(XboxInit[0]),"one pin per Xbox constant");
}
bool xbox(const discovery::Sampler& s){return buildsel::xbox(s);}
uint32_t clamp(uint32_t want){
#ifndef MUTANT_MULEPOOL_CLAMP
    return std::clamp<uint32_t>(want,Default,Max);
#else
    return std::max<uint32_t>(want,Default);
#endif
}
std::string check(const discovery::Sampler& s){
#ifndef MUTANT_MULEPOOL_BYTES
    // `mov edx,0x100`: the constructor's is the same in both builds; the initialiser's is inlined in the Xbox build (XboxPins below).
    static const codepins::Pin ctorImm{"pool size (constructor)",CtorImm,{0xba,0x00,0x01,0x00,0x00}};
    static const codepins::Pin initImm{"pool size (initialiser)",InitImm,{0xba,0x00,0x01,0x00,0x00},{{"xbox",{}}}};
    if(!codepins::differs(s,ctorImm).empty())return "the pool size at "+std::to_string(CtorImm)+" is not `mov edx,0x100`";
    if(!xbox(s)){if(!codepins::differs(s,initImm).empty())return "the pool size at "+std::to_string(InitImm)+" is not `mov edx,0x100`";}
#ifndef MUTANT_MULEPOOL_XBOX_PINS
    else for(const auto& p:XboxPins)if(auto why=codepins::differs(s,p);!why.empty())return "the inlined pool size: "+why;
#endif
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
    static codepatch::Group group("mulepool");
    std::vector<codepatch::Item> items;items.push_back(codepatch::code("pool size",s.base+CtorImm+1,codepatch::bytesOf(int32_t(n))));
    if(!xbox(s))items.push_back(codepatch::code("pool size",s.base+InitImm+1,codepatch::bytesOf(int32_t(n))));
    else for(const auto& x:XboxInit)items.push_back(codepatch::code("pool size",s.base+x.rva+x.imm,codepatch::bytesOf(int32_t(immFor(x,n)))));
    std::string why;if(!group.apply(items,why))return why;
    wrote=n;return {};
#else
    return "the pool patch needs the game";
#endif
}
}
