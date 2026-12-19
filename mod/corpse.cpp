#include "codepins.h"
#include "corpse.h"
#include <cstring>
#include <set>
#include <stdexcept>
namespace mod::corpse {
const codepins::Table& hidePin(){
    static const codepins::Table t={{"MULE actor hide",RvaHide,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x40},
#ifndef MUTANT_CORPSE_PIN_STEAM_BYTES
        {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x40}}}
#endif
        }};
    return t;
}
const char* text(State s){
    switch(s){
        case State::None:return "alive";
        case State::Lying:return "lying";
        case State::Carried:return "carried";
        case State::Hidden:return "hidden";
        case State::Unloaded:return "unloaded";
        case State::Gone:return "gone";
    }
    return "?";
}
const char* text(Act a){
    switch(a){
        case Act::None:return "none";
        case Act::PutDown:return "put down";
        case Act::Hide:return "hide";
        case Act::Show:return "show";
    }
    return "?";
}
std::optional<State> fromValue(uint8_t v){
    switch(v){
        case ValueLying:return State::Lying;
#ifndef MUTANT_CORPSE_VALUES
        case ValueCarried:return State::Carried;
        case ValueGone:return State::Gone;
#else
        case ValueCarried:return State::Gone;
        case ValueGone:return State::Carried;
#endif
        default:return std::nullopt;
    }
}
std::optional<uint8_t> toValue(State s){
    switch(s){
        case State::Lying:return ValueLying;
        case State::Carried:return ValueCarried;
        case State::Gone:return ValueGone;
        default:return std::nullopt;
    }
}
State stateOf(const Look& l){
    if(!l.dead)return State::None;
    if(l.carried)return State::Carried;
#ifndef MUTANT_CORPSE_UNLOADED
    if(!l.realized)return State::Unloaded;
#endif
    if(l.hidden)return State::Hidden;
    return State::Lying;
}
std::vector<Fate> Watch::observe(const std::vector<Look>& looks,const std::function<bool(uint64_t)>& held){
    std::vector<Fate> out;std::set<uint64_t> present;
    for(const auto& l:looks){
        const State now=l.removed?State::None:stateOf(l);
        if(l.removed){continue;}                                   // counted absent below
        present.insert(l.key);
        auto it=seen_.find(l.key);State prev=it==seen_.end()?State::None:it->second.last;
        if(it!=seen_.end())it->second.absent=0;
        if(now==State::None){if(it!=seen_.end())seen_.erase(it);continue;}   // alive again, or never dead: nothing to follow
        if(it==seen_.end())it=seen_.emplace(l.key,Row{}).first;
        it->second.last=now;
        if(!primed_)continue;
#ifndef MUTANT_CORPSE_ECHO
        if(held&&held(l.key)&&now!=State::Carried)continue;      // another game's news: not ours to say again
#endif
        if(now==State::Carried&&prev!=State::Carried&&prev!=State::None)out.push_back({l.key,ValueCarried});
        else if(now==State::Lying&&prev==State::Carried)out.push_back({l.key,ValueLying});
    }
    for(auto it=seen_.begin();it!=seen_.end();){
        if(present.count(it->first)){++it;continue;}
        ++it->second.absent;
#ifndef MUTANT_CORPSE_GONE_HASTY
        const bool gone=it->second.absent>=GoneLooks;
#else
        const bool gone=it->second.absent>=1;
#endif
        if(!gone){++it;continue;}
#ifndef MUTANT_CORPSE_ECHO
        const bool skip=primed_&&held&&held(it->first);
#else
        const bool skip=false;
#endif
        if(primed_&&!skip&&it->second.last!=State::Gone)out.push_back({it->first,ValueGone});
        it=seen_.erase(it);
    }
    primed_=true;
    return out;
}
bool Table::merge(uint64_t key,State s,uint64_t stamp){
    auto it=m_.find(key);
    if(it==m_.end()){m_[key]={s,stamp};return true;}
#ifndef MUTANT_CORPSE_STALE
    if(stamp<it->second.stamp)return false;
#endif
#ifndef MUTANT_CORPSE_GONE_FINAL
    if(it->second.state==State::Gone&&s!=State::Gone)return false;
#endif
    const bool changed=it->second.state!=s;
    it->second={s,stamp};
    return changed;
}
State Table::get(uint64_t key) const {auto it=m_.find(key);return it==m_.end()?State::None:it->second.state;}
bool Table::held(uint64_t key) const {const State s=get(key);return s==State::Carried||s==State::Gone;}
Act act(State remote,const Local& l){
    if(remote==State::None||!l.present)return Act::None;
    // A copy that still stands: carried and gone mean it died there, so it is put down here. Lying is the down event itself, which the down rules
    // (enemies.h Sync, and the authority's condition for a MULE some game runs) already apply: never a second time from here.
    if(!l.dead){
#ifndef MUTANT_CORPSE_LYING_DOWN
        return (remote==State::Carried||remote==State::Gone)?Act::PutDown:Act::None;
#else
        return (remote==State::Lying||remote==State::Carried||remote==State::Gone)?Act::PutDown:Act::None;
#endif
    }
    if(remote==State::Lying)return l.hiddenByUs&&l.hidden?Act::Show:Act::None;
    if(remote==State::Carried||remote==State::Gone){
#ifndef MUTANT_CORPSE_CARRIED_HERE
        if(l.carriedHere)return Act::None;                    // never taken from his hands
#endif
        return l.hidden?Act::None:Act::Hide;
    }
    return Act::None;
}
bool contested(State remote,bool carriedHere){return remote==State::Carried&&carriedHere;}
std::function<void(uint64_t,bool)> nativeHide(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native corpse hide requires Windows");
#else
    if(!mod::codepins::compare(s,hidePin()[0]).empty())throw std::runtime_error("MULE actor hide function differs");
    auto* sp=&s;
    return [sp](uint64_t actor,bool hidden){
        uint64_t vt=0,fn=0;
        if(!actor||!sp->read(actor,&vt,8)||!vt||!sp->read(vt+SlotHide,&fn,8)||fn!=sp->base+RvaHide)return;   // another class's slot: never called
        reinterpret_cast<void(*)(void*,bool)>(fn)(reinterpret_cast<void*>(actor),hidden);};
#endif
}
}
