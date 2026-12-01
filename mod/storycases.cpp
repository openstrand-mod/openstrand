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
    std::string finish="players",take="players",early="players",cases="players",last="players",delivered="players";
    try{
        auto d=json::parse(body);
        if(!d.get("format").isInt()||d.get("format").integer()!=1||!d.get("settings").isArray())throw std::runtime_error("not a policy");
        std::set<std::string> seen;
        for(auto& s:d.get("settings").items()){
            const auto key=s.get("key").string(),value=s.get("value").string();
            if(key!="story_early_finish"&&key!="story_finish"&&key!="story_take_cases"&&key!="story_cases"&&key!="story_last_case"&&key!="story_delivered_cargo")continue;
            if(!seen.insert(key).second)throw std::runtime_error("duplicate story rule");
            if(key=="story_finish"&&(value=="players"||value=="each"||value=="together"||value=="host"))finish=value;
            if(key=="story_early_finish"&&(value=="players"||value=="allow"||value=="ask"||value=="all"))early=value;
            if(key=="story_cases"&&(value=="players"||value=="off"||value=="on"))cases=value;
            if(key=="story_take_cases"&&(value=="players"||value=="keep"||value=="share"))take=value;
            if(key=="story_last_case"&&(value=="players"||value=="delivered"||value=="always"))last=value;
            if(key=="story_delivered_cargo"&&(value=="players"||value=="remove"||value=="keep"))delivered=value;
        }
        hostFinish_=d.get("story_finish_host").boolean();storySave_=false;
        for(auto& s:d.get("settings").items())if(s.get("key").string()=="story_save")storySave_=s.get("value").string()=="on";
    }catch(const std::exception&){
#ifdef MUTANT_STORY_POLICY_FLAP
        cases_=last_=delivered_="players";at_=now;read_=true;
#endif
#ifdef MUTANT_STORY_POLICY_FALLBACK
        cases_="on";at_=now;read_=true;
#endif
        return;
    }
    finish_=finish;take_=take;early_=early;cases_=cases;last_=last;delivered_=delivered;at_=now;read_=true;
}
bool Policy::noticeOrders(const Settings& s){
    if(!s.needsOrders)return false;
#ifndef MUTANT_STORY_POLICY_LOG
    if(ordersTold_)return false;
#endif
    ordersTold_=true;return true;
}
Settings Policy::settings(bool own,bool groupOrders,const std::string& last,const std::string& delivered,uint64_t now,const std::string& take,const std::string& finish,const std::string& early) const {
    bool fresh=read_&&now>=at_&&now-at_<=PolicyAgeMs;
#ifdef MUTANT_STORY_POLICY_AGE
    fresh=read_;
#endif
    const auto cases=fresh?cases_:"players",lastCase=fresh?last_:"players",deliveredCargo=fresh?delivered_:"players";
    Settings s;s.finish=fresh&&finish_!="players"?finish_:finish;
    s.earlyByServer=fresh&&early_!="players";s.earlyFinish=s.earlyByServer?early_:early;
#ifdef MUTANT_EARLY_POLICY
    s.earlyFinish=early;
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
    s.takeCases=fresh&&take_!="players"?take_:take;
#ifdef MUTANT_STORY_TAKE_POLICY
    s.takeCases=take;
#endif
    s.lastCase=lastCase=="players"?last:lastCase;s.deliveredCargo=deliveredCargo=="players"?delivered:deliveredCargo;
#ifdef MUTANT_STORY_POLICY_OPTIONS
    s.lastCase=last;s.deliveredCargo=delivered;
#endif
    return s;
}

