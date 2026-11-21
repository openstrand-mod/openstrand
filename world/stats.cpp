#include "stats.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace world::stats {
bool Totals::add(Stat stat,int64_t amount){
    if(amount<=0)return false;
    auto& n=values[stat];const auto before=n;
#ifndef MUTANT_STATS_SATURATE
    n+=std::min(amount,MaxTotal-n);
#else
    n+=amount;
#endif
    return before!=n;
}
bool Totals::once(const std::string& key,int64_t value){
    auto it=recent.find(key);
#ifndef MUTANT_STATS_REPLAY
    if(it!=recent.end()&&it->second>=value)return false;
#endif
    if(it==recent.end()){
        if(recent.size()>=RecentMax){recent.erase(recentOrder.front());recentOrder.pop_front();}
        recentOrder.push_back(key);
    }
    recent[key]=value;return true;
}
void Totals::event(const std::string& kind,int64_t key,int64_t party,int64_t value){
    std::string id=kind+":"+std::to_string(key)+":"+std::to_string(party);
    if(kind=="order"&&(value==1||value==2)){
        // Separate markers: a completion received before a start still counts each only once.
        if(once(id+":"+std::to_string(value),1))add(value==1?Orders:Deliveries);
    }else if(kind=="unit"&&value==1){if(once(id,1))add(Units);}
    else if(kind=="mule"&&value>=0&&value<=3){if(once(id,1))add(Mules);}
    else if(kind=="level"&&value>=1&&value<=3){
        // Highest level this player reported per object.
        if(once(id,value))add(Stat(size_t(Level1)+size_t(value-1)));
    }
}
json::Value Totals::snapshot() const {
    auto out=json::Value::object();for(size_t i=0;i<Count;++i)out.set(Keys[i],values[i]);
    auto seen=json::Value::array();for(auto& key:recentOrder){auto e=json::Value::object();e.set("key",key);e.set("value",recent.at(key));seen.push(e);}out.set("recent",seen);return out;
}
void Totals::restore(const json::Value& v){
    Totals next;if(v.kind()==json::Value::Null){*this=next;return;}
    if(!v.isObject())throw std::runtime_error("world file: bad player stats");
    for(size_t i=0;i<Count;++i){auto& n=v.get(Keys[i]);if(!n.isInt()||n.integer()<0||n.integer()>MaxTotal)throw std::runtime_error("world file: bad stat total");next.values[i]=n.integer();}
    if(!v.get("recent").isArray()||v.get("recent").items().size()>RecentMax)throw std::runtime_error("world file: bad stats replay window");
    for(auto& entry:v.get("recent").items()){
        const std::string key=entry.get("key").string();const auto& value=entry.get("value");
        if(key.empty()||key.size()>96||!value.isInt()||value.integer()<1||value.integer()>3)throw std::runtime_error("world file: bad stats replay marker");
        for(char c:key)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c==':'||c=='-'))throw std::runtime_error("world file: bad stats replay key");
        if(!next.recent.emplace(key,value.integer()).second)throw std::runtime_error("world file: duplicate stats replay marker");
        next.recentOrder.push_back(key);
    }
    *this=std::move(next);
}
void travel(Totals& totals,Place& previous,const Place& next){
    for(double p:next.position)if(!std::isfinite(p)||std::fabs(p)>1e7)return;
    if(previous.read&&next.ms<=previous.ms)return;
    const Place old=previous;previous=next;previous.read=true;
    if(!old.read)return;
    const auto elapsed=next.ms-old.ms;
#ifndef MUTANT_STATS_TRAVEL_GAP
    if(elapsed>5000||old.area!=next.area)return;
#endif
    // Flags are the presence core's Vehicle=8, PrivateRoom=16 and Teleport=32.
    if((old.flags|next.flags)&(16|32))return;
    totals.add(Played,int64_t(elapsed));
    const bool driving=(next.flags&8)!=0;if(driving!=bool(old.flags&8))return;
    double d2=0;for(size_t i=0;i<3;++i){const double d=next.position[i]-old.position[i];d2+=d*d;}
    const double metres=std::sqrt(d2);
#ifndef MUTANT_STATS_TELEPORT
    if(metres>double(elapsed)*(driving?0.1:0.015))return; // 100 m/s driven, 15 m/s on foot
#endif
    totals.add(driving?Driven:Walked,int64_t(std::llround(metres*100)));
}
json::Value leaderboard(const std::vector<Player>& players,const std::string& own,bool others){
    auto out=json::Value::object();out.set("format",1);out.set("others",others);out.set("top",int64_t(Top));auto boards=json::Value::array();
    for(size_t i=0;i<Count;++i){
        std::vector<const Player*> sorted;for(auto& p:players)sorted.push_back(&p);
        std::sort(sorted.begin(),sorted.end(),[&](auto* a,auto* b){return a->values[i]!=b->values[i]?a->values[i]>b->values[i]:a->id<b->id;});
        auto board=json::Value::object();board.set("stat",Keys[i]);board.set("label",Labels[i]);auto rows=json::Value::array();auto mine=json::Value::object();
        for(size_t n=0;n<sorted.size();++n){auto& p=*sorted[n];auto row=json::Value::object();row.set("name",p.name);row.set("value",p.values[i]);row.set("own",p.id==own);
            row.set("rank",others?int64_t(n+1):int64_t(0));
            if(p.id==own)mine=row;
#ifndef MUTANT_STATS_PRIVACY
            if(others&&n<Top)rows.push(row);
#else
            if(n<Top)rows.push(row);
#endif
        }
        board.set("leaders",rows);board.set("me",mine);boards.push(board);
    }
    out.set("boards",boards);return out;
}
}
