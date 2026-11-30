#include "storyfinish.h"
#include "../world/storysave_format.h"
namespace mod::storyfinish {
Step Host::tick(const View& v){Step out;
    // Finishing an order shows loading screens of its own: they pause the capture and never forget it. Only a completed order that is
    // no longer completed (below) means that the host loaded an older save.
#ifdef MUTANT_HOSTFINISH_LOADING
    if(!v.loaded){pending_.clear();watch_.reset();}
#endif
    if(!v.loaded||v.orders.empty()){quietSince_.reset();return out;}
    auto moves=watch_.observe(v.orders);
    bool allowed=v.active&&session_.shared&&session_.publisher;
#ifdef MUTANT_HOSTFINISH_OWN
    allowed=v.active;
#endif
    if(!allowed){quietSince_.reset();return out;}
    for(auto& m:moves)if(m.now.result==orders::Completed&&m.was.result!=orders::Completed)pending_.insert(m.now.id);
#ifdef MUTANT_HOSTFINISH_BASELINE
    for(auto& o:v.orders)if(orders::story(o)&&o.result==orders::Completed)pending_.insert(o.id);
#endif
    // A result that disappeared is an older timeline too, even if the caller missed the loading interval.
    std::set<uint64_t> done;for(auto& o:v.orders)if(orders::story(o)&&o.result==orders::Completed)done.insert(o.id);
#ifndef MUTANT_HOSTFINISH_TIMELINE
    for(auto n:completedSeen_)if(!done.count(n)){pending_.clear();savingOrders_.clear();saving_=ready_=false;candidate_.reset();++timeline_;sequence_=0;out.clear=true;break;}
#endif
    completedSeen_=done;
    if(!v.quiet||v.saveBusy){quietSince_.reset();return out;}
    if(!quietSince_)quietSince_=v.now;
    if(saving_){
        bool changed=v.newest&&(!before_||!(*v.newest==*before_));
#ifdef MUTANT_HOSTFINISH_STALE
        changed=bool(v.newest);
#endif
        if(changed){
            if(!candidate_||!(*candidate_==*v.newest)){candidate_=v.newest;stable_=v.now;}
            bool stable=v.now>=stable_+Settle;
#ifdef MUTANT_HOSTFINISH_SETTLE
            stable=true;
#endif
            if(stable){Manifest m;m.covered={session_.instance,session_.playthrough,session_.server,session_.instance+"-"+std::to_string(timeline_),sequence_+1,{savingOrders_.begin(),savingOrders_.end()}};m.file=*candidate_;out.ready=m;ready_=true;}
        }else candidate_.reset();
        if(!out.ready&&v.now>=since_+Wait)failed();
        return out;
    }
    bool settled=v.now>=*quietSince_+Quiet;
#ifdef MUTANT_HOSTFINISH_WAIT
    settled=true;
#endif
    if(!pending_.empty()&&settled){before_=v.newest;candidate_.reset();savingOrders_.clear();for(auto n:pending_){savingOrders_.insert(n);if(savingOrders_.size()==world::storyfinish::MaxOrders)break;}saving_=true;since_=v.now;out.save=true;}
    return out;
}
void Host::published(){if(!ready_)return;for(auto n:savingOrders_)pending_.erase(n);++sequence_;savingOrders_.clear();saving_=ready_=false;candidate_.reset();quietSince_.reset();}
}
