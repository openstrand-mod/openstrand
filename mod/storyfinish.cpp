#include "storyfinish.h"
#include "../world/storysave_format.h"
namespace mod::storyfinish {
namespace {
std::map<uint64_t,uint32_t> signature(const std::vector<orders::Order>& orders){std::map<uint64_t,uint32_t> out;for(auto& o:orders)if(orders::story(o))out[o.id]=uint32_t(o.state)<<8|o.result;return out;}
}
void Host::complete(uint64_t id,const View& v){
    pending_.insert(id);dirty_=true;
    // A save counts for this completion only when it is newer than the newest one on disk now (Host::tick, "floor").
    floor_=v.newest;
}
Step Host::tick(const View& v){
    auto out=look(v);
    if(dirty_){out.pending=std::vector<uint64_t>(pending_.begin(),pending_.end());dirty_=false;}
    return out;
}
Step Host::look(const View& v){Step out;
    // Finishing an order shows loading screens of its own: they pause the capture and never forget it. Only a completed order that is
    // no longer completed (below) means that the host loaded an older save.
#ifdef MUTANT_HOSTFINISH_LOADING
    if(!v.loaded){pending_.clear();watch_.reset();dirty_=true;}
#endif
    if(!v.loaded||v.orders.empty()){quietSince_.reset();return out;}
    std::set<uint64_t> done;for(auto& o:v.orders)if(orders::story(o)&&o.result==orders::Completed)done.insert(o.id);
    // The first look may be a half-read table: the baseline is taken from two looks that agree (the table is read again every
    // look; a change of one order between them restarts the count).
    if(!baselined_){
        auto sig=signature(v.orders);bool agree=lastLook_&&*lastLook_==sig;lastLook_=sig;
#ifdef MUTANT_HOSTFINISH_LOOK
        agree=true;
#endif
        if(!agree)return out;
        watch_.observe(v.orders);baselined_=true;completedSeen_=done;
#ifdef MUTANT_HOSTFINISH_BASELINE
        for(auto n:done)complete(n,v);
#endif
        if(session_.shared&&session_.publisher){
#ifndef MUTANT_HOSTFINISH_NORESTORE
            for(auto n:restored_)
#ifndef MUTANT_HOSTFINISH_RESTORE_ANY
                if(done.count(n))
#endif
                    complete(n,v);
#endif
            // What this playthrough's earlier launches published is trusted only while its orders are all still completed here:
            // a missing one means another save is loaded, and the group's finished save is no longer this story's.
            bool gone=false;for(auto n:session_.covered.orders)if(!done.count(n))gone=true;
#ifdef MUTANT_HOSTFINISH_COVERED
            gone=false;
#endif
            if(gone){pending_.clear();savingOrders_.clear();saving_=ready_=false;candidate_.reset();++timeline_;sequence_=0;dirty_=true;out.clear=true;}
            else if(!session_.covered.orders.empty()){timelineName_=session_.covered.timeline;sequence_=session_.covered.sequence;covered_.insert(session_.covered.orders.begin(),session_.covered.orders.end());}
        }
        return out;
    }
    auto moves=watch_.observe(v.orders);
    // Completions are noted whenever the group shares the story and this player publishes it, active or not: an order finished
    // while the server could not take a save yet (not online, rule off for a moment) is still captured when it can.
    bool allowed=session_.shared&&session_.publisher;
#ifdef MUTANT_HOSTFINISH_OWN
    allowed=true;
#endif
#ifdef MUTANT_HOSTFINISH_INACTIVE
    allowed=allowed&&v.active;
#endif
    if(allowed)for(auto& m:moves)if(m.now.result==orders::Completed&&m.was.result!=orders::Completed)complete(m.now.id,v);
#ifdef MUTANT_HOSTFINISH_BASELINE
    for(auto n:done)if(allowed)complete(n,v);
#endif
    // A result that disappeared is an older timeline too, even if the caller missed the loading interval; one look can be a
    // half-read table, so the same orders must be missing twice in a row.
    std::set<uint64_t> missing;for(auto n:completedSeen_)if(!done.count(n))missing.insert(n);
#ifndef MUTANT_HOSTFINISH_TIMELINE
    if(!missing.empty()){
        bool confirmed=vanished_==missing;
#ifdef MUTANT_HOSTFINISH_CLEAR1
        confirmed=true;
#endif
        if(!confirmed){vanished_=missing;quietSince_.reset();return out;}
        pending_.clear();savingOrders_.clear();covered_.clear();timelineName_.clear();saving_=ready_=false;candidate_.reset();++timeline_;sequence_=0;dirty_=true;out.clear=true;
    }
#endif
    vanished_.clear();completedSeen_=done;
    bool account=v.account;
#ifdef MUTANT_HOSTFINISH_ACCOUNT
    account=true;
#endif
    if(!allowed||!v.active||!account){if(saving_&&(!v.active||!account))failed();quietSince_.reset();return out;}
    bool quietNow=v.quiet&&!v.saveBusy,roomNow=!v.quiet&&v.room&&!v.saveBusy;
    if(!quietNow&&!roomNow){quietSince_.reset();return out;}
    if(!quietSince_)quietSince_=v.now;
    if(saving_){
        bool changed=v.newest&&(!before_||newer(*v.newest,*before_));
#ifdef MUTANT_HOSTFINISH_STALE
        changed=bool(v.newest);
#endif
        if(changed){
            if(!candidate_||!(*candidate_==*v.newest)){candidate_=v.newest;stable_=v.now;}
            bool stable=v.now>=stable_+Settle;
#ifdef MUTANT_HOSTFINISH_SETTLE
            stable=true;
#endif
            if(stable){
                // The orders of earlier publications that are still completed stay in the coverage next to the new ones.
                std::set<uint64_t> all=savingOrders_;for(auto n:covered_)if(done.count(n))all.insert(n);
                std::vector<uint64_t> list(all.begin(),all.end());
                while(list.size()>world::storyfinish::MaxOrders){bool dropped=false;for(auto it=list.begin();it!=list.end();++it)if(!savingOrders_.count(*it)){list.erase(it);dropped=true;break;}if(!dropped)break;}
                Manifest m;m.covered={session_.instance,session_.playthrough,session_.server,timelineName_.empty()?session_.instance+"-"+std::to_string(timeline_):timelineName_,sequence_+1,list};m.file=*candidate_;out.ready=m;ready_=true;}
        }else candidate_.reset();
        if(!out.ready&&v.now>=since_+Wait)failed();
        return out;
    }
    // In the private room nothing asks the game to save. A checkpoint it wrote there after the last completion was seen (a
    // file time above the newest one at that moment, still the same completed result) is the capture, once stable like any other.
    if(roomNow){
        bool fresh=v.newest&&!pending_.empty()&&(!floor_||newer(*v.newest,*floor_));
#ifdef MUTANT_HOSTFINISH_ROOM_OLD
        fresh=v.newest&&!pending_.empty();
#endif
#ifdef MUTANT_HOSTFINISH_ROOM_OLD
        if(fresh){before_.reset();candidate_=v.newest;
#else
        if(fresh){before_=floor_;candidate_=v.newest;
#endif
        stable_=v.now;savingOrders_.clear();for(auto n:pending_){if(!done.count(n))continue;savingOrders_.insert(n);if(savingOrders_.size()==world::storyfinish::MaxOrders)break;}
            saving_=!savingOrders_.empty();since_=v.now;}
        return out;
    }
    bool settled=v.now>=*quietSince_+Quiet;
#ifdef MUTANT_HOSTFINISH_WAIT
    settled=true;
#endif
    if(!pending_.empty()&&settled){before_=v.newest;candidate_.reset();savingOrders_.clear();for(auto n:pending_){savingOrders_.insert(n);if(savingOrders_.size()==world::storyfinish::MaxOrders)break;}saving_=true;since_=v.now;out.save=true;}
    return out;
}
void Host::published(){if(!ready_)return;for(auto n:savingOrders_){pending_.erase(n);covered_.insert(n);}dirty_=true;++sequence_;savingOrders_.clear();saving_=ready_=false;candidate_.reset();quietSince_.reset();}
}