namespace {
uint64_t key(uint64_t m,uint8_t u){return orders::UnitSync::key(m,u);}
bool place(const Place& p){for(double x:p)if(!std::isfinite(x)||std::fabs(x)>1e7)return false;return true;}
bool near(const Place& a,const Place& b,double radius=60){double n=0;for(size_t i=0;i<3;++i)n+=(a[i]-b[i])*(a[i]-b[i]);return n<=radius*radius;}
bool stored(const cargo::Record& r){
#ifndef MUTANT_STORYCASES_STORAGE
    return r.point!=-1||(r.flags&0x80)||r.position==Place{};
#else
    (void)r;return false;
#endif
}
std::string line(uint64_t k,const char* what){return "STORYCASES unit "+std::to_string(k>>48&63)+" of order "+std::to_string(world::storycases::mission(k))+" "+what;}
bool payload(const groupevents::Event& e){
    if(!world::storycases::valid(e.party,e.key)||e.place.size()!=3||e.data.size()!=6)return false;
    for(double x:e.place)if(!std::isfinite(x)||std::fabs(x)>1e7)return false;
    for(double x:e.data)if(!std::isfinite(x))return false;
    auto word=[](double x){return x>=1&&x<=4294967295.0&&std::floor(x)==x;};
    return word(e.data[0])&&word(e.data[1])&&e.data[2]>=1&&e.data[2]<=15&&std::floor(e.data[2])==e.data[2]&&
        (int(e.data[2])&orderload::FlagStory)&&!(int(e.data[2])&orderload::FlagStandard)&&e.data[3]==orderload::TypeStory&&
        e.data[4]>=-1&&e.data[4]<=100000&&e.data[5]>=-1&&e.data[5]<=100000;
}
bool unitPayload(const groupevents::Event& e){
    if(e.value!=1||(e.data.size()!=3&&e.data.size()!=7))return false;
    for(double x:e.data)if(!std::isfinite(x))return false;
    if(e.data[0]<0||e.data[0]>4294967295.0||std::floor(e.data[0])!=e.data[0]||std::fabs(e.data[1])>100000||std::fabs(e.data[2])>100000)return false;
    if(e.data.size()==3)return true;
    auto tag=e;tag.place={0,0,0};tag.data={e.data[3],e.data[4],e.data[5],e.data[6],e.data[1],e.data[2]};return payload(tag);
}
groupevents::Event event(const orderload::Case& c,int value){
    return {"casehold",int64_t(key(c.tag.mission,c.tag.unit)),value,world::storycases::party(c.tag.mission),
        {c.position[0],c.position[1],c.position[2]},
        {double(c.tag.item),double(c.name),double(c.tag.flags),double(c.tag.type),double(c.tag.life[0]),double(c.tag.life[1])}};
}
orderload::Case from(const groupevents::Event& e){
    orderload::Case c;c.tag.mission=world::storycases::mission(uint64_t(e.key));c.tag.unit=uint8_t(uint64_t(e.key)>>48&63);
    c.tag.item=uint32_t(e.data[0]);c.name=uint32_t(e.data[1]);c.tag.flags=uint8_t(e.data[2]);c.tag.type=uint8_t(e.data[3]);
    c.tag.life[0]=float(e.data[4]);c.tag.life[1]=float(e.data[5]);c.position={e.place[0],e.place[1],e.place[2]};
    c.id=uint64_t(e.key);c.rotation={1,0,0,0,1,0,0,0,1};return c;
}
}
void Share::hear(const groupevents::Answer& a,uint64_t now){
    if(a.readyRefused)readyRefused_=true;
    if(!a.read)return;
    const auto split=a.version.rfind('-');const std::string epoch=a.version.substr(0,split);
    if(epoch!=epoch_){
        if(oldEpochs_.count(epoch))return;
        if(!epoch_.empty())oldEpochs_.insert(epoch_);
        if(!epoch_.empty()){orderStates_.clear();takenAt_.clear();takeNew_.clear();takeBefore_.clear();porterBefore_.clear();takenGated_.clear();porterSeen_=false;}
        epoch_=epoch;ready_.clear();readySaid_.clear();holds_.clear();heard_.clear();revisions_.clear();
    }
    for(auto& e:a.events){
        if(e.kind=="caseready"){
            if(e.key<1||uint64_t(e.key)>0xffffffffull||e.party<1||e.value<0||e.value>2||!e.data.empty()||!e.place.empty())continue;
            const auto k=std::make_pair(uint64_t(e.key),e.party);auto old=ready_.find(k);
#ifndef MUTANT_STORY_FINISH_REORDER
            if(old!=ready_.end()&&old->second.e.stamp>=e.stamp)continue;
#endif
            const uint64_t ago=uint64_t(std::max<int64_t>(0,e.age))*1000;
            ready_[k]={e,now+(ago<HoldMs?HoldMs-ago:0)};continue;
        }

        if(!world::storycases::valid(e.party,e.key)||(e.kind!="casehold"&&e.kind!="unit"))continue;
        if(e.kind=="casehold"&&(!payload(e)||(e.value!=0&&e.value!=1)))continue;
        if(e.kind=="unit"&&!unitPayload(e))continue;
        const uint64_t k=uint64_t(e.key),revision=e.stamp*2+(e.kind=="unit");
        // Separate revision lanes: a later hold must not discard a delivered row (and vice versa).
        const uint64_t lane=k|(e.kind=="unit"?uint64_t(1)<<63:0);
#ifndef MUTANT_STORYCASES_REORDER
        if(revisions_.count(lane)&&revisions_[lane]>=revision)continue;
#endif
        revisions_[lane]=revision;
        if(e.kind=="unit"){heard_[k]=e;
#ifndef MUTANT_STORYCASES_ACK
            said_.erase(k);
#endif
        }
        else {const uint64_t ago=uint64_t(std::max<int64_t>(0,e.age))*1000;
            const auto old=holds_.find(k);
            // The releaser repeats its release: only the first one starts the wait.
            const uint64_t freed=e.value!=0?0:
#ifndef MUTANT_STORYCASES_TAKEOVER_REPEAT
                old!=holds_.end()&&old->second.e.value==0?old->second.freed:
#endif
                now;
            holds_[k]=Hold{e,now+(ago<HoldMs?HoldMs-ago:0),freed};}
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
        goals_.clear();readyTold_.clear();seen_.clear();active_.clear();
#ifndef MUTANT_STORY_TAKE_LOAD
        orderStates_.clear();takenAt_.clear();takeBefore_.clear();takeNew_.clear();porterBefore_.clear();takenGated_.clear();porterSeen_=false;
#endif
    }
    // A first look is a baseline, including after load/reconnect. Only an observed not-under-way -> under-way
    // edge opens a short take window. Remember which records were already on this porter before that edge.
    bool connected=v.connected;
#ifdef MUTANT_STORY_TAKE_RECONNECT
    connected=true;
#endif
    bool recordsKnown=v.recordsKnown;
#ifdef MUTANT_STORY_TAKE_BLIND
    recordsKnown=true;
#endif
#ifdef MUTANT_STORY_TAKE_GATE_BASELINE
    if(v.gated)orderStates_.clear();
#endif
    if(!recordsKnown||!connected){orderStates_.clear();takenAt_.clear();takeBefore_.clear();takeNew_.clear();porterBefore_.clear();takenGated_.clear();porterSeen_=false;}
    if(!loading&&recordsKnown&&connected){
        const bool quiet=!v.gated&&!v.event;
        std::map<uint64_t,uint16_t> states;
        for(auto& o:v.orders)if(orders::story(o)){
            states[o.id]=o.state;auto old=orderStates_.find(o.id);
            if(o.state==orders::Progress&&
#ifndef MUTANT_STORY_TAKE_BASELINE
                old!=orderStates_.end()&&old->second!=orders::Progress
#else
                (old==orderStates_.end()||old->second!=orders::Progress)
#endif
            ){
                takenAt_[o.id]=now;
                if(!quiet)takenGated_.insert(o.id);
                for(auto it=taken_.begin();it!=taken_.end();)if(world::storycases::mission(*it)==o.id)it=taken_.erase(it);else ++it;
                for(auto it=takeBefore_.begin();it!=takeBefore_.end();)if(world::storycases::mission(*it)==o.id)it=takeBefore_.erase(it);else ++it;
                for(auto k:porterBefore_)if(world::storycases::mission(k)==o.id)takeBefore_.insert(k);
            }
        }
        // The take window runs from the player's return to the world, not through the screens that end the take.
#ifndef MUTANT_STORY_TAKE_GATED_WINDOW
        if(!quiet)for(auto id:takenGated_)if(takenAt_.count(id))takenAt_[id]=now;
#endif
        if(quiet)takenGated_.clear();
        orderStates_.swap(states);
        std::set<uint64_t> onPorter;
        for(auto& r:v.records)if(cargo::location(r)==cargo::OnPorter)onPorter.insert(key(r.mission,r.unit));
        // The terminal loads an order's cases on the porter while its row is still Available (accept and preparation screens). Only what
        // he carried in the world before them is his from before; with no look at the world yet, nothing is called new.
#ifndef MUTANT_STORY_TAKE_ACCEPT
        if(quiet||!porterSeen_)
#endif
            porterBefore_=onPorter;
        if(quiet)porterSeen_=true;
        for(auto it=takeNew_.begin();it!=takeNew_.end();)if(!onPorter.count(*it))it=takeNew_.erase(it);else ++it;
        for(auto k:onPorter)if(takenAt_.count(world::storycases::mission(k))&&!taken_.count(k)
#ifndef MUTANT_STORY_TAKE_EXISTING
            &&!takeBefore_.count(k)
#endif
        )takeNew_.insert(k);
    }
    std::set<uint64_t> missions,observe;if(!loading)for(auto& o:v.orders)
#ifdef MUTANT_STORYCASES_SCOPE
        if(o.state==orders::Progress)missions.insert(o.id);
#else
        if(orders::story(o)&&o.state==orders::Progress
#ifndef MUTANT_HOSTFINISH_CASES
           &&o.result!=orders::Completed
#endif
        )missions.insert(o.id);
#endif
#ifndef MUTANT_STORYCASES_SINGLE
    // An order of one case cannot be split: its case stays each game's own (a story scene may need it where it is).
    {std::map<uint64_t,unsigned> cases;for(auto& u:v.units)++cases[u.mission];
        for(auto it=missions.begin();it!=missions.end();)if(cases[*it]<2)it=missions.erase(it);else ++it;}
#endif
#ifndef MUTANT_STORYCASES_MULTI_GOAL
    for(auto m:v.multipleGoals)missions.erase(m);
#endif
    observe=missions;
#ifndef MUTANT_STORYCASES_FINAL
    for(auto& o:v.orders)if(orders::story(o)&&o.result==orders::Completed&&active_.count(o.id))observe.insert(o.id);
#endif
    std::map<uint64_t,uint16_t> next;
    bool rollback=false;
    for(auto& u:v.units)if(observe.count(u.mission)){
        auto k=key(u.mission,u.unit);next[k]=u.state;
        if(u.state==orders::NotDelivered){
#ifdef MUTANT_STORYCASES_PENDING_ROLLBACK
            said_.erase(k);
#endif
            if(seen_.count(k)&&seen_.at(k)==orders::Delivered)rollback=true;}
    }
    for(auto& u:v.units)if(observe.count(u.mission)){
        auto k=key(u.mission,u.unit);
        if(!rollback&&v.sharing&&u.state==orders::Delivered&&seen_.count(k)&&seen_.at(k)==orders::NotDelivered){
            groupevents::Event e{"unit",int64_t(k),1,world::storycases::party(u.mission),{},
                {double(u.packed),double(u.life[0]),double(u.life[1])}};
            if(v.porter)e.place={(*v.porter)[0],(*v.porter)[1],(*v.porter)[2]};
            auto c=remembered_.find(k);
#ifndef MUTANT_STORYCASES_UNIT_TAG
            if(c!=remembered_.end())e.data.insert(e.data.end(),{double(c->second.tag.item),double(c->second.name),double(c->second.tag.flags),double(c->second.tag.type)});
#endif
            said_[k]=e;out.say.push_back(e);
        }
    }
    active_=missions;
    seen_.swap(next);
    const bool heartbeat=now>=nextSay_;if(heartbeat)nextSay_=now+HeartbeatMs;
    if(v.sharing&&heartbeat)for(auto& [k,e]:said_){
#ifdef MUTANT_STORYCASES_RETRY
        if(!observe.count(world::storycases::mission(k)))continue;
#endif
        if(std::none_of(out.say.begin(),out.say.end(),[&](const auto& sent){return sent.key==e.key&&sent.kind=="unit";}))out.say.push_back(e);
    }
    // Every sharing player announces, including one using each: friends may have chosen together.
    for(auto& [m,p]:v.goals)if(place(p))goals_[m]=p;
    std::map<uint64_t,int> announcing;
    if(v.sharing&&connected&&!loading)for(auto m:missions){
        const bool here=v.porter&&goals_.count(m)&&near(*v.porter,goals_.at(m));
        announcing[m]=here?2:1;
    }
    if(!readyRefused_){
        auto announce=[&](uint64_t m,int value){groupevents::Event e{"caseready",int64_t(m),value};e.serial=++serial_;out.say.push_back(e);};
#ifndef MUTANT_STORY_FINISH_ANNOUNCE
        for(auto& [m,value]:announcing)if(heartbeat||!readySaid_.count(m)||readySaid_.at(m)!=value)announce(m,value);
#endif
#ifndef MUTANT_STORY_FINISH_WITHDRAW
        for(auto& [m,value]:readySaid_)if(!announcing.count(m))announce(m,0);
#endif
    }
    readySaid_=announcing;
    std::set<uint64_t> waitingTogether;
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
#ifndef MUTANT_STORY_FINISH_WAIT
                waitingTogether.insert(m);
#endif
                const auto count=std::make_pair(r,n);
                if(r<n&&announcing.count(m)&&announcing.at(m)==2&&(!readyTold_.count(m)||readyTold_.at(m)!=count))
                    out.info.push_back(std::to_string(r)+" of "+std::to_string(n)+" players are at the destination. Waiting for the others.");

            }
        }
