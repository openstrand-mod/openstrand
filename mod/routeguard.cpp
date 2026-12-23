#include "routeguard.h"
#include "wrapguard.h"
#include <algorithm>
#include <atomic>
namespace mod::routeguard {
namespace { std::atomic<uint64_t> mends{0},left{0},cut{0},odd{0}; }
Mended mend(Range* range,int32_t ranges,int32_t points){
    Mended out;
    for(int32_t i=0;i<ranges;++i){
        const Range was=range[i];Range now=was;
#ifndef MUTANT_ROUTEGUARD_UNCUT
        now.begin=std::clamp(was.begin,0,points);now.end=std::clamp(was.end,0,points);
#endif
        const bool moved=now.begin!=was.begin||now.end!=was.end,empty=now.begin>=now.end;
        if(moved)++out.cut;
        if(empty&&now.closed){
#ifndef MUTANT_ROUTEGUARD_KEEPS
            ++out.left;out.changed=true;continue;
#endif
        }
#ifndef MUTANT_ROUTEGUARD_OPEN
        if(empty&&!now.closed)now.begin=now.end=points;
#endif
        out.changed=out.changed||now.begin!=was.begin||now.end!=was.end;
        range[out.kept++]=now;
    }
    return out;
}
bool mend(Lists& l){
    if(!l.ranges)return false;
#ifndef MUTANT_ROUTEGUARD_ODD
    if(l.ranges<0||l.ranges>MaxRanges||l.ranges>l.rangeRoom||!l.range||l.points<0||l.points>MaxPoints){odd.fetch_add(1,std::memory_order_relaxed);return false;}
#endif
    const auto m=mend(l.range,l.ranges,l.points);if(!m.changed)return false;
    l.ranges=m.kept;
    left.fetch_add(m.left,std::memory_order_relaxed);cut.fetch_add(m.cut,std::memory_order_relaxed);mends.fetch_add(1,std::memory_order_release);
    return true;
}
Counts counts(){return {mends.load(std::memory_order_acquire),left.load(std::memory_order_relaxed),cut.load(std::memory_order_relaxed),odd.load(std::memory_order_relaxed)};}
// push rbx, rbp, rsi, r12, r14; sub rsp,0x40; mov r9,[rcx+8]. The Xbox app's compile has the function elsewhere and unread: no guard there.
const detour::Spec Site{"order routes numbered again",RenumberRva,codepatch::Jump::Ind14,{0x40,0x53,0x55,0x56,0x41,0x54,0x41,0x56,0x48,0x83,0xec,0x40,0x4c,0x8b,0x49,0x08}};
#ifdef _WIN32
namespace {
uint64_t entry=0;codepatch::Group group("routeguard");
void hook(Lists* l){const wrapguard::Scope inside;if(l)mend(*l);reinterpret_cast<void(*)(Lists*)>(entry)(l);}
}
bool install(discovery::Sampler& s,std::string& why){
    if(entry)return true;
    if(s.base.map()&&image::unmapped(s.base+Site.rva)){why="this game build keeps them elsewhere";return false;}
    if(!detour::install(group,codepatch::process(),codepatch::arena(),s.base,Site,reinterpret_cast<uint64_t>(&hook),entry,why)){entry=0;return false;}
    return true;
}
#else
bool install(discovery::Sampler&,std::string& why){why="needs the game";return false;}
#endif
}
