#include "trapsteer.h"
#include <algorithm>
#include <cmath>
namespace mod::trapsteer {
std::vector<bc::SteerGroup> Owner::say(const std::vector<Member>& members,uint64_t now,size_t room){
    std::vector<const Member*> order;
    for(const auto& m:members)if(isTrapKey(m.key))order.push_back(&m);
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
        if(!isTrapKey(p.key))continue;
        auto o=owners_.find(trapOf(p.key));
#ifndef MUTANT_TRAPSTEER_ANY_SOURCE
        if(o==owners_.end()||o->second!=n.source){++dropped;continue;}   // one game owns a trap: nobody else moves it
#else
        (void)o;
#endif
        Member m;m.key=p.key;m.at=p.position;m.heading=p.heading;m.flags=p.flags;
        auto& s=seen_[p.key];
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
#ifndef MUTANT_TRAPSTEER_SNAP_EARLY
    if(mv.error>snapM)mv.what=Do::Snap;else
#else
    if(mv.error>walkM)mv.what=Do::Snap;else   // the mutant: put there where a walk would do
#endif
#endif
    if(mv.error>walkM)mv.what=Do::Walk;
    return mv;
}
Steer steerOf(const Move& mv,bool heard,const std::optional<Vec3>& own){
    Steer st;
    if(!heard){if(own){st.what=Do::Walk;st.to=*own;}return st;}
    st.synced=true;st.what=mv.what;st.to=mv.to;
#ifdef MUTANT_TRAPSTEER_OWN_WINS
    if(own&&mv.what==Do::Walk)st.to=*own;   // the mutant: its own porter's ring before the owner's place
#endif
#ifdef MUTANT_TRAPSTEER_IDLE_OWN
    if(own&&mv.what==Do::None){st.what=Do::Walk;st.to=*own;}   // the mutant: its own options steer it when it is there
#endif
    return st;
}
bool remakeLoop(const std::vector<Vec3>& points,const Vec3& to){
    if(points.empty())return true;
#ifdef MUTANT_TRAPSTEER_LOOP_KEPT
    return false;   // the mutant: the first loop kept, wherever it was made
#endif
    double x=0,y=0;for(const auto& p:points){x+=p[0];y+=p[1];}
    x/=double(points.size());y/=double(points.size());
    return std::hypot(x-to[0],y-to[1])>RecentreM;
}
bc::SteerNews trapPart(const bc::SteerNews& n,bool trap){
    bc::SteerNews o;o.source=n.source;o.name=n.name;o.sequence=n.sequence;
    for(const auto& g:n.groups){bc::SteerGroup k=g;k.poses.clear();
        for(const auto& p:g.poses)if(isTrapKey(p.key)==trap)k.poses.push_back(p);
        if(!k.poses.empty())o.groups.push_back(k);}
    return o;
}
}
