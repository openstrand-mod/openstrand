#pragma once
// Story case parties occupy a separate range from grouporders' random 52-bit parties. No story lifecycle request
// belongs to this protocol: only unit hand-ins, renewable case holds and per-player readiness, scoped to the same static mission id.
#include <cstdint>
namespace world::storycases {
constexpr int64_t PartyBase=int64_t(1)<<52;
constexpr uint64_t UnitMask=0x003f000000000000ull;
constexpr int64_t HoldSeconds=120;
inline int64_t party(uint64_t mission){return PartyBase+int64_t(mission);}
inline bool reserved(int64_t p){return p>PartyBase;}
inline uint64_t mission(uint64_t key){return key&~UnitMask;}
inline bool valid(int64_t p,int64_t key){return key>0&&mission(uint64_t(key))>0&&mission(uint64_t(key))<=0xffffffffull&&p==party(mission(uint64_t(key)));}
}
