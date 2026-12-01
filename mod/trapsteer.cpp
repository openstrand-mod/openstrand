#include "trapsteer.h"
#include <algorithm>
#include <cmath>
#include <set>
namespace mod::trapsteer {
std::vector<bc::SteerGroup> Owner::say(const std::vector<Member>& members,uint64_t now,size_t room){
    std::vector<const Member*> order;
    for(const auto& m:members)if(isTrapKey(m.key)||isWorldKey(m.key)||isBtKey(m.key))order.push_back(&m);
    // The oldest said first (never said: first of all), then by key: every member gets its turn.
    auto last=[&](const Member* m){auto it=said_.find(m->key);return it==said_.end()?uint64_t(0):it->second;};
#ifndef MUTANT_TRAPSTEER_NO_TURNS
    std::stable_sort(order.begin(),order.end(),[&](const Member* a,const Member* b){const auto x=last(a),y=last(b);return x!=y?x<y:a->key<b->key;});
#else
    std::stable_sort(order.begin(),order.end(),[&](const Member* a,const Member* b){return a->key<b->key;});   // the mutant: the same first ones every time
#endif
    std::map<std::pair<int32_t,int32_t>,std::vector<bc::SteerPose>> cells;size_t n=0;
    for(const Member* m:order){
        if(n>=room)break;
        const auto c=bc::steerCell(m->at);const std::pair<int32_t,int32_t> cell{c[0],c[1]};
        if(!cells.count(cell)&&cells.size()>=bc::SteerGroupsMax)continue;
        bc::SteerPose p;p.key=m->key;p.position=m->at;p.heading=std::remainder(m->heading,2*3.14159265358979323846);p.flags=uint8_t(m->flags&bc::SteerFlagMask);
        if(!bc::detail::steerPoseValid(p))continue;
        cells[cell].push_back(p);said_[m->key]=now;++n;}
    std::vector<bc::SteerGroup> out;
    for(auto& [cell,poses]:cells){   // the wire's order: cells by x then y, keys increasing in a cell
        bc::SteerGroup g;g.x=cell.first;g.y=cell.second;g.distance=0;
        std::sort(poses.begin(),poses.end(),[](const bc::SteerPose& a,const bc::SteerPose& b){return a.key<b.key;});
        g.poses=poses;out.push_back(g);}
    return out;
}
void Mirror::heard(const bc::SteerNews& n,uint64_t now){
    for(const auto& g:n.groups)for(const auto& p:g.poses){
        if(!isTrapKey(p.key)&&!isWorldKey(p.key)&&!isBtKey(p.key))continue;
        const uint64_t key=authority::bare(p.key);
        auto o=owners_.find(trapOf(key));std::optional<uint64_t> from;if(o!=owners_.end())from=o->second;
#ifndef MUTANT_TRAPSTEER_MEMBER_IGNORED
        if(auto a=members_.find(key);a!=members_.end())from=a->second;   // the member's own authority first
#endif
#ifndef MUTANT_TRAPSTEER_ANY_SOURCE
        if(!from||*from!=n.source){++dropped;continue;}   // one game owns a member: nobody else moves it
#else
        (void)from;
#endif
        Member m;m.key=key;m.at=p.position;m.heading=p.heading;m.flags=p.flags;
        auto& s=seen_[key];
        if(s.at&&now>s.at){s.before=s.last;s.beforeAt=s.at;s.two=true;}
        s.last=m;s.at=now;}
}
std::optional<Member> Mirror::where(uint64_t key,uint64_t now) const {
    auto it=seen_.find(key);if(it==seen_.end())return std::nullopt;
    const auto& s=it->second;
#ifndef MUTANT_TRAPSTEER_STALE_MOVES
    if(now>s.at+StaleMs)return std::nullopt;
#endif
    Member m=s.last;
    if(s.two&&s.at>s.beforeAt){   // carried forward by its speed (others.h's lead, capped)
        const double dt=double(s.at-s.beforeAt)/1000.0,ahead=double(std::min<uint64_t>(now>s.at?now-s.at:0,LeadMs))/1000.0;
        for(int i=0;i<2;++i)m.at[size_t(i)]+=(s.last.at[size_t(i)]-s.before.at[size_t(i)])/dt*ahead;}
    return m;
}
Move Mirror::plan(uint64_t key,const Vec3& here,uint64_t now,double walkM,double snapM) const {
    Move mv;const auto m=where(key,now);if(!m)return mv;
    mv.to=m->at;mv.error=std::hypot(here[0]-m->at[0],here[1]-m->at[1]);
#ifndef MUTANT_TRAPSTEER_NEVER_SNAP
    if(mv.error>snapM)mv.what=Do::Snap;else
#endif
    if(mv.error>walkM)mv.what=Do::Walk;
    return mv;
}
std::vector<bc::SteerGroup> with(std::vector<bc::SteerGroup> members,const std::vector<bc::SteerGroup>& more){
    size_t n=0;std::set<uint64_t> said;for(const auto& g:members)for(const auto& p:g.poses){++n;said.insert(p.key);}
    for(const auto& m:more){
        auto it=std::find_if(members.begin(),members.end(),[&](const bc::SteerGroup& g){return g.x==m.x&&g.y==m.y;});
        bc::SteerGroup g=m;g.poses.clear();
        if(it!=members.end())g.poses=it->poses;
#ifndef MUTANT_TRAPSTEER_WITH_CELLS
        else if(members.size()>=bc::SteerGroupsMax)continue;
#endif
        size_t added=0;
        for(const auto& p:m.poses){
#ifndef MUTANT_TRAPSTEER_WITH_POSES
            if(n>=bc::SteerPosesMax)break;
#endif
            if(!said.insert(p.key).second)continue;
            g.poses.push_back(p);++n;++added;}
        if(!added)continue;
        std::sort(g.poses.begin(),g.poses.end(),[](const bc::SteerPose& a,const bc::SteerPose& b){return a.key<b.key;});
        if(it!=members.end())*it=g;else members.push_back(g);}   // a shared cell: the holder's distance
#ifndef MUTANT_TRAPSTEER_WITH_ORDER
    std::sort(members.begin(),members.end(),[](const bc::SteerGroup& a,const bc::SteerGroup& b){return std::make_pair(a.x,a.y)<std::make_pair(b.x,b.y);});
#endif
    return members;
}
bc::SteerNews trapPart(const bc::SteerNews& n,bool trap,const std::function<bool(uint64_t)>& world){
    bc::SteerNews o;o.source=n.source;o.name=n.name;o.sequence=n.sequence;
    for(const auto& g:n.groups){bc::SteerGroup k=g;k.poses.clear();
        for(const auto& p:g.poses)
#ifndef MUTANT_TRAPSTEER_WORLD_LEAK
            if((isTrapKey(p.key)||(world&&(isWorldKey(p.key)||isBtKey(p.key))&&world(p.key)))==trap)
#else
            if(isTrapKey(p.key)==trap)   // the mutant: a tracked world MULE's pose goes to the MULEs' holders
#endif
                k.poses.push_back(p);
        if(!k.poses.empty())o.groups.push_back(k);}
    return o;
}
}
