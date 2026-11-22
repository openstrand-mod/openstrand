#pragma once
// Relay job membership, independent of positions and sockets. Wire kinds 113..115 are in core/broadcast.h.
#include <cstdint>
#include <cstddef>
#include <deque>
namespace world::job_signals {
constexpr uint8_t Join=113,Event=114,Leave=115;
constexpr uint64_t EveryMs=250,WindowMs=60000,MemberMs=12*3600*1000;
constexpr size_t PerMinute=120;
inline bool kind(uint8_t k){return k>=Join&&k<=Leave;}
struct Membership {
    uint32_t digest=0,team=0;uint64_t at=0;std::deque<uint64_t> said;
    bool take(uint8_t k,uint32_t d,uint64_t target,uint64_t now){
        while(!said.empty()&&said.front()+WindowMs<=now)said.pop_front();
#ifndef MUTANT_JOB_SIGNAL_RATE
        if((!said.empty()&&now<said.back()+EveryMs)||said.size()>=PerMinute)return false;
#endif
        said.push_back(now);digest=d;team=uint32_t(target&0xffffff);at=now;
#ifndef MUTANT_JOB_SIGNAL_LEAVE
        if(k==Leave)team=0;
#else
        (void)k;
#endif
        return true;
    }
};
inline bool receives(uint8_t k,uint32_t digest,uint32_t team,const Membership& recipient,bool near,bool shown,bool sameBuild,bool local,uint64_t now){
#ifndef MUTANT_JOB_SIGNAL_BUILD
    if(!sameBuild||!local)return false;
#else
    (void)sameBuild;(void)local;
#endif
    bool visible=near&&shown;
#ifdef MUTANT_JOB_SIGNAL_HIDDEN
    visible=near;
#endif
    bool convoy=k!=Join&&team&&recipient.team==team&&recipient.digest==digest&&now>=recipient.at&&now-recipient.at<=MemberMs;
#ifdef MUTANT_JOB_SIGNAL_TEAM
    convoy=k!=Join&&team&&recipient.team==team;
#endif
    return visible||convoy;
}
}
