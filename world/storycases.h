#pragma once
// Story order announcements: per-player readiness at the destination (caseready) and the early-finish question and vote. Parties
// above 2^52 are reserved and never a party of an order or a unit; cargo itself goes through the case ledger (cases.h).
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
namespace world::storycases {
constexpr int64_t PartyBase=int64_t(1)<<52;
constexpr uint64_t UnitMask=0x003f000000000000ull;
constexpr int64_t HoldSeconds=120;   // how long a readiness announcement is fresh
// Finishing a story order early (mod/earlyfinish.h): kinds finishask (one per mission and player: value a nonce, 0 takes it back;
// data the missing unit numbers) and finishvote (value that nonce, data the asking player's party, and a second number 1 when the
// answer is no: a decline; 0 takes the vote back). A finishask with value 0 is also the asker's withdrawal.
constexpr int64_t AskSeconds=60,NonceMax=(int64_t(1)<<53)-1;constexpr size_t AskUnitsMax=64;
inline bool reserved(int64_t p){return p>PartyBase;}
inline uint64_t mission(uint64_t key){return key&~UnitMask;}
inline bool finishKind(const std::string& kind){return kind=="finishask"||kind=="finishvote";}
inline bool finishValid(const std::string& kind,int64_t key,int64_t value,const std::vector<double>& place,const std::vector<double>& data){
    if(key<1||uint64_t(key)>0xffffffffull||value<0||value>NonceMax||!place.empty())return false;
    if(!value)return data.empty();
    auto whole=[](double x,double least,double most){return std::isfinite(x)&&x>=least&&x<=most&&std::floor(x)==x;};
    if(kind=="finishvote"){
#ifdef MUTANT_STORYCASES_DECLINE
        return data.size()==1&&whole(data[0],1,double(NonceMax));
#endif
        return (data.size()==1||(data.size()==2&&data[1]==1))&&whole(data[0],1,double(NonceMax));}
    if(kind!="finishask"||data.empty()||data.size()>AskUnitsMax)return false;
    uint64_t seen=0;
    for(double x:data){if(!whole(x,0,63)||(seen>>unsigned(x)&1))return false;seen|=uint64_t(1)<<unsigned(x);}
    return true;
}
}
