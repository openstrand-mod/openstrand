#include "groupbook.h"
#include <algorithm>
namespace mod::groupbook {
Orders finished(const std::vector<orders::Order>& all){
    Orders out;
    for(auto& o:all)if(o.result==orders::Completed
#ifndef MUTANT_GROUPBOOK_SIDE
        &&o.detail==0
#endif
#ifndef MUTANT_GROUPBOOK_EXTRA
        &&world::groupstory::number(int64_t(o.id))
#endif
        )out.push_back(int64_t(o.id));
    std::sort(out.begin(),out.end());out.erase(std::unique(out.begin(),out.end()),out.end());return out;
}
std::string newsLine(const json::Value& v){
    if(v.get("format").integer()!=1)return {};
#ifndef MUTANT_GROUPBOOK_BACK
    // He plays alone, and the group's server answers again.
    if(v.get("back").boolean()){auto rest=v;rest.set("back",false);const auto said=newsLine(rest);return said+(said.empty()?"":" ")+"Your group's server is back. Close the game and join again to play together.";}
#endif
    const auto kind=v.get("kind").string(),orders=v.get("orders").string();const auto who=world::groupstory::cut(v.get("name").string(),world::groupstory::NameBytes);
    if(kind=="ahead"){
        if(orders.empty()||orders.size()>400||orders.find_first_not_of("0123456789, and")!=std::string::npos)return {};
        return (who.empty()?std::string("Your group"):who)+(orders.find_first_of(" ,")==std::string::npos?" finished order ":" finished orders ")+orders+". You can go on from there at your next start.";}
    if(kind=="moved")return "The group goes on from another save now. You are asked at your next start.";
    if(kind=="split")return "Your group's story has split. Whoever runs the server chooses which way it goes on.";
    if(kind=="sent")return "Your group can go on from your save.";
    return {};}
Step Recorder::tick(const View& v){
    Step out;
    // A file that is there at the first look, or that is not newer than the last one (put back by a sync tool), was not written by this game.
    bool fresh=seen_&&v.newest&&(!last_||!(*v.newest==*last_));
#ifndef MUTANT_GROUPBOOK_NEWER
    if(fresh&&last_&&!storyfinish::newer(*v.newest,*last_))fresh=false;
#endif
    if(v.newest)last_=v.newest;
    seen_=true;
    if(v.saveBusy)busyAt_=v.now;
    // Loading: the orders on show may be another save's in a moment. `base_` stays, an order's own loading screens must not forget it.
    if(!v.loaded||v.orders.empty()){raw_.reset();set_.reset();candidate_.reset();quietSince_.reset();mixed_=true;return out;}
    const auto done=finished(v.orders);
    const bool changing=!set_||*set_!=done;
    if(changing){
        // One look can be a half-read table: a set counts once two looks agree.
        bool agree=raw_&&*raw_==done;
#ifdef MUTANT_GROUPBOOK_LOOK
        agree=true;
#endif
        if(agree){
            set_=done;
            // Asked for a save only after what is finished while playing, not for what a loaded save brings; an older save loaded starts again.
            if(!base_||!std::includes(done.begin(),done.end(),base_->begin(),base_->end()))base_=done;
        }
        raw_=done;
    }
    // An order that is finished while the game writes a save: nobody can tell on which side of it the file is. That file is left out.
#ifdef MUTANT_GROUPBOOK_LINGER
    const bool writing=v.saveBusy;
#else
    const bool writing=busyAt_&&v.now<*busyAt_+Linger;
#endif
    if(fresh){candidate_=v.newest;stable_=v.now;}
    if(changing&&(writing||candidate_))mixed_=true;
    else if(!changing&&!writing&&!candidate_)mixed_=false;
#ifdef MUTANT_GROUPBOOK_MIXED
    mixed_=false;
#endif
    if(candidate_){
        quietSince_.reset();
        bool stands=v.now>=stable_+Settle;
#ifdef MUTANT_GROUPBOOK_SETTLE
        stands=true;
#endif
        if(v.saveBusy||!stands)return out;
        if(!mixed_&&set_&&!changing){out.noted=Noted{*candidate_,*set_};base_=set_;askedAt_.reset();}
        candidate_.reset();return out;
    }
    bool wanted=v.capture;
#ifdef MUTANT_GROUPBOOK_CAPTURE
    wanted=true;
#endif
    if(!wanted||!set_||changing||*set_==*base_||!v.quiet||writing){quietSince_.reset();return out;}
    if(!quietSince_)quietSince_=v.now;
#ifndef MUTANT_GROUPBOOK_QUIET
    if(v.now<*quietSince_+Quiet)return out;
#endif
#ifndef MUTANT_GROUPBOOK_AGAIN
    if(askedAt_&&v.now<*askedAt_+Again)return out;
#endif
    askedAt_=v.now;out.save=true;return out;
}
GearKeeper::Out GearKeeper::tick(const In& v,const std::function<world::groupstory::Gear()>& look){
    Out out;
    const bool fresh=seen_&&v.newest&&(!last_||(!(*v.newest==*last_)&&storyfinish::newer(*v.newest,*last_)));   // not the file of the first look, nor an older one put back
    if(v.newest)last_=v.newest;
    seen_=true;
    // Another save is being loaded: what he has now is that one's.
    if(!v.known){held_.reset();candidate_.reset();busyAt_.reset();busy_=v.saveBusy;begun_=false;return out;}
    const bool starts=v.saveBusy&&!busy_;busy_=v.saveBusy;
    bool writing=busyAt_&&v.now<*busyAt_+Linger;
#ifdef MUTANT_GEARKEEPER_LINGER
    writing=false;
#endif
    if(v.saveBusy)busyAt_=v.now;
    // What he had before the writing began. A save that starts while an earlier one still settles is another save, with what he has then.
    if(!v.saveBusy&&!writing&&!candidate_&&!fresh){held_=look();begun_=false;}
#ifndef MUTANT_GEARKEEPER_SECOND
    else if(starts&&begun_){held_=look();candidate_.reset();begun_=false;}
#endif
    if(!held_)return out;
    if((starts||fresh)&&!begun_){begun_=true;out.begun=true;}
    if(fresh){candidate_=v.newest;stable_=v.now;}
    if(!candidate_||v.saveBusy)return out;
#ifndef MUTANT_GEARKEEPER_SETTLE
    if(v.now<stable_+Settle)return out;
#endif
    out.settled=candidate_;candidate_.reset();busyAt_.reset();return out;
}
}
