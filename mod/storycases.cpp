#include "storycases.h"
#include "../world/json.h"
#include <algorithm>
#include <cmath>
namespace mod::storycases {
namespace {
uint64_t key(uint64_t m,uint8_t u){return orders::UnitSync::key(m,u);}
bool place(const Place& p){for(double x:p)if(!std::isfinite(x)||std::fabs(x)>1e7)return false;return true;}
bool near(const Place& a,const Place& b){double n=0;for(size_t i=0;i<3;++i)n+=(a[i]-b[i])*(a[i]-b[i]);return n<=30*30;}
bool payload(const groupevents::Event& e){
    if(!world::storycases::valid(e.party,e.key)||e.place.size()!=3||e.data.size()!=6)return false;
    for(double x:e.place)if(!std::isfinite(x)||std::fabs(x)>1e7)return false;
    for(double x:e.data)if(!std::isfinite(x))return false;
    auto word=[](double x){return x>=1&&x<=4294967295.0&&std::floor(x)==x;};
    return word(e.data[0])&&word(e.data[1])&&e.data[2]>=1&&e.data[2]<=15&&std::floor(e.data[2])==e.data[2]&&
        (int(e.data[2])&orderload::FlagStory)&&!(int(e.data[2])&orderload::FlagStandard)&&e.data[3]==orderload::TypeStory&&
        e.data[4]>=-1&&e.data[4]<=100000&&e.data[5]>=-1&&e.data[5]<=100000;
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
    if(!a.read)return;
    const auto split=a.version.rfind('-');const std::string epoch=a.version.substr(0,split);
    if(epoch!=epoch_){
        if(oldEpochs_.count(epoch))return;
        if(!epoch_.empty())oldEpochs_.insert(epoch_);
        epoch_=epoch;holds_.clear();heard_.clear();revisions_.clear();
    }
    for(auto& e:a.events){
        if(!world::storycases::valid(e.party,e.key)||(e.kind!="casehold"&&e.kind!="unit"))continue;
        if(e.kind=="casehold"&&(!payload(e)||(e.value!=0&&e.value!=1)))continue;
        if(e.kind=="unit"&&(e.value!=1||e.data.size()!=3||e.data[0]<0||e.data[0]>4294967295.0||
            std::floor(e.data[0])!=e.data[0]||!std::isfinite(e.data[1])||!std::isfinite(e.data[2])||
            std::fabs(e.data[1])>100000||std::fabs(e.data[2])>100000))continue;
        const uint64_t k=uint64_t(e.key),revision=e.stamp*2+(e.kind=="unit");
        // Separate revision lanes: a later hold must not discard a delivered row (and vice versa).
        const uint64_t lane=k|(e.kind=="unit"?uint64_t(1)<<63:0);
#ifndef MUTANT_STORYCASES_REORDER
        if(revisions_.count(lane)&&revisions_[lane]>=revision)continue;
#endif
        revisions_[lane]=revision;
        if(e.kind=="unit")heard_[k]=e;
        else {const uint64_t ago=uint64_t(std::max<int64_t>(0,e.age))*1000;
            holds_[k]=Hold{e,now+(ago<HoldMs?HoldMs-ago:0)};}
    }
}
Step Share::step(const View& v,uint64_t now){
    Step out;
#ifndef MUTANT_STORYCASES_GATE
    if(v.gated||v.event)return out;
#endif
    serial_=std::max(serial_,now*1024);
    std::set<uint64_t> missions;for(auto& o:v.orders)
#ifdef MUTANT_STORYCASES_SCOPE
        if(o.state==orders::Progress)missions.insert(o.id);
#else
        if(orders::story(o)&&o.state==orders::Progress)missions.insert(o.id);
#endif
    std::map<uint64_t,orders::Unit> rows;std::map<uint64_t,unsigned> open;
    for(auto& u:v.units)if(missions.count(u.mission)){rows[key(u.mission,u.unit)]=u;if(u.state==orders::NotDelivered)++open[u.mission];}
#ifndef MUTANT_STORYCASES_ROLLBACK
    for(auto& [k,u]:rows)if(u.state==orders::NotDelivered&&seen_.count(k)&&seen_.at(k)==orders::Delivered){applied_.erase(k);said_.erase(k);}
#endif
    std::map<uint64_t,const cargo::Record*> records;
    std::set<uint64_t> carrying;
    for(auto& r:v.records){const uint64_t k=key(r.mission,r.unit);auto row=rows.find(k);
        if(row==rows.end()||row->second.state!=orders::NotDelivered||r.type!=orderload::TypeStory||!r.item||!r.hash||r.unit>63)continue;
        if(!(r.flags&(1u<<20)))continue;
        auto at=records.find(k);if(at==records.end()||cargo::location(r)==cargo::OnPorter)records[k]=&r;
        if(cargo::location(r)==cargo::OnPorter)carrying.insert(k);
        orderload::Case c;c.tag.mission=r.mission;c.tag.unit=r.unit;c.tag.type=r.type;c.tag.item=r.item;
        c.tag.flags=orderload::FlagStory|((r.flags2&2)?orderload::FlagResourceA:0)|((r.flags2&(1u<<12))?orderload::FlagResourceB:0);
        c.tag.life[0]=r.life[0];c.tag.life[1]=r.life[1];c.name=r.hash;c.id=k;c.rotation={1,0,0,0,1,0,0,0,1};
        if(cargo::location(r)==cargo::InWorld)c.position=r.position;
        else if(remembered_.count(k))c.position=remembered_.at(k).position;
        else if(v.porter)c.position=*v.porter;else continue;
        if(place(c.position)&&payload(event(c,0))&&(remembered_.count(k)||remembered_.size()<4096))remembered_[k]=c;
    }
    // A joining game can recover even before it has seen a local copy. Never create a case for another story point.
    for(auto& [k,h]:holds_)if(rows.count(k)&&rows.at(k).state==orders::NotDelivered&&!remembered_.count(k)&&remembered_.size()<4096)remembered_[k]=from(h.e);
    const bool heartbeat=now>=nextSay_;if(heartbeat)nextSay_=now+HeartbeatMs;
    std::map<uint64_t,uint16_t> next;
    for(auto& [k,u]:rows){
        next[k]=u.state;
        if(v.sharing&&u.state==orders::Delivered&&seen_.count(k)&&seen_.at(k)==orders::NotDelivered&&!applied_.count(k)){
            groupevents::Event e{"unit",int64_t(k),1,world::storycases::party(u.mission),{},
                {double(u.packed),double(u.life[0]),double(u.life[1])}};
            if(v.porter)e.place={(*v.porter)[0],(*v.porter)[1],(*v.porter)[2]};
            said_[k]=e;out.say.push_back(e);
        }
    }
    seen_.swap(next);
    if(v.sharing&&heartbeat)for(auto& [k,e]:said_)if(rows.count(k)&&rows.at(k).state==orders::Delivered)out.say.push_back(e);
    // A drop, lost record or sharing switch releases our lease immediately. Repeated releases repair packet loss.
    for(auto k:carried_)if(!v.sharing||!carrying.count(k))released_.insert(k);
    for(auto k:carrying)if(v.sharing)released_.erase(k);
    for(auto k:released_)if(remembered_.count(k)&&(heartbeat||carried_.count(k)))out.say.push_back(event(remembered_.at(k),0));
    if(v.sharing){
        for(auto k:carrying)if(remembered_.count(k)&&(heartbeat||!carried_.count(k)))out.say.push_back(event(remembered_.at(k),1));
        for(auto& [k,e]:heard_){auto row=rows.find(k);if(row==rows.end()||row->second.state!=orders::NotDelivered||applied_.count(k))continue;
#ifndef MUTANT_STORYCASES_LAST
            if(open[row->second.mission]<=1){if(lastTold_.insert(k).second)out.log.push_back("STORYCASES hand in the last case yourself to finish this order with its story");continue;}
#endif
            auto u=row->second;u.packed=uint32_t(e.data[0]);u.life[0]=float(e.data[1]);u.life[1]=float(e.data[2]);out.deliver.push_back(u);
            --open[u.mission];   // several arrivals in one look still leave one row open
        }
    }
    carried_=v.sharing?carrying:std::set<uint64_t>{};
    for(auto it=remembered_.begin();it!=remembered_.end();){const uint64_t k=it->first;auto& c=it->second;auto row=rows.find(k);
        // Keep the tag even after completion or give-up: the next checkpoint loaded may be older than this look.
        if(row==rows.end()||row->second.state!=orders::NotDelivered){
#ifdef MUTANT_STORYCASES_FORGET
            it=remembered_.erase(it);
#else
            ++it;
#endif
            continue;
        }
        auto h=holds_.find(k);bool away=v.sharing&&h!=holds_.end()&&h->second.e.value==1&&!h->second.e.own&&now<h->second.expires;
#ifdef MUTANT_STORYCASES_TIMEOUT
        if(h!=holds_.end()&&h->second.e.value==1&&!h->second.e.own)away=true;
#endif
        const bool last=open[c.tag.mission]<=1;
        if(last)away=false;
        auto r=records.find(k);
        if(away&&r!=records.end()){
#ifndef MUTANT_STORYCASES_CARRIED
            if(cargo::location(*r->second)==cargo::InWorld)
#endif
                out.remove.push_back(r->second->index);
        }
        if(!away&&r==records.end()){
            if(h!=holds_.end()&&h->second.e.value==0)c.position={h->second.e.place[0],h->second.e.place[1],h->second.e.place[2]};
            auto goal=v.goals.find(c.tag.mission);
            bool atGoal=v.porter&&goal!=v.goals.end()&&near(*v.porter,goal->second);
            if(v.porter&&!atGoal)for(auto& [_,e]:heard_)if(world::storycases::mission(uint64_t(e.key))==c.tag.mission&&e.place.size()==3&&near(*v.porter,{e.place[0],e.place[1],e.place[2]}))atGoal=true;
#ifndef MUTANT_STORYCASES_GOAL
            if(last&&atGoal)c.position=*v.porter;
#endif
#ifndef MUTANT_STORYCASES_RECOVER
            out.make.push_back(c);
#endif
        }
        ++it;
    }
    for(auto& e:out.say)if(e.kind=="casehold")e.serial=++serial_;
    return out;
}
void Share::delivered(uint64_t mission,uint8_t unit){applied_.insert(key(mission,unit));}
bool Share::apply(const Step& s,const Ops& ops){
#ifndef MUTANT_STORYCASES_JOURNAL
    if(!ops.persist||!ops.persist(dump()))return false;
#endif
    for(auto& u:s.deliver)if(ops.deliver&&ops.deliver(u))delivered(u.mission,u.unit);
    for(auto n:s.remove)if(ops.remove)ops.remove(n);
    for(auto& c:s.make)if(ops.make)ops.make(c);
    return true;
}
void Share::reset(){seen_.clear();applied_.clear();carried_.clear();released_.clear();said_.clear();lastTold_.clear();nextSay_=0;}
std::string Share::dump() const {
    json::Value d=json::Value::object(),list=json::Value::array();d.set("format",1);
    for(auto& [_,c]:remembered_)list.push(json::parse(groupevents::body(event(c,0))));
    d.set("cases",list);return d.dump();
}
bool Share::load(const std::string& text){
    if(text.size()>4*1024*1024)return false;
    try {const auto d=json::parse(text);if(d.get("format").integer()!=1||d.get("cases").kind()!=json::Value::Array||d.get("cases").items().size()>4096)return false;
        std::map<uint64_t,orderload::Case> cases;
        for(auto& x:d.get("cases").items()){
            groupevents::Event e;e.party=x.get("party").integer();e.key=x.get("key").integer();
            for(auto& n:x.get("place").items())e.place.push_back(n.real(std::nan("")));
            for(auto& n:x.get("data").items())e.data.push_back(n.real(std::nan("")));
            if(!payload(e)||cases.count(uint64_t(e.key)))return false;
            cases[uint64_t(e.key)]=from(e);
        }
#ifndef MUTANT_STORYCASES_PERSIST
        remembered_.swap(cases);
#endif
        return true;
    }catch(const std::exception&){return false;}
}
}