#ifndef MUTANT_STORY_FINISH_COUNTS
        readyTold_[m]={r,n};
#endif
    }
    std::map<uint64_t,orders::Unit> rows;
    for(auto& u:v.units)if(missions.count(u.mission)){rows[key(u.mission,u.unit)]=u;}
    // Arrivals belong to the local order under way, not to its lifecycle. A load has no lifecycle observation.
#ifndef MUTANT_STORYCASES_ARRIVAL_END
    if(!loading)for(auto& o:v.orders)if(o.state!=orders::Progress){
        for(auto it=arrived_.begin();it!=arrived_.end();)if(world::storycases::mission(*it)==o.id)it=arrived_.erase(it);else ++it;
        for(auto it=heard_.begin();it!=heard_.end();)if(world::storycases::mission(it->first)==o.id)it=heard_.erase(it);else ++it;
    }
#endif
    if(v.sharing)for(auto& [k,e]:heard_)if(rows.count(k)&&rows.at(k).state==orders::NotDelivered
#ifndef MUTANT_STORYCASES_DELIVERED_OWN
        &&!e.own
#endif
    ){
#ifndef MUTANT_STORYCASES_ARRIVAL
        if(arrived_.count(k)||arrived_.size()<4096)arrived_.insert(k);
#endif
        if(!remembered_.count(k)&&e.data.size()==7&&remembered_.size()<4096){
            auto tag=e;tag.place={0,0,0};tag.data={e.data[3],e.data[4],e.data[5],e.data[6],e.data[1],e.data[2]};remembered_[k]=from(tag);
        }
    }
