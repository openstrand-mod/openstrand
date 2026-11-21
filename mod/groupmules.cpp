#include "groupmules.h"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace mod::groupmules {
namespace {
constexpr uint16_t HandoffDm=uint16_t(HandoffM*10);
Cell cellOf(const std::array<double,3>& p){auto c=bc::steerCell(p);return {c[0],c[1]};}
// A claim better than another: nearer the centre, the lower id on a tie.
bool better(uint16_t d,uint64_t id,uint16_t thanD,uint64_t thanId){
#ifndef MUTANT_GROUPMULES_TIE
    return d<thanD||(d==thanD&&id<thanId);
#else
    (void)id;(void)thanId;return d<thanD;
#endif
}
}
uint16_t decimetres(const std::array<double,3>& at,const Cell& c){
    auto centre=bc::steerCentre(c.first,c.second);
    double d=std::hypot(at[0]-centre[0],at[1]-centre[1])*10;
    if(!std::isfinite(d)||d>=65535)return 65535;
    return uint16_t(std::lround(d));
}
bc::SteerPose wire(const ds::EnemyPose& p){bc::SteerPose w;w.key=p.key;w.position=p.position;w.heading=p.heading;w.flags=uint8_t(p.flags&bc::SteerFlagMask);return w;}
ds::EnemyPose pose(const bc::SteerPose& w){ds::EnemyPose p;p.key=w.key;p.position=w.position;p.heading=w.heading;p.flags=w.flags;return p;}
void Authority::heard(const bc::SteerNews& n,uint64_t now){
    ++counters_.heard;
    for(auto it=claims_.begin();it!=claims_.end();){it->second.erase(n.source);it=it->second.empty()?claims_.erase(it):std::next(it);}
    for(auto& g:n.groups)claims_[{g.x,g.y}][n.source]=Claim{g.distance,now,g.poses};
}
void Authority::forget(){claims_.clear();held_.clear();}
Plan Authority::step(uint64_t self,const ds::EnemyPoses& sample,const std::array<double,3>& porter,uint64_t now){
    Plan plan;
    // A holder that has said nothing for ClaimStaleMs holds nothing.
#ifndef MUTANT_GROUPMULES_STALE
    for(auto it=claims_.begin();it!=claims_.end();){
        for(auto c=it->second.begin();c!=it->second.end();)c=now>c->second.at+ClaimStaleMs?it->second.erase(c):std::next(c);
        it=it->second.empty()?claims_.erase(it):std::next(it);}
#endif
    std::map<Cell,std::vector<ds::EnemyPose>> mine;
    for(size_t i=0;i<sample.count&&i<sample.poses.size();++i)mine[cellOf(sample.poses[i].position)].push_back(sample.poses[i]);
    std::set<Cell> candidates=held_;for(auto& m:mine)candidates.insert(m.first);
    for(auto& c:candidates){
        const uint16_t d=decimetres(porter,c);
        bool other=false;uint16_t bestD=0;uint64_t best=0;
        if(auto it=claims_.find(c);it!=claims_.end())for(auto& [id,claim]:it->second){
            if(id==self)continue;
            if(!other||better(claim.distance,id,bestD,best)){other=true;bestD=claim.distance;best=id;}}
        const bool near=mine.count(c)!=0;
        if(held_.count(c)){
#ifndef MUTANT_GROUPMULES_RELEASE
            if(!near){held_.erase(c);++counters_.released;plan.released.push_back(c);continue;}
#endif
#ifndef MUTANT_GROUPMULES_KEEP
            // Two holders: the nearer keeps it.
            if(other&&better(bestD,best,d,self)){held_.erase(c);++counters_.lost;plan.lost.push_back(c);}
#endif
            continue;}
        if(!near)continue;
#ifndef MUTANT_GROUPMULES_HANDOFF
        const bool take=!other||uint32_t(d)+HandoffDm<bestD;
#else
        const bool take=!other||d<bestD;
#endif
        if(take){held_.insert(c);++counters_.taken;plan.taken.push_back(c);}
    }
    // The wire carries at most SteerGroupsMax groups: the nearest are kept, the others let go.
    if(held_.size()>bc::SteerGroupsMax){
        std::vector<std::pair<uint16_t,Cell>> byDistance;for(auto& c:held_)byDistance.push_back({decimetres(porter,c),c});
        std::sort(byDistance.begin(),byDistance.end());
        for(size_t i=bc::SteerGroupsMax;i<byDistance.size();++i){held_.erase(byDistance[i].second);++counters_.released;plan.released.push_back(byDistance[i].second);}}
    std::set<uint64_t> own;
    size_t poses=0;
    for(auto& c:held_){   // a std::set: cells in the wire's order
        bc::SteerGroup g;g.x=c.first;g.y=c.second;g.distance=decimetres(porter,c);
        for(auto& p:mine[c]){if(poses>=bc::SteerPosesMax)break;g.poses.push_back(wire(p));own.insert(p.key);++poses;}
        plan.say.push_back(std::move(g));}
    // The groups held elsewhere: the best holder of each, with poses fresh enough to move anything.
    struct Pick { uint16_t d=0; uint64_t id=0; ds::EnemyPose pose; };
    std::map<uint64_t,Pick> keyed;
    for(auto& [c,holders]:claims_){
#ifndef MUTANT_GROUPMULES_OWN
        if(held_.count(c))continue;
#endif
        bool any=false;uint16_t bestD=0;uint64_t best=0;const Claim* chosen=nullptr;
        for(auto& [id,claim]:holders){
            if(id==self||now>claim.at+PoseStaleMs)continue;
            if(!any||better(claim.distance,id,bestD,best)){any=true;bestD=claim.distance;best=id;chosen=&claim;}}
        if(!chosen)continue;
        plan.following[c]=best;
        for(auto& w:chosen->poses){
#ifndef MUTANT_GROUPMULES_OWN
            if(own.count(w.key))continue;   // a MULE this game says itself (it stands in another cell here)
#endif
            auto it=keyed.find(w.key);
            if(it==keyed.end()||better(bestD,best,it->second.d,it->second.id))keyed[w.key]=Pick{bestD,best,pose(w)};}}
    for(auto& [k,p]:keyed)plan.follow.push_back(p.pose);
    return plan;
}
void Herd::set(uint64_t key,const std::array<double,3>& at,bool standing){auto& m=mules_[key];m.at=at;m.standing=standing;m.to.reset();}
std::vector<enemies::Mule> Herd::mules() const {
    std::vector<enemies::Mule> out;
    for(auto& [key,one]:mules_){
        enemies::Mule m;m.address=0x10000+key*0x1000;m.id=uint32_t(key);std::memcpy(m.uuid.data(),&key,8);
        m.state=one.standing?1:4;m.flags=one.standing?0:(uint32_t(enemies::Fainted)<<19);m.lod=2;m.position=one.at;m.rotation={1,0,0,0,1,0,0,0,1};
        out.push_back(m);}
    return out;
}
bool Herd::steer(uint64_t key,const std::array<double,3>& to){auto it=mules_.find(key);if(it==mules_.end()||!it->second.standing)return false;it->second.to=to;++steers;return true;}
bool Herd::teleport(uint64_t key,const std::array<double,3>& to){auto it=mules_.find(key);if(it==mules_.end())return false;it->second.at=to;it->second.to.reset();++teleports;return true;}
void Herd::walk(uint64_t now){
    double dt=walked_&&now>walked_?double(now-walked_)/1000.:0;walked_=now;
    for(auto& [key,m]:mules_){
        if(!m.to||!m.standing)continue;
        double d=std::hypot((*m.to)[0]-m.at[0],(*m.to)[1]-m.at[1],(*m.to)[2]-m.at[2]),step=WalkMps*dt;
        if(d<=step){m.at=*m.to;m.to.reset();continue;}
        for(int i=0;i<3;++i)m.at[size_t(i)]+=((*m.to)[size_t(i)]-m.at[size_t(i)])*step/d;}
}
std::optional<std::array<double,3>> Herd::at(uint64_t key) const {auto it=mules_.find(key);if(it==mules_.end())return std::nullopt;return it->second.at;}
}
