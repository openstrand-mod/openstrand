#pragma once
// A followed MULE copy kept out of the local Sam's body (docs/reference/features/enemies.md "Keeping a copy off your own body"), and the
// measurement that says whether it is needed. Game-free. The rule is Stranded Together's erules::Separate / SeparateApplies (issue #30:
// a copy has no physics capsule and the push of the player's body on it is dropped, so a melee step goes into its body). Here it moves
// the place a copy is about to be put at, never the actor; the measurement runs always, the separation only with enemy_separate.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
namespace mod::enemysep {
inline constexpr double MinM=0.6,MaxDzM=1.2;   // the copy is put at least this far (horizontal) from the Sam, when within MaxDzM of its height
using At=std::array<double,3>;
// Moves `target` away from the Sam along the line between them to MinM (straight ahead of the Sam's facing when they coincide); its height is
// kept. Returns how far it moved it (0: untouched: clear already, on another level, or a non-finite place).
inline double separate(const At& sam,double samYaw,At& target,double minM=MinM,double maxDz=MaxDzM){
    for(int i=0;i<3;++i)if(!std::isfinite(sam[size_t(i)])||!std::isfinite(target[size_t(i)]))return 0;
    const double dx=target[0]-sam[0],dy=target[1]-sam[1],dz=target[2]-sam[2];
#ifndef MUTANT_SEP_LEVEL
    if(std::fabs(dz)>maxDz)return 0;
#endif
    if(!(minM>0))return 0;
    const double d=std::sqrt(dx*dx+dy*dy);
#ifndef MUTANT_SEP_CLEAR
    if(d>=minM)return 0;
#endif
    double ux=std::cos(samYaw),uy=std::sin(samYaw);
#ifndef MUTANT_SEP_COINCIDE
    if(d>1e-3){ux=dx/d;uy=dy/d;}
#else
    if(d>1e-3){ux=1;uy=0;}
#endif
    target[0]=sam[0]+ux*minM;target[1]=sam[1]+uy*minM;
    return minM-d;
}
// Only a standing, conscious copy: never one that is down, asleep, hidden, dead or held by a game sequence (a tie-up, a carry, a grab: it must
// play in contact), and never without a Sam and a place. `state`, `flags88` and `sequence` are the actor's life state, flags word and sequence word.
inline constexpr uint32_t SeqRequiredBit=1u<<13;
inline bool applies(bool haveSam,bool havePlace,uint32_t state,uint32_t flags88,uint32_t sequence){
    if(!haveSam||!havePlace)return false;
#ifndef MUTANT_SEP_DOWN
    if(state==3||state==4||state==5)return false;
#endif
#ifndef MUTANT_SEP_ASLEEP
    if(flags88&3u)return false;
#endif
#ifndef MUTANT_SEP_HELD
    if(sequence&SeqRequiredBit)return false;
#endif
    return true;
}
// The measurement: the closest horizontal distance between a followed copy and the local Sam, on the Sam's level (within MaxDzM in height) and at
// any height, over the game. A look at a copy on another level is still counted (and said), so a line exists as soon as a followed copy is seen.
class Closest {
public:
    // One look at one copy. `key` names it for the line.
    void look(uint64_t key,const At& sam,const At& copy,uint64_t now){
        if(!std::isfinite(sam[0])||!std::isfinite(sam[1])||!std::isfinite(sam[2])||!std::isfinite(copy[0])||!std::isfinite(copy[1])||!std::isfinite(copy[2]))return;
        ++looks_;
        const double d=std::hypot(copy[0]-sam[0],copy[1]-sam[1]);
        if(d<anyM_){anyM_=d;anyKey_=key;anyDz_=copy[2]-sam[2];if(!any_||anyM_<saidAny_-0.05)due_=true;}
        any_=true;
        (void)now;
        if(std::fabs(copy[2]-sam[2])>MaxDzM)return;
        ++level_;
        if(d<MinM)++inside_;
        if(d<minM_){minM_=d;minKey_=key;if(minM_<said_-0.05)due_=true;}
    }
    void pushed(double moved){++pushes_;maxPush_=std::max(maxPush_,moved);}
    // The line for the log: at the first look, when a closest distance has improved by 5 cm or more, and at most every `every` ms while looks go on (the
    // first line after a pause also says how many looks); "" otherwise. `force` always says it.
    std::string line(uint64_t now,uint64_t every=30000,bool force=false){
        if(looks_==0)return {};
        if(!force&&!due_&&!(now>=nextAt_&&looks_!=lineLooks_))return {};
        due_=false;said_=minM_;saidAny_=anyM_;nextAt_=now+every;lineLooks_=looks_;
        char level[96];
        if(level_)std::snprintf(level,sizeof level,"%.2f m (copy %llu) on the Sam's level",minM_,static_cast<unsigned long long>(minKey_));
        else std::snprintf(level,sizeof level,"none on the Sam's level");
        char b[320];
        std::snprintf(b,sizeof b,"ENEMYSEP closest %s; nearest at any height %.2f m (copy %llu, %+.1f m up); %llu looks, %llu on the level, %llu inside %.1f m; separation pushed %llu times, largest %.2f m\n",
            level,anyM_,static_cast<unsigned long long>(anyKey_),anyDz_,static_cast<unsigned long long>(looks_),static_cast<unsigned long long>(level_),
            static_cast<unsigned long long>(inside_),MinM,static_cast<unsigned long long>(pushes_),maxPush_);
        return b;}
    double closestM() const {return level_?minM_:-1;}
    double nearestAnyM() const {return any_?anyM_:-1;}
    uint64_t looks() const {return looks_;}
    uint64_t level() const {return level_;}
    uint64_t inside() const {return inside_;}
    uint64_t pushes() const {return pushes_;}
    double largestPush() const {return maxPush_;}
private:
    double minM_=1e18,said_=1e18,anyM_=1e18,saidAny_=1e18,anyDz_=0,maxPush_=0;
    uint64_t minKey_=0,anyKey_=0,looks_=0,level_=0,inside_=0,pushes_=0,nextAt_=0,lineLooks_=0;bool due_=false,any_=false;
};
}
