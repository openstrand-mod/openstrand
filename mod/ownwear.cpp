#include "ownwear.h"
#include <algorithm>
namespace mod::ownwear {
std::string Watch::describe(const Sample& s) const {
    std::string t;
    if(s.variantRead)t+="body variant "+std::to_string(s.worn)+" ("+(s.variantName.empty()?"unnamed":s.variantName)+"), wanted "+std::to_string(s.wanted)+", switch state "+std::to_string(s.state)+(s.suspect?" (not a suit)":"");
    else t+="body variant not readable";
    if(s.gearRead)t+="; "+std::to_string(s.pieces)+" worn pieces, backpack "+(s.backpack?"yes":"no");
    else t+=s.settled?"; worn gear not readable":"; worn gear not read (not settled)";
    return t;
}
bool Watch::take(uint64_t now){
#ifndef MUTANT_OWNWEAR_BUDGET
    lines_.erase(std::remove_if(lines_.begin(),lines_.end(),[&](uint64_t at){return now>=at+WindowMs;}),lines_.end());
    if(lines_.size()>=MostLines){++dropped_;return false;}
#endif
    lines_.push_back(now);return true;
}
std::vector<std::string> Watch::step(const Sample& s,uint64_t now){
    std::vector<std::string> out;if(!s.world)return out;
    auto say=[&](const std::string& why,const std::string& what){
        if(!take(now))return;
        std::string row="OWNWEAR "+why+": "+what;
        if(dropped_){row+=" ("+std::to_string(dropped_)+" lines before this one were not written)";dropped_=0;}
        out.push_back(row+"\n");};
    // The transitions: a new world, a game event, a load.
    if(!primed_||s.world!=world_)last_=Seen{};   // what he wore in another world is not a comparison
    std::string moved;
    if(!primed_||s.world!=world_)moved=primed_?"a new world (a load, a travel or a room exit)":"first look in this world";
#ifndef MUTANT_OWNWEAR_TRANSITION
    else if(s.inEvent!=inEvent_)moved=s.inEvent?"a game event began":"a game event is over";
    else if(s.loading!=loading_)moved=s.loading?"a load began":"a load is over";
#endif
    Seen now_;now_.variant=s.variantRead;now_.worn=s.worn;now_.suspect=s.variantRead&&s.suspect;
    now_.gear=s.gearRead&&s.settled;now_.pieces=s.pieces;now_.backpack=s.backpack;
    if(!moved.empty()){
        say(moved,describe(s));
        transition_=moved;transitionAt_=now;followed_=0;
        if(s.world!=world_||!primed_){warnings_=0;warnedAt_=now;}
    }else{
        // The same moment again, after the transition has settled: what he wears now.
#ifndef MUTANT_OWNWEAR_FOLLOW
        if(followed_<2&&s.settled&&!s.inEvent&&!s.loading){
            unsigned due=followed_;while(due<2&&now>=transitionAt_+FollowMs[due])++due;
            if(due>followed_){say(std::to_string(FollowMs[due-1]/1000)+" s after "+transition_,describe(s));followed_=due;}}
#endif
        // A change in what he wears, wherever it comes from.
        std::string changed;
        if(last_.variant&&now_.variant&&last_.worn!=now_.worn)changed="the body variant changed from "+std::to_string(last_.worn)+" to "+std::to_string(s.worn);
        else if(last_.gear&&now_.gear&&(last_.pieces!=now_.pieces||last_.backpack!=now_.backpack))
            changed="the worn gear changed from "+std::to_string(last_.pieces)+" pieces, backpack "+(last_.backpack?"yes":"no")+" to "+std::to_string(s.pieces)+" pieces, backpack "+(s.backpack?"yes":"no");
#ifndef MUTANT_OWNWEAR_CHANGE
        if(!changed.empty())say(changed,describe(s)+"; last transition: "+transition_+" "+std::to_string((now-transitionAt_)/1000)+" s ago");
#endif
    }
    // Still not dressed: said again now and then, a few times per world.
    bool bare=now_.suspect||(now_.gear&&now_.pieces==0&&!s.inEvent&&!s.loading
#ifndef MUTANT_OWNWEAR_SETTLED
        &&now>=transitionAt_+FollowMs[1]
#endif
    );
    if(bare&&warnings_<MostWarnings&&now>=warnedAt_+WarnEveryMs){
        warnedAt_=now;++warnings_;
        say("warning, this porter does not wear a suit and gear",describe(s)+"; last transition: "+transition_+" "+std::to_string((now-transitionAt_)/1000)+" s ago");}
    // Remember what could be read: an unreadable look keeps the last reading (it is not a change).
    if(now_.variant){last_.variant=true;last_.worn=now_.worn;last_.suspect=now_.suspect;}
    if(now_.gear){last_.gear=true;last_.pieces=now_.pieces;last_.backpack=now_.backpack;}
    primed_=true;world_=s.world;inEvent_=s.inEvent;loading_=s.loading;
    return out;
}
}
