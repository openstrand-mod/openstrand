#include "authority.h"
#include "../core/core.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>
namespace mod::authority {
const char* name(Why w){switch(w){case Why::Nearer:return "nearer";case Why::Stale:return "stale";case Why::Pinned:return "pinned";
    case Why::Threat:return "threat";case Why::Unable:return "unable";case Why::First:return "first";default:return "none";}}
bool Table::track(uint64_t key,uint64_t owner,uint64_t now,uint64_t group,double reach,uint64_t spawn){
    if(auto it=t_.find(key);it!=t_.end()){
#ifndef MUTANT_AUTHORITY_RESPAWN_KEEPS
        if(!spawn||it->second.spawn==spawn)return false;   // the same spawn (or the world's): kept
#else
        return false;   // the mutant: a new spawn keeps the old one's authority
#endif
    }
    Entry e;e.player=owner;e.heardAt=now;e.group=group;e.reach=reach;e.spawn=spawn;
#ifndef MUTANT_AUTHORITY_KEEP_FORGETS_EPOCH
    if(auto r=retired_.find(key);r!=retired_.end())e.epoch=r->second;
#endif
    t_[key]=e;return true;
}
namespace {
// A score at a later time: halved every ThreatHalfMs; a report that arrives from the past (delayed) does not grow it.
double decayed(const std::pair<double,uint64_t>& th,uint64_t now){
#ifndef MUTANT_AUTHORITY_THREAT_NO_DECAY
    return now<=th.second?th.first:th.first*std::pow(0.5,double(now-th.second)/double(ThreatHalfMs));
#else
    (void)now;return th.first;
#endif
}
}
void Table::threat(uint64_t key,uint64_t player,double points,uint64_t now){
    auto it=t_.find(key);if(it==t_.end()||!player||!(points>0))return;
    auto& th=it->second.threats[player];
    // Kept up to twice the cap: a long fight stays threatening a while after it stops, and nothing grows without end.
    th.first=std::min(2*ThreatCap,decayed(th,now)+points);th.second=std::max(th.second,now);
}
double Table::threatOf(uint64_t key,uint64_t player,uint64_t now) const {
    auto it=t_.find(key);if(it==t_.end())return 0;
    auto th=it->second.threats.find(player);return th==it->second.threats.end()?0:decayed(th->second,now);
}
void Table::claim(Entry& e,uint64_t self,uint64_t now){
    if(e.player!=self)e.prev=e.player;
    e.player=self;e.epoch=uint8_t(e.epoch+1);e.heardAt=now;e.changedAt=now;e.candidate=0;e.attackingAt=0;++e.handovers;++e.claims;
}
void Table::heard(uint64_t key,uint64_t from,uint8_t epoch,uint64_t now,bool attacking){
    auto it=t_.find(key);if(it==t_.end()){++ignored;return;}
    Entry& e=it->second;
    if(from==e.player&&epoch==e.epoch){e.heardAt=now;e.attackingAt=attacking?now:0;return;}
#ifndef MUTANT_AUTHORITY_EPOCH_IGNORED
#ifndef MUTANT_AUTHORITY_SILENT_KEEPS
    const bool silent=from!=e.player&&e.player&&now>e.heardAt+StaleMs;
#else
    const bool silent=false;
#endif
    const bool wins=silent||later(epoch,e.epoch)||(epoch==e.epoch&&
        (
#ifndef MUTANT_AUTHORITY_UNOWNED_EPOCH
        // A world member can return to range while its owner is still sending the epoch we kept.
        (!e.player&&!e.spawn&&from)||
#endif
#ifndef MUTANT_AUTHORITY_TIE_HIGHEST
        from<e.player
#else
        from>e.player
#endif
        ));
#else
    const bool wins=true;   // the mutant: whoever spoke last
#endif
    if(!wins){++ignored;return;}
    if(from!=e.player){++e.handovers;e.changedAt=now;e.prev=e.player;}
    e.player=from;e.epoch=epoch;e.heardAt=now;e.candidate=0;e.attackingAt=attacking?now:0;
}
uint64_t Table::lastChange(uint64_t group) const {
    uint64_t t=0;if(!group)return 0;
    for(const auto& kv:t_)if(kv.second.group==group)t=std::max(t,kv.second.changedAt);
    return t;
}
Why Table::decide(uint64_t key,const std::optional<Vec3>& place,const std::vector<Sam>& sams,uint64_t self,uint64_t now,const CampGate* cg){
    auto it=t_.find(key);if(it==t_.end())return Why::None;
    Entry& e=it->second;
    if(e.player==self)e.heardAt=now;   // this game never finds itself silent
    if(e.pin){if(e.pin==self&&e.player!=self){claim(e,self,now);return Why::Pinned;}return Why::None;}
    // A camp's Sam distance is to its nearest standing member (the camp engages as a whole), else to the member itself.
    auto dist=[&](const Sam& s){
#ifndef MUTANT_AUTHORITY_CAMP_OWN_PLACE
        if(cg&&!cg->at.empty()){double b=std::numeric_limits<double>::infinity();for(const auto& a:cg->at)b=std::min(b,std::hypot(s.at[0]-a[0],s.at[1]-a[1]));return b;}
#endif
        return place?std::hypot(s.at[0]-(*place)[0],s.at[1]-(*place)[1]):0.0;};
    const double engageDefault=
#ifndef MUTANT_AUTHORITY_CAMP_FIXED_ENGAGE
        cg?cg->engageM:
#endif
        EngageM;
    auto usable=[&](const Sam& s){
#ifndef MUTANT_AUTHORITY_UNABLE_CANDIDATE
        return s.able;
#else
        (void)s;return true;   // the mutant: a Sam that cannot fight is a candidate
#endif
    };
    auto threatOfSam=[&](const Sam& s){
#ifndef MUTANT_AUTHORITY_THREAT_NONE
        return std::min(threatOf(key,s.player,now),
#ifndef MUTANT_AUTHORITY_THREAT_NO_CAP
            ThreatCap
#else
            1e9
#endif
            );
#else
        (void)s;return 0.0;
#endif
    };
    // How many other members of this member's trap the Sam already holds: each makes it look farther (they share out).
    auto spread=[&](const Sam& s){
#ifndef MUTANT_AUTHORITY_NO_SPREAD
        if(!e.group)return 0.0;
        int n=0;for(const auto& kv:t_)if(kv.first!=key&&kv.second.group==e.group&&kv.second.player==s.player)++n;
#ifndef MUTANT_AUTHORITY_SPREAD_UNCAPPED
        return std::min(SpreadCapM,SpreadM*n);
#else
        return SpreadM*n;
#endif
#else
        (void)s;return 0.0;
#endif
    };
    auto eff=[&](const Sam& s){return dist(s)-ThreatM*threatOfSam(s)+spread(s);};
    auto better=[&](const Sam* a,const Sam& b){if(!a)return true;const double x=eff(*a),y=eff(b);return y<x||(y==x&&b.player<a->player);};
    // Who can be fought and is near enough: within EngageM, or a recent hitter within ThreatReachM.
    auto candidate=[&](const Sam& s,double engage){
        if(!usable(s))return false;
#ifndef MUTANT_AUTHORITY_FAR_TAKES
        const double d=dist(s);
        if(d<=engage)return true;
#ifndef MUTANT_AUTHORITY_THREAT_NO_REACH
        return d<=ThreatReachM&&threatOfSam(s)>=ThreatMin;
#else
        return false;
#endif
#else
        return true;
#endif
    };
    if(e.player==0){   // nobody holds it yet: the nearest able Sam in range claims at once (two claims settle by id)
        if(!place)return Why::None;
#ifndef MUTANT_AUTHORITY_FIRST_REACH
        const double first=e.reach>0?e.reach:EngageM;
#else
        const double first=EngageM;
#endif
        const Sam* best=nullptr;for(const auto& s:sams)if(candidate(s,first)&&better(best,s))best=&s;
        if(!best||best->player!=self)return Why::None;
#ifdef MUTANT_AUTHORITY_FIRST_HOLD
        if(e.candidate!=self){e.candidate=self;e.candidateSince=now;}
        if(now<e.candidateSince+HoldMs)return Why::None;
#endif
        claim(e,self,now);return Why::First;}
#ifndef MUTANT_AUTHORITY_CAMP_PAUSE_STALE
    // The authority's game is paused (its pause menu, map or system pause): silence is not abandonment, it stays hers (the camp gate says for how long).
    if(cg&&cg->holdStale&&e.player!=self&&now>e.heardAt+StaleMs){e.candidate=0;return Why::None;}
#endif
#ifndef MUTANT_AUTHORITY_NEVER_STALE
    if(e.player!=self&&now>e.heardAt+StaleMs){   // the authority went silent: the nearest other live game takes it
        const Sam* best=nullptr;for(const auto& s:sams)if(s.player!=e.player&&usable(s)&&better(best,s))best=&s;
        if(!best)for(const auto& s:sams)if(s.player!=e.player&&better(best,s))best=&s;   // nobody able: the nearest still
        e.candidate=0;
        if(best&&best->player==self){claim(e,self,now);return Why::Stale;}
        return Why::None;}
#endif
    if(!place)return Why::None;
    double current=std::numeric_limits<double>::infinity();bool seen=false,curAble=true;const Sam* cur=nullptr;
    for(const auto& s:sams)if(s.player==e.player){current=eff(s);seen=true;cur=&s;curAble=usable(s);}
#ifndef MUTANT_AUTHORITY_UNSEEN_TAKES
    // The authority still speaks but its Sam is not among ours (not shown here: far, or not yet): nobody knows it is
    // farther, so no claim; a silent one is replaced above. Live 2026-11-27: each game took a soldier from the other
    // whose Sam it did not show, 15 times in 30 s.
    if(!seen&&e.player!=self){e.candidate=0;return Why::None;}
#endif
    const Sam* best=nullptr;
    for(const auto& s:sams)if(candidate(s,engageDefault)&&better(best,s))best=&s;
#ifndef MUTANT_AUTHORITY_NO_HYSTERESIS
    double margin=
#ifndef MUTANT_AUTHORITY_CAMP_FIXED_MARGIN
        cg?cg->marginM:
#endif
        HysteresisM;
#else
    double margin=0;
#endif
    // The authority's Sam cannot be fought: any able Sam in range takes over, no margin (nothing in range: no change).
    bool unable=false;
#ifndef MUTANT_AUTHORITY_UNABLE_STAYS
    if(seen&&!curAble&&best&&best->player!=e.player){unable=true;margin=0;}
#endif
    if(!best||best->player==e.player||(!unable&&!(eff(*best)+margin<current))){e.candidate=0;return Why::None;}
    // A hit made it the best (its threat outweighs the authority's Sam's and plain distance would not move it): short hold.
    bool hit=false;
#ifndef MUTANT_AUTHORITY_THREAT_NONE
    hit=!unable&&threatOfSam(*best)>(cur?threatOfSam(*cur):0.0)&&!(dist(*best)+margin<(cur?dist(*cur):1e18));
#endif
#ifndef MUTANT_AUTHORITY_CAMP_NO_BLOCK
    if(cg&&!unable&&((!hit&&cg->blockNearer)||(hit&&cg->blockThreat))){e.candidate=0;return Why::None;}
#endif
#ifndef MUTANT_AUTHORITY_ATTACK_TAKEN
    // The authority's copy attacks: it ends there (a nearer Sam or a hit takes it after the attack, the hold anew).
    if(!unable&&e.player!=self&&e.attackingAt&&now<e.attackingAt+AttackHeardMs){e.candidate=0;return Why::None;}
#endif
    if(e.candidate!=best->player){e.candidate=best->player;e.candidateSince=now;}
#ifndef MUTANT_AUTHORITY_NO_HOLD
#ifndef MUTANT_AUTHORITY_THREAT_SLOW_HOLD
    const uint64_t hold=hit?ThreatHoldMs:HoldMs;
#else
    const uint64_t hold=HoldMs;
#endif
    if(now<e.candidateSince+hold)return Why::None;
#endif
    // Just handed over: a mere 'nearer' waits (a hit, an unable Sam, silence and a pin do not).
#ifndef MUTANT_AUTHORITY_NO_MINKEEP
#ifndef MUTANT_AUTHORITY_MINKEEP_ALL
    if(!hit&&!unable&&e.changedAt&&now<e.changedAt+
#ifndef MUTANT_AUTHORITY_CAMP_FIXED_KEEP
        (cg?std::max(MinKeepMs,cg->keepMs):MinKeepMs)
#else
        MinKeepMs
#endif
        )return Why::None;
#else
    if(e.changedAt&&now<e.changedAt+MinKeepMs)return Why::None;   // the mutant: it also holds back a hit and an unable Sam
#endif
#endif
    if(best->player!=self)return Why::None;   // that Sam's game claims it
    claim(e,self,now);return unable?Why::Unable:hit?Why::Threat:Why::Nearer;
}
void Table::pin(uint64_t key,uint64_t player){auto it=t_.find(key);if(it!=t_.end()){it->second.pin=player;it->second.candidate=0;}}
void Table::keep(const std::set<uint64_t>& keys){
    for(auto it=t_.begin();it!=t_.end();){
        if(keys.count(it->first)){++it;continue;}
        if(!retired_.count(it->first))retiredOrder_.push_back(it->first);
        retired_[it->first]=it->second.epoch;it=t_.erase(it);}
    while(retiredOrder_.size()>RetiredMax){retired_.erase(retiredOrder_.front());retiredOrder_.pop_front();}}
Step puppetStep(const Vec3& here,const Vec3& goal,uint64_t dtMs,double yaw,int seen){
    Step s;s.yaw=yaw;s.to=here;
    const double dx=goal[0]-here[0],dy=goal[1]-here[1],dz=goal[2]-here[2],d=std::hypot(dx,dy);
    if(d<=PuppetDeadM&&std::fabs(dz)<=1)return s;
    s.move=true;
    if(d>0.05)s.yaw=std::atan2(dx,dy);   // double.h fromState's yaw: forward (sin yaw, cos yaw)
#ifndef MUTANT_AUTHORITY_PUPPET_JUMP
    // A move this game's porter could see slides; one he cannot see is put there at once; unknown: the old rule (put there beyond PuppetSnapM).
#ifndef MUTANT_AUTHORITY_SLIDE_SNAPS
    const bool far=d>PuppetSlideM;
    if(seen==0&&far){s.to=goal;s.snapped=true;return s;}
    if(seen==-1&&d>PuppetSnapM){s.to=goal;s.snapped=true;return s;}
#else
    if(d>PuppetSnapM){s.to=goal;s.snapped=true;return s;}   // the mutant: always put there beyond 40 m, seen or not
#endif
    const double room=PuppetMps*double(std::min<uint64_t>(dtMs,500))/1000.0;
    const double f=d>room?room/d:1.0;
#else
    const double f=1.0;
#endif
    s.to={here[0]+dx*f,here[1]+dy*f,here[2]+dz*f};
    return s;
}
std::optional<View> view(const Vec3& camera,const std::array<float,9>& rows,const Vec3& porter){
    for(double c:camera)if(!std::isfinite(c))return std::nullopt;
    for(double c:porter)if(!std::isfinite(c))return std::nullopt;
    Vec3 to{porter[0]-camera[0],porter[1]-camera[1],porter[2]-camera[2]};
    const double d=std::sqrt(to[0]*to[0]+to[1]*to[1]+to[2]*to[2]);
    if(!(d>=0.3&&d<=50))return std::nullopt;
    View v;v.at=camera;double best=-2;
    for(size_t i=0;i<3;++i){
        Vec3 r{};double n=0;
        for(size_t j=0;j<3;++j){r[j]=rows[3*i+j];if(!std::isfinite(r[j]))return std::nullopt;n+=r[j]*r[j];}
        n=std::sqrt(n);if(n<0.9||n>1.1)return std::nullopt;
        double dot=0;for(size_t j=0;j<3;++j)dot+=r[j]/n*to[j]/d;
        for(int sign:{1,-1})if(sign*dot>best){best=sign*dot;for(size_t j=0;j<3;++j)v.forward[j]=sign*r[j]/n;}}
    if(best<0.7)return std::nullopt;   // 45 degrees
    return v;
}
bool seen(const View& v,const Vec3& p){
    Vec3 to{p[0]-v.at[0],p[1]-v.at[1],p[2]-v.at[2]};
    const double d=std::sqrt(to[0]*to[0]+to[1]*to[1]+to[2]*to[2]);
    if(!std::isfinite(d))return true;
    if(d<ViewNearM)return true;
    const double c=(to[0]*v.forward[0]+to[1]*v.forward[1]+to[2]*v.forward[2])/d;
#ifndef MUTANT_AUTHORITY_VIEW_NARROW
    return c>=std::cos(ViewHalfDeg*3.14159265358979323846/180);
#else
    return c>=0.99;   // the mutant: only straight ahead counts as seen
#endif
}
bool ableOfFlags(uint16_t flags){
#ifndef MUTANT_AUTHORITY_FLAGS
    return !(flags&(ds::Down|ds::Caught|ds::PrivateRoom));
#else
    return !(flags&ds::Down);   // the mutant: a caught Sam or one in a cutscene can be fought
#endif
}
std::optional<Ask> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
    if(stamp.empty()||w.size()<2||w.front()!="authority"||w.back()!=stamp)return std::nullopt;
    w.pop_back();
    auto num=[](const std::string& s)->std::optional<uint64_t>{if(s.empty()||s.size()>19)return std::nullopt;uint64_t v=0;
        for(char c:s){if(c<'0'||c>'9')return std::nullopt;v=v*10+uint64_t(c-'0');}return v;};
    Ask a;size_t i=1;
    if(w.size()==3&&w[1]=="able"){
#ifndef MUTANT_AUTHORITY_ABLE_PARSE
        if(w[2]!="yes"&&w[2]!="no"&&w[2]!="auto")return std::nullopt;
#endif
        a.able=true;a.ableSet=w[2]=="yes"?1:w[2]=="no"?0:-1;return a;}
    if(w.size()==3&&w[1]=="mute"){
        const auto n=num(w[2]);
#ifndef MUTANT_AUTHORITY_MUTE_RANGE
        if(!n||*n>MuteMaxS)return std::nullopt;
#else
        if(!n)return std::nullopt;
#endif
        a.muteS=int(*n);return a;}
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
bool knownSource(uint64_t source,uint64_t self,const std::set<uint64_t>& roster){
#ifndef MUTANT_AUTHORITY_ANY_SOURCE
    return source!=0&&(source==self||roster.count(source)!=0);
#else
    (void)self;(void)roster;return source!=0;   // the mutant: any sender of a STEER may take a member
#endif
}
}
