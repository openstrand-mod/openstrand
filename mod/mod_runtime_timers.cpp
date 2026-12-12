#include "runtime.h"
#include <sstream>
// Mission event timers kept in step (ordertimers.h): this game's started timers are said to the others once a second, and a timer of an
// order this game follows (it joined the leader's party, grouporders.h) is set to the authority's time through the game's own SetCurTime.
namespace mod_runtime {
    void Runtime::tickTimers(uint64_t now){
        namespace ot=mod::ordertimers;
        // Opt-ins off is the expected state (story_timers defaults on, group_orders off): say nothing. Both on and a runtime
        // prerequisite missing is an unsupported context: say why, once, so a live run can tell it from a missing timer.
        if(!config.storyTimers||!config.groupOrders)return;
        if(config.strandToken.empty()||!sampler||!config.gameThread||!dispatchVerified){
            if(!timerOffTold){timerOffTold=true;
                note(("TIMERS idle: "+std::string(config.strandToken.empty()?"no strand token":!sampler?"no memory sampler":!config.gameThread?"game_thread is off":"the game-thread dispatch is not verified")+"\n").c_str());}
            return;
        }
        // Heard timers are taken at once (they carry their own age); the rest waits for the second.
        for(auto& a:std::exchange(timerReads,{})){
            if(!a.read)continue;
            if(a.you>0)timerYou=a.you;
            if(a.full){for(auto it=timerHeard.begin();it!=timerHeard.end();)if(now-it->second.at>15000)it=timerHeard.erase(it);else ++it;}
            for(auto& e:a.events){
                if(e.kind!="timer"||e.own)continue;
                auto h=ot::fromEvent(e);if(!h.ok)continue;
                if(timerHeard.size()>=256&&!timerHeard.count({h.party,e.key}))continue;
                timerHeard[{h.party,e.key}]={h,now};
            }
        }
        if(now<timerAt)return;
        timerAt=now+1000;
        if(!timerTried){timerTried=true;
            timerWhy=ot::verify(*sampler);timerOn=timerWhy.empty();
            note(timerOn?"TIMERS on: the mission event timers of the orders a group does together are kept in step; the one who leads an order sets the time\n"
                        :("TIMERS unavailable: "+timerWhy+"\n").c_str());
            if(!timerOn)health.unsupported("story_timers","order timers are not kept in step here (the game's timer code differs)",mod::nowMs());}
        if(!timerOn)return;
        for(auto it=timerHeard.begin();it!=timerHeard.end();)if(now-it->second.at>15000)it=timerHeard.erase(it);else ++it;
        auto own=ot::read(*sampler);if(!own.ok)return;
        std::vector<mod::groupevents::Event> say;size_t sharedCount=0;
        for(auto& t:own.timers){
            // An order done together: a standard order of a group-order party, or a story order in progress while the story's orders are
            // shared. Another player who says the same timer is in the same order; with nobody else in it nothing is heard or set.
            const bool leads=together&&together->leads(t.mission);
            const bool follows=together&&together->follows(t.mission);
            const bool shared=leads||follows||storyCases.timed().count(t.mission);
            if(!shared)continue;   // each player's own
            ++sharedCount;
            const int64_t key=ot::keyOf(t.mission,t.id);if(!key)continue;
            if(say.size()<8)say.push_back(ot::toEvent(t));
            if(leads)continue;   // the leader of a group-order party is the authority of its timers
            // The authority: the leader of the order this game follows; for a shared story order (nobody leads) the player with
            // the timer that has run longest, this game included. A follower's own copy is never the authority: when it has run
            // ahead it must be brought back, not leave decide() "in step" with itself (the hold exists for exactly that case).
            std::vector<ot::Candidate> candidates;std::map<int64_t,const TimerHeard*> byParty;
            const int64_t me=timerYou>0?timerYou:(int64_t(1)<<40);
            candidates.push_back({me,false,ot::elapsedNow(t,0),t.state});
            for(auto& [id,h]:timerHeard){
                if(id.second!=key)continue;
                const double age=h.heard.ageS+double(now-h.at)/1000;
                if(age>12)continue;
                candidates.push_back({id.first,false,ot::elapsedNow(h.heard.timer,age),h.heard.timer.state});byParty[id.first]=&h;
            }
            const int64_t auth=ot::authority(follows,me,std::move(candidates));if(!auth||auth==me||!byParty.count(auth))continue;
            const auto& h=*byParty[auth];const double age=h.heard.ageS+double(now-h.at)/1000;
            auto d=ot::decide(t,h.heard.timer,age,false);
            if(d.act==ot::Decision::None||!timerLimiter.allow(key,double(now)))continue;
            const bool wrote=ot::setElapsed(*sampler,t.address,d.to);
            if(wrote){(d.act==ot::Decision::Hold?timerHolds:timerSets)++;}
            if(now>=timerLogAt||wrote){timerLogAt=now+1000;
                note(("TIMERS "+std::string(d.act==ot::Decision::Hold?"hold":"set")+" mission "+std::to_string(t.mission)+" timer "+std::to_string(t.id)+" to player "+std::to_string(auth)+"'s time: "
                      +std::to_string(t.elapsed)+" s -> "+std::to_string(d.to)+" s of "+std::to_string(t.limit)
                      +(wrote?" (SetCurTime called)":" (SetCurTime not called: off Windows or the timer object changed)")+"\n").c_str());}
            if(wrote&&timerTold.insert(key).second&&timerTold.size()<64)storyLines.push_back(u"A teammate leads this order's timer: yours follows theirs.");
        }
        // A read-only census on change (and the first time one is shared): tells a live run a missing timer (count 0), an
        // unsupported timer object (unknown vtable), a started-but-not-shared timer and a heard one apart, without changing
        // any game state. Logging only once at the first tick would miss the timer a timed order starts later.
        if(!timerCensus||own.count!=timerCensusCount||(sharedCount>0&&!timerCensusShared)){
            timerCensus=true;timerCensusCount=own.count;if(sharedCount>0)timerCensusShared=true;
            std::ostringstream o;o<<"TIMERS census: "<<own.count<<" timer object(s) in the manager, "<<own.unsupported<<" not a supported timer object, "
                <<own.timers.size()<<" started here, "<<sharedCount<<" shared here, "<<timerHeard.size()<<" heard\n";
            note(o.str().c_str());}
        if(!say.empty())if(auto* out=groupCourier())out->send(say);
        if(own.timers.empty())timerTold.clear();
    }
}
