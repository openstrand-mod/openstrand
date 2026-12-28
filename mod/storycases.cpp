#include "storycases.h"
#include "../world/json.h"
#include <algorithm>
#include <cmath>
namespace mod::storycases {
void Policy::read(const std::string& body,uint64_t now){
#ifdef MUTANT_STORY_POLICY_STICKY
    if(read_)return;
#endif
    // A lost or malformed answer keeps the last good one until it is stale (PolicyAgeMs): one dropped reply must not switch sharing off and
    // on again. A readable answer without a rule (an older server) means players.
    std::string finish="players",early="players",cases="players",lead="players";
    try{
        auto d=json::parse(body);
        if(!d.get("format").isInt()||d.get("format").integer()!=1||!d.get("settings").isArray())throw std::runtime_error("not a policy");
        std::set<std::string> seen;
        for(auto& s:d.get("settings").items()){
            const auto key=s.get("key").string(),value=s.get("value").string();
            if(key!="story_early_finish"&&key!="story_finish"&&key!="story_cases"&&key!="story_lead")continue;
            if(!seen.insert(key).second)throw std::runtime_error("duplicate story rule");
            if(key=="story_finish"&&(value=="players"||value=="each"||value=="together"||value=="host"||value=="one"))finish=value;
            if(key=="story_early_finish"&&(value=="players"||value=="allow"||value=="ask"||value=="all"))early=value;
            if(key=="story_cases"&&(value=="players"||value=="off"||value=="on"))cases=value;
            if(key=="story_lead"&&(value=="players"||value=="each"||value=="one"))lead=value;
        }
        hostFinish_=d.get("story_finish_host").boolean();storySave_=false;
        for(auto& s:d.get("settings").items())if(s.get("key").string()=="story_save")storySave_=s.get("value").string()=="on";
    }catch(const std::exception&){
#ifdef MUTANT_STORY_POLICY_FLAP
        cases_="players";at_=now;read_=true;
#endif
#ifdef MUTANT_STORY_POLICY_FALLBACK
        cases_="on";at_=now;read_=true;
#endif
        return;
    }
    finish_=finish;early_=early;cases_=cases;lead_=lead;at_=now;read_=true;
}
bool Policy::noticeOrders(const Settings& s){
    if(!s.needsOrders)return false;
#ifndef MUTANT_STORY_POLICY_LOG
    if(ordersTold_)return false;
#endif
    ordersTold_=true;return true;
}
Settings Policy::settings(bool own,bool groupOrders,uint64_t now,const std::string& finish,const std::string& early,const std::string& lead) const {
    bool fresh=read_&&now>=at_&&now-at_<=PolicyAgeMs;
#ifdef MUTANT_STORY_POLICY_AGE
    fresh=read_;
#endif
    const auto cases=fresh?cases_:"players";
    Settings s;s.finish=fresh&&finish_!="players"?finish_:finish;
    s.earlyByServer=fresh&&early_!="players";s.earlyFinish=s.earlyByServer?early_:early;
#ifdef MUTANT_EARLY_POLICY
    s.earlyFinish=early;
#endif
    s.lead=fresh&&lead_!="players"?lead_:lead;   // a stale or missing answer: the player's own choice
#ifdef MUTANT_STORY_LEAD_POLICY
    s.lead=lead;
#endif
    s.hostFinish=fresh&&hostFinish_;s.storySave=fresh&&storySave_;
#ifdef MUTANT_HOSTFINISH_OLD_SERVER
    s.hostFinish=fresh;
#endif
#ifdef MUTANT_HOSTFINISH_SAVE_OFF
    s.storySave=fresh;
#endif
#ifdef MUTANT_STORY_FINISH_POLICY
    s.finish=finish;
#endif
    s.sharing=cases=="players"?own:cases=="on";s.needsOrders=cases=="on"&&!groupOrders;
#ifndef MUTANT_STORY_POLICY_ORDERS
    s.sharing=s.sharing&&groupOrders;
#endif
#ifdef MUTANT_STORY_POLICY_OWN
    s.sharing=own&&groupOrders;
#endif
    return s;
}


namespace {
bool place(const Place& p){for(double x:p)if(!std::isfinite(x)||std::fabs(x)>1e7)return false;return true;}
bool near(const Place& a,const Place& b,double radius=60){double n=0;for(size_t i=0;i<3;++i)n+=(a[i]-b[i])*(a[i]-b[i]);return n<=radius*radius;}
}
void Share::hear(const groupevents::Answer& a,uint64_t now){
    if(a.readyRefused)readyRefused_=true;
    if(!a.read)return;
    const auto split=a.version.rfind('-');const std::string epoch=a.version.substr(0,split);
    if(epoch!=epoch_){
        if(oldEpochs_.count(epoch))return;
        if(!epoch_.empty())oldEpochs_.insert(epoch_);
        epoch_=epoch;ready_.clear();readySaid_.clear();
    }
    for(auto& e:a.events){
        if(e.kind!="caseready")continue;
        if(e.key<1||uint64_t(e.key)>0xffffffffull||e.party<1||e.value<0||e.value>2||!e.data.empty()||!e.place.empty())continue;
        const auto k=std::make_pair(uint64_t(e.key),e.party);auto old=ready_.find(k);
#ifndef MUTANT_STORY_FINISH_REORDER
        if(old!=ready_.end()&&old->second.e.stamp>=e.stamp)continue;
#endif
        const uint64_t ago=uint64_t(std::max<int64_t>(0,e.age))*1000;
        ready_[k]={e,now+(ago<HoldMs?HoldMs-ago:0)};
    }
}
Step Share::step(const View& v,uint64_t now){
    Step out;
    // The server keeps the last sequence of a player for longer than a PC stays on: seeded from the wall clock, not from the time since boot.
#ifndef MUTANT_STORYCASES_WALL
    serial_=std::max(serial_,(v.wall?v.wall:now)*1024);
#else
    serial_=std::max(serial_,now*1024);
#endif
    if(readyRefused_&&!refusalTold_){refusalTold_=true;out.log.push_back("STORYCASES finish announcements refused; using each for this session");}
#ifndef MUTANT_STORYCASES_LOADING
    const bool loading=v.loading;
#else
    const bool loading=false;
#endif
    if(loading){
#ifdef MUTANT_STORY_FINISH_LOAD
        together_.clear();   // a private room, a fast travel and the order's own scenes load too: the meeting stands
#endif
        goals_.clear();readyTold_.clear();active_.clear();
    }
    const bool connected=v.connected;
    std::set<uint64_t> missions;if(!loading)for(auto& o:v.orders)
#ifdef MUTANT_STORYCASES_SCOPE
        if(o.state==orders::Progress)missions.insert(o.id);
#else
        if(orders::story(o)&&o.state==orders::Progress
#ifndef MUTANT_HOSTFINISH_CASES
           &&o.result!=orders::Completed
#endif
        )missions.insert(o.id);
#endif
#ifndef MUTANT_STORYCASES_TIMED_ALONE
    if(v.sharing)timed_=missions;else timed_.clear();
#else
    timed_=missions;
#endif
#ifndef MUTANT_STORYCASES_SINGLE
    // An order of one case cannot be split: its case stays each game's own (a story scene may need it where it is).
    {std::map<uint64_t,unsigned> cases;for(auto& u:v.units)if(!u.extra)++cases[u.mission];
        for(auto it=missions.begin();it!=missions.end();)if(cases[*it]<2)it=missions.erase(it);else ++it;}
#endif
#ifndef MUTANT_STORYCASES_MULTI_GOAL
    for(auto m:v.multipleGoals)missions.erase(m);
#endif
    active_=missions;
    const bool heartbeat=now>=nextSay_;if(heartbeat)nextSay_=now+HeartbeatMs;
    // Every sharing player announces, including one using each: friends may have chosen together.
    for(auto& [m,p]:v.goals)if(place(p))goals_[m]=p;
    std::map<uint64_t,int> announcing;
    if(v.sharing&&connected&&!loading)for(auto m:missions){
        const bool here=v.porter&&goals_.count(m)&&near(*v.porter,goals_.at(m));
        announcing[m]=here?2:1;
    }
    if(!readyRefused_){
        auto announce=[&](uint64_t m,int value){
            groupevents::Event e{"caseready",int64_t(m),value};
#ifndef MUTANT_STORY_FINISH_META
            const auto text=v.texts.find(m);
            if(text!=v.texts.end()){
                e.number=text->second.number;
                if(text->second.category>=0)e.category=world::storycases::categoryName(text->second.category);
                e.name=text->second.name;
            }
#endif
            e.serial=++serial_;out.say.push_back(e);};
#ifndef MUTANT_STORY_FINISH_ANNOUNCE
        for(auto& [m,value]:announcing)if(heartbeat||!readySaid_.count(m)||readySaid_.at(m)!=value)announce(m,value);
#endif
#ifndef MUTANT_STORY_FINISH_WITHDRAW
        for(auto& [m,value]:readySaid_)if(!announcing.count(m))announce(m,0);
#endif
    }
    readySaid_=announcing;
#ifndef MUTANT_STORY_FINISH_END
    if(!loading)for(auto& o:v.orders)if(o.state!=orders::Progress)together_.erase(o.id);
#else
    for(auto it=together_.begin();it!=together_.end();)if(!loading&&!missions.count(*it))it=together_.erase(it);else ++it;
#endif
    for(auto m:missions){
        unsigned n=1,r=announcing.count(m)&&announcing.at(m)==2?1:0;
        for(auto& [k,peer]:ready_)if(k.first==m&&
#ifndef MUTANT_STORY_FINISH_OWN
            !peer.e.own&&
#endif
            peer.e.value&&
#ifndef MUTANT_STORY_FINISH_LEASE
            now<peer.expires&&
#endif
            true){++n;if(peer.e.value==2)++r;}
        if(v.sharing&&v.finish=="together"&&!readyRefused_){
            if(
#ifndef MUTANT_STORY_FINISH_ALONE
                n>=2&&
#endif
                r==n){
#ifndef MUTANT_STORY_FINISH_LATCH
                if(together_.insert(m).second)out.info.push_back("Everyone is here: hand in now.");
#endif
            }
            if(!together_.count(m)&&n>=2){
                const auto count=std::make_pair(r,n);
                if(r<n&&announcing.count(m)&&announcing.at(m)==2&&(!readyTold_.count(m)||readyTold_.at(m)!=count))
                    out.info.push_back(std::to_string(r)+" of "+std::to_string(n)+" players are at the destination. Waiting for the others.");
            }
        }
#ifndef MUTANT_STORY_FINISH_COUNTS
        readyTold_[m]={r,n};
#endif
    }
    return out;
}
std::set<int64_t> Share::others(uint64_t mission,uint64_t now) const {
    std::set<int64_t> out;
    for(auto& [k,peer]:ready_)if(k.first==mission&&peer.e.value&&
#ifndef MUTANT_EARLY_OTHERS_OWN
        !peer.e.own&&
#endif
#ifndef MUTANT_EARLY_OTHERS_LEASE
        now<peer.expires&&
#endif
        true)out.insert(k.second);
    return out;
}
std::vector<Share::Heard> Share::heard(uint64_t now) const {
    std::vector<Heard> out;
    for(auto& [k,peer]:ready_)if(now<peer.expires)out.push_back({k.first,k.second,int(peer.e.value),peer.expires>HoldMs?peer.expires-HoldMs:0,peer.e.own,peer.e.name,peer.e.byName});   // the caseready name is the order's (ordernames.h)
    return out;
}
void Share::reset(){ready_.clear();readySaid_.clear();readyTold_.clear();goals_.clear();active_.clear();timed_.clear();nextSay_=0;}
}