#ifndef MUTANT_STORYCASES_GATE
    if(v.gated||v.event||loading||!recordsKnown){   // observing and saying are read-only; all game effects stay below this gate
        // A player in a terminal or a long cutscene still carries what he carried: his holds are renewed (a lease is 120 s, a cutscene
        // chain up to five minutes), or the others would recreate the cases. Not while loading: what he carries is then unknown.
#ifndef MUTANT_STORYCASES_GATE_RENEW
        if(v.sharing&&heartbeat&&!loading)for(auto k:carried_){auto r=remembered_.find(k);auto u=seen_.find(k);
            if(r!=remembered_.end()&&u!=seen_.end()&&u->second==orders::NotDelivered)out.say.push_back(event(r->second,1));}
        for(auto& e:out.say)if(e.kind=="casehold")e.serial=++serial_;
#endif
        return out;}
#endif
    for(auto k:arrived_)if(rows.count(k)&&rows.at(k).state==orders::NotDelivered&&arrivalTold_.insert(k).second)out.log.push_back(line(k,"handed in by another player"));
    std::map<uint64_t,unsigned> unarrived;
    for(auto& [k,u]:rows)if(u.state==orders::NotDelivered&&!arrived_.count(k))++unarrived[u.mission];
    std::map<uint64_t,const cargo::Record*> records;
    std::set<uint64_t> carrying,blocked,present;
    for(auto& r:v.records){auto k=key(r.mission,r.unit);if(stored(r))blocked.insert(k);
#ifndef MUTANT_STORYCASES_PRESENT
        present.insert(k);
#endif
    }
    for(auto& r:v.records){const uint64_t k=key(r.mission,r.unit);auto row=rows.find(k);
        if(row==rows.end()||row->second.state!=orders::NotDelivered||r.type!=orderload::TypeStory||!r.item||!r.hash||r.unit>63)continue;
        if(!(r.flags&(1u<<20)))continue;
        auto at=records.find(k);if(at==records.end()||cargo::location(r)==cargo::OnPorter)records[k]=&r;
        if(cargo::location(r)==cargo::OnPorter)carrying.insert(k);
        orderload::Case c;c.tag.mission=r.mission;c.tag.unit=r.unit;c.tag.type=r.type;c.tag.item=r.item;
        c.tag.flags=orderload::FlagStory|((r.flags2&2)?orderload::FlagResourceA:0)|((r.flags2&(1u<<12))?orderload::FlagResourceB:0);
        c.tag.life[0]=r.life[0];c.tag.life[1]=r.life[1];c.name=r.hash;c.id=k;c.rotation={1,0,0,0,1,0,0,0,1};
        if(cargo::location(r)==cargo::InWorld&&!stored(r))c.position=r.position;
        else if(remembered_.count(k))c.position=remembered_.at(k).position;
        else if(v.porter)c.position=*v.porter;else continue;
        if(place(c.position)&&payload(event(c,0))&&(remembered_.count(k)||remembered_.size()<4096))remembered_[k]=c;
    }
    // A joining game can recover even before it has seen a local copy. Never create a case for another story point.
    for(auto& [k,h]:holds_)if(rows.count(k)&&rows.at(k).state==orders::NotDelivered&&!remembered_.count(k)&&remembered_.size()<4096)remembered_[k]=from(h.e);
    // A terminal stages a hand-in exactly like a put-down. Wait for its rows/storage to settle before releasing.
    for(auto k:carried_)if(!v.sharing||!carrying.count(k)){settling_.emplace(k,now);lost_[k]=now;}
    for(auto k:carrying)if(v.sharing){lost_.erase(k);released_.erase(k);settling_.erase(k);}
    std::set<uint64_t> fresh;
    for(auto it=settling_.begin();it!=settling_.end();){auto k=it->first;
        if(!rows.count(k)||rows.at(k).state==orders::Delivered||blocked.count(k)){released_.erase(k);it=settling_.erase(it);continue;}
#ifndef MUTANT_STORYCASES_SETTLE
        if(now<it->second+SettleMs){++it;continue;}
#endif
        released_.insert(k);fresh.insert(k);it=settling_.erase(it);
    }
    for(auto it=released_.begin();it!=released_.end();)if(!rows.count(*it)||rows.at(*it).state==orders::Delivered||blocked.count(*it))it=released_.erase(it);else ++it;
    for(auto k:released_)if(remembered_.count(k)&&(heartbeat||fresh.count(k)))out.say.push_back(event(remembered_.at(k),0));
    if(v.sharing){
        for(auto k:carrying)if(remembered_.count(k)&&(heartbeat||!carried_.count(k)))out.say.push_back(event(remembered_.at(k),1));
    }
    if(connected&&v.sharing&&v.takeCases=="share"&&v.porter)for(auto& r:v.records){
        const auto k=key(r.mission,r.unit);auto h=holds_.find(k);
        if(arrived_.count(k)||!takeNew_.count(k)||!takenAt_.count(r.mission)||!rows.count(k)||rows.at(k).state!=orders::NotDelivered||
#ifndef MUTANT_STORY_TAKE_WINDOW
            now<takenAt_.at(r.mission)||now-takenAt_.at(r.mission)>60000||
#endif
#ifndef MUTANT_STORY_TAKE_LAST
            unarrived[r.mission]<=1||
#endif
            cargo::location(r)!=cargo::OnPorter||stored(r)||!remembered_.count(k)||
            false)continue;
        bool remote=h!=holds_.end()&&
#ifndef MUTANT_STORY_TAKE_RELEASE
            h->second.e.value==1&&
#endif
#ifndef MUTANT_STORY_TAKE_OWN
            !h->second.e.own&&
#endif
#ifndef MUTANT_STORY_TAKE_EXPIRED
            now<h->second.expires&&
#endif
            true;
#ifdef MUTANT_STORY_TAKE_ALONE
        if(h==holds_.end())remote=true;
#endif
        if(!remote)continue;
#ifndef MUTANT_STORY_TAKE_REMOVE
        out.remove.push_back(r.index);++out.taking[r.mission];
#endif
        remembered_[k].position=*v.porter;taken_.insert(k);
        carrying.erase(k);carried_.erase(k);released_.erase(k);settling_.erase(k);lost_.erase(k);
    }
