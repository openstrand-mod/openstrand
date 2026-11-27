#include "authority.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
namespace mod::authority {
const char* name(Why w){switch(w){case Why::Nearer:return "nearer";case Why::Stale:return "stale";case Why::Pinned:return "pinned";default:return "none";}}
bool Table::track(uint64_t key,uint64_t owner,uint64_t now){
    if(t_.count(key))return false;
    Entry e;e.player=owner;e.heardAt=now;t_[key]=e;return true;
}
void Table::claim(Entry& e,uint64_t self,uint64_t now){
    e.player=self;e.epoch=uint8_t(e.epoch+1);e.heardAt=now;e.candidate=0;++e.handovers;++e.claims;
}
void Table::heard(uint64_t key,uint64_t from,uint8_t epoch,uint64_t now){
    auto it=t_.find(key);if(it==t_.end()){++ignored;return;}
    Entry& e=it->second;
    if(from==e.player&&epoch==e.epoch){e.heardAt=now;return;}
#ifndef MUTANT_AUTHORITY_EPOCH_IGNORED
    const bool wins=later(epoch,e.epoch)||(epoch==e.epoch&&
#ifndef MUTANT_AUTHORITY_TIE_HIGHEST
        from<e.player
#else
        from>e.player
#endif
        );
#else
    const bool wins=true;   // the mutant: whoever spoke last
#endif
    if(!wins){++ignored;return;}
    if(from!=e.player)++e.handovers;
    e.player=from;e.epoch=epoch;e.heardAt=now;e.candidate=0;
}
Why Table::decide(uint64_t key,const std::optional<Vec3>& place,const std::vector<Sam>& sams,uint64_t self,uint64_t now){
    auto it=t_.find(key);if(it==t_.end())return Why::None;
    Entry& e=it->second;
    if(e.player==self)e.heardAt=now;   // this game never finds itself silent
    if(e.pin){if(e.pin==self&&e.player!=self){claim(e,self,now);return Why::Pinned;}return Why::None;}
    auto dist=[&](const Sam& s){return place?std::hypot(s.at[0]-(*place)[0],s.at[1]-(*place)[1]):0.0;};
    auto better=[&](const Sam* a,const Sam& b){if(!a)return true;const double x=dist(*a),y=dist(b);return y<x||(y==x&&b.player<a->player);};
#ifndef MUTANT_AUTHORITY_NEVER_STALE
    if(e.player!=self&&now>e.heardAt+StaleMs){   // the authority went silent: the nearest other live game takes it
        const Sam* best=nullptr;for(const auto& s:sams)if(s.player!=e.player&&better(best,s))best=&s;
        e.candidate=0;
        if(best&&best->player==self){claim(e,self,now);return Why::Stale;}
        return Why::None;}
#endif
    if(!place)return Why::None;
    double current=std::numeric_limits<double>::infinity();bool seen=false;
    for(const auto& s:sams)if(s.player==e.player){current=dist(s);seen=true;}
#ifndef MUTANT_AUTHORITY_UNSEEN_TAKES
    // The authority still speaks but its Sam is not among ours (not shown here: far, or not yet): nobody knows it is
    // farther, so no claim; a silent one is replaced above. Live 2026-11-27: each game took a soldier from the other
    // whose Sam it did not show, 15 times in 30 s.
    if(!seen&&e.player!=self){e.candidate=0;return Why::None;}
#endif
    const Sam* best=nullptr;
    for(const auto& s:sams){
#ifndef MUTANT_AUTHORITY_FAR_TAKES
        if(dist(s)>EngageM)continue;
#endif
        if(better(best,s))best=&s;}
#ifndef MUTANT_AUTHORITY_NO_HYSTERESIS
    const double margin=HysteresisM;
#else
    const double margin=0;
#endif
    if(!best||best->player==e.player||!(dist(*best)+margin<current)){e.candidate=0;return Why::None;}
    if(e.candidate!=best->player){e.candidate=best->player;e.candidateSince=now;}
#ifndef MUTANT_AUTHORITY_NO_HOLD
    if(now<e.candidateSince+HoldMs)return Why::None;
#endif
    if(best->player!=self)return Why::None;   // that Sam's game claims it
    claim(e,self,now);return Why::Nearer;
}
void Table::pin(uint64_t key,uint64_t player){auto it=t_.find(key);if(it!=t_.end()){it->second.pin=player;it->second.candidate=0;}}
void Table::keep(const std::set<uint64_t>& keys){for(auto it=t_.begin();it!=t_.end();)if(keys.count(it->first))++it;else it=t_.erase(it);}
Step puppetStep(const Vec3& here,const Vec3& goal,uint64_t dtMs,double yaw){
    Step s;s.yaw=yaw;s.to=here;
    const double dx=goal[0]-here[0],dy=goal[1]-here[1],dz=goal[2]-here[2],d=std::hypot(dx,dy);
    if(d<=PuppetDeadM&&std::fabs(dz)<=1)return s;
    s.move=true;
    if(d>0.05)s.yaw=std::atan2(dx,dy);   // double.h fromState's yaw: forward (sin yaw, cos yaw)
#ifndef MUTANT_AUTHORITY_PUPPET_JUMP
    if(d>PuppetSnapM){s.to=goal;s.snapped=true;return s;}
    const double room=PuppetMps*double(std::min<uint64_t>(dtMs,500))/1000.0;
    const double f=d>room?room/d:1.0;
#else
    const double f=1.0;
#endif
    s.to={here[0]+dx*f,here[1]+dy*f,here[2]+dz*f};
    return s;
}
std::optional<Ask> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
    if(stamp.empty()||w.size()<2||w.front()!="authority"||w.back()!=stamp)return std::nullopt;
    w.pop_back();
    auto num=[](const std::string& s)->std::optional<uint64_t>{if(s.empty()||s.size()>19)return std::nullopt;uint64_t v=0;
        for(char c:s){if(c<'0'||c>'9')return std::nullopt;v=v*10+uint64_t(c-'0');}return v;};
    Ask a;size_t i=1;
    if(i<w.size()&&w[i]=="give"){a.give=true;++i;}
    if(i+1<w.size()&&w[i]=="tag"){auto k=num(w[i+1]);if(!k||*k>0xffffff)return std::nullopt;a.tag=uint32_t(*k);i+=2;}
    if(i+1<w.size()&&w[i]=="member"){auto k=num(w[i+1]);if(!k||*k>255)return std::nullopt;a.member=unsigned(*k);i+=2;}
    if(a.give){
        if(!a.tag||i+1!=w.size())return std::nullopt;
        if(w[i]=="me")a.me=true;else if(w[i]!="auto"){auto p=num(w[i]);if(!p||!*p)return std::nullopt;a.player=*p;}
        return a;}
    if(a.member||i!=w.size())return std::nullopt;
    return a;
}
}
