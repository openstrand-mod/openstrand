#include "charplan.h"
#include <cmath>
namespace mod::charplan {
namespace {
double dist(const std::array<double,3>& a,const std::array<double,3>& b){
    return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
}
std::vector<charbody::Want> Planner::plan(const Frame& f,const std::vector<Player>& players){
    wanted_=chosen_=0;
    // A new world: every identity is forgotten (the bodies' own side is charbody.h's, which makes no native call).
    if(!started_||f.world!=world_){stable_.clear();lastAt_.clear();given_.clear();budget_.reset();world_=f.world;started_=true;}
#ifndef MUTANT_CHARACTERS_MENU_TAKES_BODIES
    if(f.hushed&&!f.event&&f.showCharacters){
        for(auto& w:given_){w.shown=false;w.waits=true;}
        for(const auto& w:given_)wanted_+=w.id!=characters::SamId;
        chosen_=wanted_;return given_;}
#endif
    std::set<uint64_t> kept;
    for(const Player& p:players){kept.insert(p.id);if(p.goal)lastAt_[p.id]=*p.goal;}
    for(auto it=stable_.begin();it!=stable_.end();)if(kept.count(it->first))++it;else it=stable_.erase(it);
    for(auto it=lastAt_.begin();it!=lastAt_.end();)if(kept.count(it->first))++it;else it=lastAt_.erase(it);
    // A cutscene or event: every body goes (the list is empty, so charbody.h removes them with the teardown it needs) and
    // the hold of the budget is over; the remake waits for the quiet time after the event.
#ifndef MUTANT_CHARACTERS_CUTSCENE_KEEPS_BODY
    if(f.event){budget_.reset();given_.clear();return {};}
#endif
#ifndef MUTANT_CHARACTERS_SHOW_OFF_IGNORED
    const bool show=f.showCharacters;
#else
    const bool show=true;
#endif
#ifndef MUTANT_CHARACTERS_RULE_ON_RECEIVER_IGNORED
    const characters::Rule& rule=f.rule;
#else
    const characters::Rule rule;   // the mutant: every offered character is allowed whatever the server says
#endif
    std::map<uint64_t,uint8_t> shownId;std::map<uint64_t,double> away;
    std::vector<characterrules::Candidate> candidates;
    for(const Player& p:players){
        uint8_t id=characters::SamId;
        if(!show){stable_.erase(p.id);}   // off: nobody is drawn as a character, and nothing waits on a debounce
        else if(p.forced)id=p.forced;
        else{
            const auto w=characterrules::wantedFor(p.chose.has_value(),p.chose?*p.chose:characters::SamId,rule,show);
            auto& st=stable_.try_emplace(p.id,settings_.stableMs).first->second;
            st.push(w.id,f.now);id=st.shown();
        }
        if(id==characters::SamId)continue;
        // A hidden player takes no new place in the budget (and no body is begun for one), but a body they have is kept.
        if(!p.goal&&!budget_.has(p.id))continue;
        ++wanted_;
        characterrules::Candidate c;c.player=p.id;c.id=id;
        auto at=lastAt_.find(p.id);
        c.distance=f.here&&at!=lastAt_.end()?dist(*f.here,at->second.position):0;
        candidates.push_back(c);shownId[p.id]=id;away[p.id]=c.distance;
    }
    characterrules::Settings s=settings_;
#ifdef MUTANT_CHARACTERS_BUDGET_OFF
    s.bodies=0;s.metres=0;
#endif
#ifdef MUTANT_CHARACTERS_KINDS_OFF
    s.kinds=0;
#endif
    std::set<uint64_t> take;
    for(uint64_t p:budget_.select(candidates,s,f.now))take.insert(p);
    chosen_=take.size();
    std::vector<charbody::Want> out;out.reserve(players.size());
    for(const Player& p:players){
        auto at=lastAt_.find(p.id);
        if(at==lastAt_.end())continue;   // never seen: nothing to place yet
        charbody::Want w;w.player=p.id;w.shown=p.goal.has_value();w.at=at->second;
        if(take.count(p.id))w.id=shownId[p.id];
#ifndef MUTANT_CHARPLAN_LIMIT_UNSAID
        else if(auto a=away.find(p.id);a!=away.end()){   // a pick the budget left as Sam: say which limit (charbody's log)
            if(s.metres>0&&a->second>s.metres){w.limit=charbody::Want::Limit::Distance;w.metres=a->second;w.edge=s.metres;}
            else w.limit=charbody::Want::Limit::Budget;
        }
#endif
        out.push_back(w);
    }
    given_=out;
    return out;
}
}
