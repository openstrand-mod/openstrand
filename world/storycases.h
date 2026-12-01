#pragma once
// Story case parties occupy a separate range from grouporders' random 52-bit parties. No story lifecycle request
// belongs to this protocol: only unit hand-ins, renewable case holds and per-player readiness, scoped to the same static mission id.
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
namespace world::storycases {
constexpr int64_t PartyBase=int64_t(1)<<52;
constexpr uint64_t UnitMask=0x003f000000000000ull;
constexpr int64_t HoldSeconds=120;
// Finishing a story order early (mod/earlyfinish.h): kinds finishask (one per mission and player: value a nonce, 0 takes it back;
// data the missing unit numbers) and finishvote (value that nonce, data the asking player's party; 0 takes it back).
constexpr int64_t AskSeconds=60,NonceMax=(int64_t(1)<<53)-1;constexpr size_t AskUnitsMax=64;
inline int64_t party(uint64_t mission){return PartyBase+int64_t(mission);}
inline bool reserved(int64_t p){return p>PartyBase;}
inline uint64_t mission(uint64_t key){return key&~UnitMask;}
inline bool finishKind(const std::string& kind){return kind=="finishask"||kind=="finishvote";}
inline bool finishValid(const std::string& kind,int64_t key,int64_t value,const std::vector<double>& place,const std::vector<double>& data){
    if(key<1||uint64_t(key)>0xffffffffull||value<0||value>NonceMax||!place.empty())return false;
    if(!value)return data.empty();
    auto whole=[](double x,double least,double most){return std::isfinite(x)&&x>=least&&x<=most&&std::floor(x)==x;};
    if(kind=="finishvote")return data.size()==1&&whole(data[0],1,double(NonceMax));
    if(kind!="finishask"||data.empty()||data.size()>AskUnitsMax)return false;
    uint64_t seen=0;
    for(double x:data){if(!whole(x,0,63)||(seen>>unsigned(x)&1))return false;seen|=uint64_t(1)<<unsigned(x);}
    return true;
}
inline bool valid(int64_t p,int64_t key){return key>0&&mission(uint64_t(key))>0&&mission(uint64_t(key))<=0xffffffffull&&p==party(mission(uint64_t(key)));}
}