#ifndef MUTANT_STORYCASES_LOG
    if(v.sharing)for(auto& [k,h]:holds_)if(rows.count(k)){
        const bool held=h.e.value==1&&!h.e.own&&now<h.expires;
#ifdef MUTANT_STORYCASES_HEARTBEAT_LOG
        const uint64_t state=h.e.stamp;
#else
        const uint64_t state=held;
#endif
        if(!h.e.own&&(!logged_.count(k)||logged_.at(k)!=state))out.log.push_back(line(k,held?"held":"released"));
        logged_[k]=state;}
#endif
    // A carried duplicate of an arrival can be retired; stored terminal records are never duplicates.
#ifndef MUTANT_STORYCASES_DELIVERED_CARGO
    if(v.sharing&&(v.deliveredCargo=="remove"
#ifdef MUTANT_STORYCASES_DELIVERED_KEEP
        ||true
#endif
    ))for(auto& r:v.records){auto k=key(r.mission,r.unit);auto row=rows.find(k);
        if(row!=rows.end()&&row->second.state==orders::NotDelivered&&arrived_.count(k)&&cargo::location(r)==cargo::OnPorter&&
#ifndef MUTANT_STORYCASES_DELIVERED_STORED
            !stored(r)&&
#endif
            r.type==orderload::TypeStory&&(r.flags&(1u<<20))){out.remove.push_back(r.index);out.redundant[r.index]=k;}}
