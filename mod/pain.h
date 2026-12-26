#pragma once
// Shared pain (jobs: what everyone can do, `powers.pain`): what one of a run loses of his blood the others lose too, or a part of it; it never kills them. Every game looks at its own Sam only and says what he lost
// (jobs.h EventKind::Pain); what others' pain took from him is not said again. Pure.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
namespace mod::pain {
constexpr double Keeps=.12;                                  // so much of all his blood it always leaves him
constexpr double Worth=.01;constexpr uint64_t EveryMs=600,OwedMs=1500;   // from so much on it is said, no more often than this; what was taken from him shows in his blood within so long
inline uint16_t word(double part){return uint16_t(std::clamp(std::lround(part*1000),1l,1000l));}
inline double partOf(uint16_t word){return std::min<unsigned>(word,1000)/1000.;}
// What is left to him of `share` (of all his blood) when somebody lost `part` of theirs.
inline double left(double share,double part,unsigned percent){return std::min(share,std::max(Keeps,share-part*percent/100));}
class Pain {
public:
    // How much of his blood he has, 0 to 1; nullopt: not to be read, or not in the world. What it gives is to be said.
    std::optional<uint16_t> step(uint64_t now,std::optional<double> share){
        if(!share){last_.reset();owed_=0;return std::nullopt;}
        if(now>owedAt_+OwedMs)owed_=0;
        if(last_&&*share<*last_){double lost=*last_-*share;
#ifndef MUTANT_PAIN_ECHO
            const double paid=std::min(lost,owed_);owed_-=paid;lost-=paid;
#endif
            sum_+=lost;}
        last_=share;if(sum_<Worth||now<at_+EveryMs)return std::nullopt;
        const auto w=word(sum_);sum_=0;at_=now;return w;}
    void took(double part,uint64_t now){owed_+=part;owedAt_=now;}
private:
    std::optional<double> last_;double sum_=0,owed_=0;uint64_t at_=0,owedAt_=0;
};
}
