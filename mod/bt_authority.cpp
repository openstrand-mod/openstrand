#include "bt_authority.h"
#include <algorithm>
#include <cmath>
namespace mod::bt_authority {
namespace {
bool finite(const authority::Vec3& p){for(auto c:p)if(!std::isfinite(c))return false;return true;}
bool valid(const Observation& s){return s.player&&finite(s.place)&&std::isfinite(s.speed)&&s.speed>=0&&s.speed<=100;}
double distance(const authority::Vec3& a,const authority::Vec3& b){return std::hypot(std::hypot(a[0]-b[0],a[1]-b[1]),a[2]-b[2]);}
}
double interest(bt_identity::Kind kind,const authority::Vec3& bt,const Observation& s){
    if(!bt_identity::valid(kind)||!finite(bt)||!valid(s))return 0;
#ifndef MUTANT_BT_AUTH_UNABLE
    if(!s.able||s.caught)return 0;
#endif
    double reach=80;
    if(kind==bt_identity::Kind::Gazer){
        reach=s.breathHeld?0:(s.crouched?6:12);
        if(s.speed>=0.1)reach=std::max(reach,20*s.speed*(s.crouched?0.5:1));
        if(s.inVehicle)reach=80;
#ifdef MUTANT_BT_AUTH_SIGHT
        reach=80;
#endif
    }
    reach=std::min(80.0,reach);
    const double d=distance(bt,s.place);
#ifndef MUTANT_BT_AUTH_VOLUME
    return d<reach?80-d:0;
#else
    return reach>0?std::max(0.0,80*(1-d/reach)):0;
#endif
}
bool Table::track(uint64_t key,uint64_t owner,uint64_t now){return bt_identity::validKey(key)&&table_.track(key,owner,now);}
void Table::releaseGrab(uint64_t key){grabs_.erase(key);table_.pin(key,0);}
void Table::heard(uint64_t key,uint64_t from,uint8_t epoch,uint64_t now){
    if(!from)return;
#ifndef MUTANT_BT_AUTH_GRAB_HEARD
    auto g=grabs_.find(key);if(g!=grabs_.end()&&from!=g->second)return;
#endif
    table_.heard(key,from,epoch,now);
}
authority::Why Table::decide(uint64_t key,bt_identity::Kind kind,const authority::Vec3& place,
    const std::vector<Observation>& observations,uint64_t self,uint64_t now){
    if(!self||!table_.find(key)||!bt_identity::valid(kind)||!finite(place))return authority::Why::None;
    std::map<uint64_t,Observation> unique;
    for(const auto& s:observations){if(!valid(s)||!unique.emplace(s.player,s).second)return authority::Why::None;}
    if(!grabs_.count(key)){
        uint64_t victim=0;for(const auto& kv:unique)if(kv.second.caught){if(victim)return authority::Why::None;victim=kv.first;}
        if(victim)grabs_[key]=victim;
    }
#ifndef MUTANT_BT_AUTH_GRAB
    auto g=grabs_.find(key);
    if(g!=grabs_.end()){
        table_.pin(key,g->second);
        return table_.decide(key,authority::Vec3{}, {},self,now);
    }
#endif
    std::vector<authority::Sam> projected;bool any=false;
    for(const auto& kv:unique){const auto& s=kv.second;
        const double score=interest(kind,place,s),d=distance(place,s.place);
        const bool threat=s.able&&!s.caught&&d<=authority::ThreatReachM&&table_.threatOf(key,s.player,now)>=authority::ThreatMin;
        // A silent hitter still counts, but its threat cannot pull a distant/noisy proxy into physical reach.
        bool able=score>0||threat;any|=able;
        projected.push_back({s.player,{score>0?80-score:d,0,0},able});
    }
#ifndef MUTANT_BT_AUTH_IDLE
    if(!any){
        // Nobody disturbs it: it keeps its holder; one that has none (or whose holder went silent) is the nearest able Sam's,
        // so every game shows it at one place while it drifts (live 2026-12-02: unheld gazers were 3 m apart after 8 s).
        table_.pin(key,0);
        const auto* e=table_.find(key);
        if(e->player&&(e->player==self||now<=e->heardAt+authority::StaleMs))return authority::Why::None;
# ifndef MUTANT_BT_AUTH_UNHELD
        for(auto& p:projected){const auto& o=unique.at(p.player);p.able=o.able&&!o.caught;}
        return table_.decide(key,authority::Vec3{},projected,self,now);
# else
        return authority::Why::None;
# endif
    }
#endif
    return table_.decide(key,authority::Vec3{},projected,self,now);
}
void Table::keep(const std::set<uint64_t>& keys){table_.keep(keys);for(auto i=grabs_.begin();i!=grabs_.end();)if(keys.count(i->first))++i;else i=grabs_.erase(i);}
}