#endif
    // No delivery cleanup: the terminal owns its world and stored copies, including a partial delivery's records.
    for(auto k:arrived_)if(rows.count(k)&&rows.at(k).state==orders::NotDelivered){
        auto m=world::storycases::mission(k);out.waiting.emplace(m,0);
        if(!remembered_.count(k)&&unknownTold_.insert(k).second)out.log.push_back(line(k,"destination case skipped: item unknown"));
        if(!v.goals.count(m)&&goalTold_.insert(m).second)out.log.push_back("STORYCASES order "+std::to_string(m)+" destination unknown; arrived cases wait");
    }
    carried_=v.sharing?carrying:std::set<uint64_t>{};
    for(auto it=remembered_.begin();it!=remembered_.end();){const uint64_t k=it->first;auto& c=it->second;auto row=rows.find(k);
        // Keep the tag even after completion or give-up: the next checkpoint loaded may be older than this look.
        if(row==rows.end()||row->second.state!=orders::NotDelivered){++it;continue;}
        auto h=holds_.find(k);bool away=v.sharing&&h!=holds_.end()&&h->second.e.value==1&&!h->second.e.own&&now<h->second.expires;
#ifdef MUTANT_STORYCASES_TIMEOUT
        if(h!=holds_.end()&&h->second.e.value==1&&!h->second.e.own)away=true;
#endif
        const bool last=unarrived[c.tag.mission]<=1;
        const bool arrived=arrived_.count(k);
        auto goal=v.goals.find(c.tag.mission);
        std::optional<Place> target;if(goal!=v.goals.end()&&place(goal->second))target=goal->second;
#ifdef MUTANT_STORYCASES_UNKNOWN_GOAL
        if(!target)target=v.porter;
#endif
        const bool atGoal=v.porter&&target&&near(*v.porter,*target);
#ifdef MUTANT_STORYCASES_LAST_HOLDER
        const bool destination=arrived;
#else
        const bool destination=arrived||(v.sharing&&v.lastCase=="always"&&atGoal&&!waitingTogether.count(c.tag.mission))||together_.count(c.tag.mission);
#endif
        const bool waiting=waitingTogether.count(c.tag.mission);
        if(destination&&!waiting)away=false;
        if(last&&away&&waitingTold_.insert(k).second)out.log.push_back("waiting for another player to bring unit "+std::to_string(c.tag.unit));
        auto r=records.find(k);
        if(!arrived&&away&&r!=records.end()){
#ifndef MUTANT_STORYCASES_CARRIED
            if(cargo::location(*r->second)==cargo::InWorld&&!stored(*r->second))
#endif
                out.remove.push_back(r->second->index);
        }
        // Freed a moment ago: another player who carries his own copy claims it at his next heartbeat. No extra case until then.
        bool claimable=false;
        if(v.sharing&&h!=holds_.end()&&!destination){
            const auto& held=h->second;
            // This porter's own hold of a case he lost: his release is on its way.
            const uint64_t since=held.e.value==0?held.freed:!held.e.own?held.expires:
#ifndef MUTANT_STORYCASES_LOST
                lost_.count(k)?lost_.at(k)+SettleMs:
#endif
                0;
#ifndef MUTANT_STORYCASES_TAKEOVER
            claimable=!away&&since&&now<since+TakeoverMs;
#endif
        }
        if(destination){
            if(arrived&&r!=records.end()&&cargo::location(*r->second)==cargo::InWorld&&!stored(*r->second)&&goal!=v.goals.end()&&near(r->second->position,goal->second,1.5))++out.waiting[c.tag.mission];
            if(present.count(k))missing_.erase(k);
#ifndef MUTANT_STORYCASES_LOSS_FAR
            else if(made_.count(k))missing_.emplace(k,now);
#endif
            bool exists=present.count(k);
#ifdef MUTANT_STORYCASES_PRESENT
            exists=r!=records.end()&&!stored(*r->second);
#endif
            bool ready=atGoal;
#ifdef MUTANT_STORYCASES_FAR
            ready=true;
#endif
            if(!exists&&ready&&target&&!waiting){
                bool waited=true;
#ifndef MUTANT_STORYCASES_REMAKE_WAIT
                if(made_.count(k)){auto at=missing_.emplace(k,now).first;waited=now>=at->second+TakeoverMs;}
#endif
                if(waited){
                    c.position=*target;
#ifndef MUTANT_STORYCASES_SPREAD
                    const double angle=c.tag.unit*2.399963229728653;const double radius=0.5+double(c.tag.unit%3)*0.45;
                    c.position[0]+=std::cos(angle)*radius;c.position[1]+=std::sin(angle)*radius;
#endif
#ifndef MUTANT_STORYCASES_MAKE_LIMIT
                    if(out.make.empty())
#endif
                    {out.make.push_back(c);out.destination.insert(k);}
                }
            }
        }else if(!away&&!claimable&&!present.count(k)){
            // Ordinary release/timeout recovery keeps the remembered place and the holder's put-down.
            if(h!=holds_.end()&&h->second.e.value==0
#ifdef MUTANT_STORY_TAKE_PLACE
                &&!taken_.count(k)
#endif
            )c.position={h->second.e.place[0],h->second.e.place[1],h->second.e.place[2]};
#ifndef MUTANT_STORYCASES_RECOVER
            out.make.push_back(c);
#endif
        }
        ++it;
    }
    for(auto& e:out.say)if(e.kind=="casehold")e.serial=++serial_;
    return out;
}
bool Share::apply(const Step& s,const Ops& ops){
#ifndef MUTANT_STORYCASES_JOURNAL
    if(!ops.persist||!ops.persist(dump()))return false;
#endif
    if(ops.info)for(auto& text:s.info)ops.info(text);
    auto waiting=s.waiting;
    for(auto n:s.remove)if(ops.remove){ops.remove(n);auto at=s.redundant.find(n);
        if(at!=s.redundant.end()
#ifndef MUTANT_STORYCASES_DELIVERED_INFO
            &&cargoTold_.insert(at->second).second
#endif
        )if(ops.info)ops.info("Case already delivered by your group");}
    for(auto& [mission,count]:s.taking)if(ops.remove&&ops.info&&
#ifndef MUTANT_STORY_TAKE_INFO
        takeTold_.insert(mission).second
#else
        true
#endif
    )ops.info("Your group already carries "+std::to_string(count)+" of these cases.");
    for(auto& c:s.make)if(ops.make&&ops.make(c)){auto k=key(c.tag.mission,c.tag.unit);made_.insert(k);
#ifndef MUTANT_STORYCASES_REMAKE_PACE
        missing_.erase(k);
#endif
        if(s.destination.count(k)&&arrived_.count(k))++waiting[c.tag.mission];
#ifndef MUTANT_STORYCASES_LOG
        if(ops.log)ops.log(line(key(c.tag.mission,c.tag.unit),"remade"));
#endif
    }
    for(auto& [mission,count]:waiting)if(!waitingCount_.count(mission)||waitingCount_.at(mission)!=count){
#ifndef MUTANT_STORYCASES_WAITING_INFO
        if(count&&ops.info)ops.info(std::to_string(count)+(count==1?" case":" cases")+" of your story order wait"+(count==1?"s":"")+" at the destination: hand them in yourself.");
#endif
        waitingCount_[mission]=count;
    }
    if(!s.make.empty()&&ops.persist&&!ops.persist(dump()))return false;
    return true;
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
void Share::reset(){ready_.clear();readySaid_.clear();readyTold_.clear();goals_.clear();orderStates_.clear();takenAt_.clear();porterBefore_.clear();takenGated_.clear();porterSeen_=false;takeBefore_.clear();takeNew_.clear();takeTold_.clear();seen_.clear();active_.clear();carried_.clear();released_.clear();settling_.clear();lost_.clear();arrivalTold_.clear();unknownTold_.clear();goalTold_.clear();waitingCount_.clear();missing_.clear();waitingTold_.clear();cargoTold_.clear();logged_.clear();nextSay_=0;}
std::string Share::dump() const {
    json::Value d=json::Value::object(),list=json::Value::array(),pending=json::Value::array(),made=json::Value::array();d.set("format",3);
    for(auto& [_,c]:remembered_)list.push(json::parse(groupevents::body(event(c,0))));
#ifndef MUTANT_STORYCASES_PENDING
    for(auto& [_,e]:said_)pending.push(json::parse(groupevents::body(e)));
#endif
    for(auto k:made_)made.push(int64_t(k));
    json::Value arrived=json::Value::array();
#ifndef MUTANT_STORYCASES_ARRIVAL_PERSIST
    for(auto k:arrived_)arrived.push(int64_t(k));
#endif
    d.set("arrived",arrived);
    json::Value together=json::Value::array();
#ifndef MUTANT_STORY_FINISH_PERSIST
    for(auto m:together_)together.push(int64_t(m));
#endif
    d.set("together",together);
    d.set("cases",list);d.set("pending",pending);d.set("made",made);return d.dump();
}
bool Share::load(const std::string& text){
    if(text.size()>4*1024*1024)return false;
    try {const auto d=json::parse(text);auto format=d.get("format").integer();
#ifdef MUTANT_STORYCASES_MIGRATE
        if(format==2)return false;
#endif
        if((format!=1&&format!=2&&format!=3)||d.get("cases").kind()!=json::Value::Array||d.get("cases").items().size()>4096)return false;
        std::map<uint64_t,orderload::Case> cases;
        for(auto& x:d.get("cases").items()){
            groupevents::Event e;e.party=x.get("party").integer();e.key=x.get("key").integer();
            for(auto& n:x.get("place").items())e.place.push_back(n.real(std::nan("")));
            for(auto& n:x.get("data").items())e.data.push_back(n.real(std::nan("")));
            if(!payload(e)||cases.count(uint64_t(e.key)))return false;
            cases[uint64_t(e.key)]=from(e);
        }
        std::map<uint64_t,groupevents::Event> pending;std::set<uint64_t> made;
        if(format>=2){
            if(d.get("pending").kind()!=json::Value::Array||d.get("pending").items().size()>4096||d.get("made").kind()!=json::Value::Array||d.get("made").items().size()>4096)return false;
            for(auto& x:d.get("pending").items()){
                auto parsed=groupevents::parse("{\"format\":1,\"version\":\"journal-1\",\"events\":["+x.dump()+"]}");
                if(!parsed.read||parsed.events.size()!=1)return false;
                auto e=parsed.events[0];
                if(e.kind!="unit"||!world::storycases::valid(e.party,e.key)||!unitPayload(e)||pending.count(uint64_t(e.key)))return false;
                pending[uint64_t(e.key)]=e;
            }
            for(auto& x:d.get("made").items()){if(!x.isInt())return false;auto k=uint64_t(x.integer());if(!cases.count(k)||!made.insert(k).second)return false;}
        }
        std::set<uint64_t> together;
        if(d.get("together").kind()!=json::Value::Null){
            if(!d.get("together").isArray()||d.get("together").items().size()>4096)return false;
            for(auto& x:d.get("together").items())if(!x.isInt()||x.integer()<1||uint64_t(x.integer())>0xffffffffull||!together.insert(uint64_t(x.integer())).second)return false;
        }
        std::set<uint64_t> arrived;
        if(format==3){
            if(!d.get("arrived").isArray()||d.get("arrived").items().size()>4096)return false;
            for(auto& x:d.get("arrived").items()){auto k=uint64_t(x.integer());
                if(!x.isInt()||!world::storycases::valid(world::storycases::party(world::storycases::mission(k)),int64_t(k))||!arrived.insert(k).second)return false;}
        }
#ifndef MUTANT_STORYCASES_PERSIST
        remembered_.swap(cases);
#endif
        said_.swap(pending);made_.swap(made);arrived_.swap(arrived);together_.swap(together);
        return true;
    }catch(const std::exception&){return false;}
}
}
