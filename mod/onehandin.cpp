#include "onehandin.h"
#include <algorithm>
#include <sstream>
namespace mod::onehandin {
// Main orders by record id. Each is taken and handed in at a terminal, and what follows it opens by the order being
// finished or by a fact the group shares (world/storyfacts.h).
const std::vector<uint64_t>& quietOrders(){
    static const std::vector<uint64_t> v={142,144,146};
    return v;
}
bool quiet(uint64_t mission){
#ifndef MUTANT_ONEHANDIN_UNKNOWN_QUIET
    const auto& v=quietOrders();return std::find(v.begin(),v.end(),mission)!=v.end();
#else
    return mission!=0;
#endif
}
FinishPlan planFinish(const std::vector<UnitRow>& rows,const std::vector<UnitCargo>& here,const std::vector<UnitCargo>& shared){
    FinishPlan p;
    if(rows.empty()){p.why="the order has no cargo rows";return p;}
    const auto of=[](const std::vector<UnitCargo>& v,uint8_t unit)->const UnitCargo*{for(auto& x:v)if(x.unit==unit)return &x;return nullptr;};
    bool all=true;
    for(auto& r:rows)
#ifndef MUTANT_ONEHANDIN_CHAIN_IN_PART
        if(r.delivered||!of(here,r.unit))all=false;
#else
        if(!r.delivered&&here.empty())all=false;
#endif
    if(all){p.way=FinishPlan::Chain;return p;}
    for(auto& r:rows){
        if(r.delivered)continue;
        Fill f;f.unit=r.unit;
        const auto* group=of(shared,r.unit);const auto* own=of(here,r.unit);
        // The case the group handed in counts, not a copy of it here.
        const auto* from=group&&group->delivered?group:own;
        if(!from&&!group){p.why="case "+std::to_string(r.unit)+" is neither here nor known to the group";p.fill.clear();return p;}
#ifndef MUTANT_ONEHANDIN_CONDITION_LOST
        if(from)for(int k=0;k<2;++k)f.life[k]=from->life[k];
#endif
        p.fill.push_back(f);}
    p.way=FinishPlan::Rows;
    return p;
}
void Core::hear(const std::vector<groupevents::Event>& events){
    for(const auto& e:events){
        if(e.kind!=EventKind||e.key<1)continue;
#ifndef MUTANT_ONEHANDIN_NOT_TAKEN_BACK
        if(!e.value){heard_.erase(uint64_t(e.key));own_.erase(uint64_t(e.key));told_.erase(uint64_t(e.key));tries_.erase(uint64_t(e.key));continue;}   // open again for the one who handed it in
#endif
        if(e.own){
            own_.insert(uint64_t(e.key));heard_.erase(uint64_t(e.key));
#ifndef MUTANT_ONEHANDIN_LEFT_BARE
            if(e.data.empty())bare_.insert(uint64_t(e.key));else bare_.erase(uint64_t(e.key));
#endif
            continue;}
        Said s;s.by=e.name;
        if(e.data.size()==3&&e.data[0]>=0&&e.data[0]<=1e6&&e.data[1]>=facilitynet::NotConnected&&e.data[1]<=facilitynet::Uca){
            s.facility=int32_t(e.data[0]);s.state=uint8_t(e.data[1]);
            if(e.data[2]>=0&&e.data[2]<=facilitynet::LevelMax)s.limit=uint8_t(e.data[2]);}
        auto& at=heard_[uint64_t(e.key)];
        // Several players may have handed it in: the furthest state counts, the first name stays.
        if(at.by.empty())at.by=s.by;
        if(s.facility>=0&&at.facility!=s.facility){at.facility=s.facility;at.state=s.state;at.limit=s.limit;}
        else if(s.facility>=0){at.state=std::max(at.state,s.state);at.limit=std::max(at.limit,s.limit);}
    }
}
void Core::reset(){running_.clear();toSay_.clear();bare_.clear();mine_.clear();tries_.clear();raisedAt_.clear();levelledAt_.clear();limitedAt_.clear();waiting_.clear();busy_.reset();base_=false;wasCalm_=false;}
void Core::finished(uint64_t mission,bool ok,uint64_t now){
    if(!busy_||*busy_!=mission)return;
    busy_.reset();
    if(!ok){auto& t=tries_[mission];++t.n;t.next=now+RetryMs;}
}
Step Core::step(const View& v){
    Step out;
    if(!v.known)return out;
    if(v.calm&&!wasCalm_)calmSince_=v.now;
    wasCalm_=v.calm;
    const uint64_t calmFor=v.calm?v.now-calmSince_:0;
    auto name=[&](uint64_t m){auto o=v.orders.find(m);return o==v.orders.end()?std::string():o->second.name;};
    // ---- what this game handed in itself
    std::set<uint64_t> running;
    for(const auto& [m,o]:v.orders)if(o.running)running.insert(m);
#ifndef MUTANT_ONEHANDIN_NO_BASELINE
    if(base_)
#endif
        for(const auto& [m,o]:v.orders)
            if(o.completed&&(running_.count(m)
#ifdef MUTANT_ONEHANDIN_NO_BASELINE
                ||!base_
#endif
                )){
#ifndef MUTANT_ONEHANDIN_ECHO
                if(mine_.count(m))continue;   // finished here because a friend handed it in: they said it
#endif
                toSay_[m].since=v.now;}
    running_=std::move(running);base_=true;
    if(!v.on||!v.connected){waiting_.clear();return out;}
    // The order, soon: the friends need not wait until this player leaves the terminal.
#ifndef MUTANT_ONEHANDIN_WAITS_FOR_LEAVE
    if(calmFor<SayAfterMs)for(auto& [m,s]:toSay_)if(!s.early&&v.now-s.since>=EarlyMs){
        s.early=true;groupevents::Event e;e.kind=EventKind;e.key=int64_t(m);e.value=1;out.say.push_back(e);
        out.log.push_back("ONEHANDIN said: order "+std::to_string(m)+" handed in here, its place follows");}
#endif
    // Its place's new state, once the scenes are over.
#ifndef MUTANT_ONEHANDIN_SAY_AT_ONCE
    if(calmFor>=SayAfterMs)
#endif
        for(uint64_t m:std::set<uint64_t>(bare_)){
            const auto o=v.orders.find(m);
            if(o==v.orders.end()||!o->second.completed||o->second.facility<0){if(o!=v.orders.end()&&!o->second.completed)bare_.erase(m);continue;}
            toSay_.emplace(m,Say{v.now,true});bare_.erase(m);}
#ifndef MUTANT_ONEHANDIN_SAY_AT_ONCE
    if(calmFor>=SayAfterMs)
#endif
        for(auto it=toSay_.begin();it!=toSay_.end();){
            groupevents::Event e;e.kind=EventKind;e.key=int64_t(it->first);e.value=1;
            const auto o=v.orders.find(it->first);const int32_t f=o==v.orders.end()?-1:o->second.facility;
#ifndef MUTANT_ONEHANDIN_LIMIT_UNSAID
            if(o!=v.orders.end()&&o->second.limit<0){++it;continue;}   // asked for the next picture
#endif
            const auto state=v.facilities.find(f);
            if(state!=v.facilities.end()&&state->second.state>=facilitynet::NotConnected)e.data={double(f),double(state->second.state),double(o==v.orders.end()||o->second.limit>facilitynet::LevelMax?0:std::max(o->second.limit,0))};
            if(!it->second.early||!e.data.empty()){
                out.say.push_back(e);out.log.push_back("ONEHANDIN said: order "+std::to_string(it->first)+" handed in here"+(e.data.empty()?"":", with its place"));}
            it=toSay_.erase(it);}
    // Handed in by this player once, and open again: they went back to an older save. Taken back, or it would finish itself
    // for everyone who goes back with them.
    for(auto it=own_.begin();it!=own_.end();){
        const auto o=v.orders.find(*it);
        if(calmFor<CalmMs||o==v.orders.end()||!o->second.running||toSay_.count(*it)){++it;continue;}
        groupevents::Event e;e.kind=EventKind;e.key=int64_t(*it);e.value=0;out.say.push_back(e);
        out.log.push_back("ONEHANDIN taken back: order "+std::to_string(*it)+" is open here again");
        it=own_.erase(it);}
    // ---- what the others handed in
    waiting_.clear();
    for(const auto& [m,s]:heard_){
        const auto o=v.orders.find(m);
        if(o==v.orders.end())continue;           // not under way here: it is not taken, and never begun for the player
        if(o->second.completed){
            if(!v.calm||s.facility<0)continue;
            const auto here=v.facilities.find(s.facility);
            if(here==v.facilities.end())continue;
            const auto due=[&](std::map<int32_t,uint64_t>& last){
                auto& at=last[s.facility];
                if(at&&v.now-at<RetryMs)return false;
                at=v.now;return true;};
#ifndef MUTANT_ONEHANDIN_RAISES_ANY
            if(here->second.state<s.state){
#else
            if(true){
#endif
                if(due(raisedAt_)){Raise r;r.unit=s.facility;r.state=s.state;out.raise.push_back(r);}
                continue;}
            // How many stars the story lets the place give: the scenes raise that too.
#ifndef MUTANT_ONEHANDIN_NO_LIMIT
            if(o->second.limit>=0&&o->second.limit<int(s.limit)&&due(limitedAt_)){Raise r;r.unit=s.facility;r.limit=s.limit;r.mission=m;out.raise.push_back(r);}
#endif
            // The scenes set the bandwidth to the player's stars; without them it is done here, once the place is connected.
            const int stars=o->second.facility==s.facility||o->second.facility<0?o->second.stars:-1;
#ifndef MUTANT_ONEHANDIN_NO_BANDWIDTH
            if(here->second.state>=facilitynet::Bridges&&stars>int(here->second.level)&&due(levelledAt_))
                {Raise r;r.unit=s.facility;r.level=uint8_t(std::min<int>(stars,facilitynet::LevelMax));out.raise.push_back(r);}
#endif
            continue;}
        if(!o->second.running)continue;
        const auto t=tries_.find(m);const bool given=t!=tries_.end()&&t->second.n>=Tries;
#ifndef MUTANT_ONEHANDIN_MYSELF
        const bool mine=v.myself;
#else
        const bool mine=false;
#endif
        if(!quiet(m)||mine||given){
            waiting_.insert(m);
            if(told_.insert(m).second)out.tell.push_back({given?Line::CouldNot:Line::HandInYourself,m,name(m),s.by});
            continue;}
#ifndef MUTANT_ONEHANDIN_NOT_CALM
        if(calmFor<CalmMs)continue;
#endif
        if(busy_||out.finish||(t!=tries_.end()&&v.now<t->second.next))continue;
        out.finish=m;busy_=m;mine_.insert(m);
        out.log.push_back("ONEHANDIN finishing order "+std::to_string(m)+" here: a friend handed it in");
    }
    // Finished here for a friend's hand-in: said once, when the game has it completed.
    for(auto it=mine_.begin();it!=mine_.end();){
        const auto o=v.orders.find(*it);
        if(o==v.orders.end()||!o->second.completed){++it;continue;}
        const auto h=heard_.find(*it);
        out.tell.push_back({Line::FinishedBy,*it,name(*it),h==heard_.end()?std::string():h->second.by});
        it=mine_.erase(it);}
    return out;
}
}
