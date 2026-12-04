#include "photo_mode.h"
#include <algorithm>
namespace mod::photomode {
bool active(const ui::State& s){
    if(!s.menuKnown||!s.page)return false;
#ifndef MUTANT_PHOTOMODE_PAGE
    if(s.pageId!=ui::PagePhotoMode)return false;
#endif
#ifndef MUTANT_PHOTOMODE_LOADING
    constexpr uint64_t Disallowed=ui::LoadingMask|ui::CutsceneMask|ui::bit(3);   // Loading, Cutscene, PrivateRoom
    if(s.flagsKnown&&(s.flags&Disallowed))return false;
#endif
    return true;
}
bool pausedOnly(const ui::State& s){
#ifndef MUTANT_PAUSE_FLAG
    if(!s.flagsKnown||!(s.flags&ui::PausedMask))return false;
#else
    return false;
#endif
#ifndef MUTANT_PAUSE_CUTSCENE
    constexpr uint64_t Real=ui::LoadingMask|ui::CutsceneMask|ui::bit(3)|ui::bit(9)|ui::bit(13)|ui::bit(31+11);   // + PrivateRoom, KnotSpace, GameOver, PlayerDied
#else
    constexpr uint64_t Real=ui::LoadingMask|ui::bit(3)|ui::bit(9)|ui::bit(13)|ui::bit(31+11);
#endif
    return !(s.flags&Real);
}
void Guard::step(bool photoActive,uint64_t nowMs,const std::vector<uint64_t>& existingBodies){
    if(photoActive){
        if(!paused_){paused_=true;enteredAt_=nowMs;graceUntil_=0;++pauses_;}
        for(auto k:existingBodies)frozen_.insert(k);
        return;
    }
    if(paused_){
        paused_=false;
        graceUntil_=nowMs+ResumeGraceMs;
        return;
    }
#ifndef MUTANT_PHOTOMODE_GRACE_EXPIRE
    if(graceUntil_!=0&&nowMs>=graceUntil_){graceUntil_=0;frozen_.clear();}
#endif
}
others::Local Guard::filterLocal(const others::Local& in){
    if(in.available&&!in.gated){lastLocal_=in;return in;}
#ifndef MUTANT_PHOTOMODE_LOCAL_HOLD
    if(paused_&&lastLocal_){
        others::Local held=*lastLocal_;
        held.sampledAt=in.sampledAt;held.jumped=false;
        return held;
    }
#endif
    return in;
}
void Guard::protectUndress(std::vector<uint64_t>& gone,uint64_t nowMs) const {
#ifndef MUTANT_PHOTOMODE_UNDRESS
    if(!paused_&&!inGrace(nowMs))return;
    gone.erase(std::remove_if(gone.begin(),gone.end(),[this](uint64_t k){return frozen_.count(k)!=0;}),gone.end());
#else
    (void)gone;(void)nowMs;
#endif
}
void Guard::apply(const std::vector<others::Shown>& shown,uint64_t nowMs,others::Plan& plan){
    (void)shown;
    if(paused_){
#ifndef MUTANT_PHOTOMODE_FREEZE
        std::set<uint64_t> listed;
        for(auto& w:plan.wants){
            w.freeze=true;listed.insert(w.key);
#ifndef MUTANT_PHOTOMODE_KEEP_PAUSED
            if(!w.goal&&frozen_.count(w.key))++keptPause_;
#endif
        }
#ifndef MUTANT_PHOTOMODE_KEEP_PAUSED
        for(auto k:frozen_)if(!listed.count(k)){others::Want w;w.key=k;w.freeze=true;plan.wants.push_back(w);++keptPause_;}
#endif
#endif
        return;
    }
    if(!inGrace(nowMs))return;
    std::set<uint64_t> listed;
    for(auto& w:plan.wants){
        listed.insert(w.key);
        if(w.goal){
#ifndef MUTANT_PHOTOMODE_GRACE_FLAG
            w.grace=true;
#endif
        }else if(frozen_.count(w.key)){
#ifndef MUTANT_PHOTOMODE_GRACE_KEEP
            w.freeze=true;++keptGrace_;
#endif
        }
    }
#ifndef MUTANT_PHOTOMODE_GRACE_KEEP
    for(auto k:frozen_)if(!listed.count(k)){others::Want w;w.key=k;w.freeze=true;plan.wants.push_back(w);++keptGrace_;}
#endif
}
}
