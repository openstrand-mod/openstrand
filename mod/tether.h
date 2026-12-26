#pragma once
// Tied together (jobs: what everyone can do, `powers.tied`): those of a run are on one rope in the order of their numbers, so many metres from one to the next. Whoever falls hangs from the one before or
// after him who stands, and climbs up again; whoever walks off is pulled back. Every game moves its own Sam only (leap.h Tie) and goes by where it sees the others. Pure.
// Axes: the game's (x and y on the ground, z up), metres.
#include "forcekinds.h"
#include "leap.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>
namespace mod::tether {
using field::Vec3;
constexpr double Hand=1.0;                                    // where the rope is tied: so high over his feet
constexpr double Lost=25;                                    // further away than its length and so much more it is no rope any more: a load, a journey, a lift
struct One { uint64_t id=0;Vec3 at{};bool stands=false,seated=false; };   // stands: there is ground under his feet; seated: he drives or rides, and is on no rope meanwhile
inline double apart(const Vec3& a,const Vec3& b){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
// Everyone in the order they are tied in.
inline std::vector<One> line(std::vector<One> all){all.erase(std::remove_if(all.begin(),all.end(),[](const One& o){return o.seated;}),all.end());std::sort(all.begin(),all.end(),[](const One& a,const One& b){return a.id<b.id;});return all;}
inline bool tied(const One& a,const One& b,double metres){return apart(a.at,b.at)<=metres+Lost;}
// The one who holds him now: a neighbour who stands, or who hangs himself from somebody who does, and of two the one the rope is tighter to. Not one who only hangs from him.
inline std::optional<leap::Tie> holds(const std::vector<One>& all,uint64_t me,double metres){
    const auto i=std::find_if(all.begin(),all.end(),[&](const One& o){return o.id==me;});if(i==all.end()||metres<=0)return std::nullopt;
    const long n=long(all.size()),at=i-all.begin();std::optional<leap::Tie> best;double most=-1;
    for(int side:{-1,1}){
        const long j=at+side;if(j<0||j>=n||!tied(all[size_t(at)],all[size_t(j)],metres))continue;
        bool firm=false;for(long k=j;k>=0&&k<n;k+=side){   // away from him along the rope: somebody who stands, before a length that is slack
            if(all[size_t(k)].stands){firm=true;break;}
            const long next=k+side;if(next<0||next>=n)break;
            const auto &a=all[size_t(k)],&b=all[size_t(next)];if(!tied(a,b,metres)||apart(a.at,b.at)<metres*.6)break;}
        if(!firm)continue;
        const double d=apart(all[size_t(at)].at,all[size_t(j)].at);if(d>most){most=d;const auto& q=all[size_t(j)].at;best=leap::Tie{{q[0],q[1],q[2]+Hand},metres};}}
    return best;}
// Over an edge: whoever fell off something hangs from its edge, right before the place he stood on last, and not from inside of what is over him. `blocked`: something solid is between the two points.
// (Asked again for as long as nothing is: in the first moment he is still beside the edge and sees over it. The rope may have been all out as he stood there, and a little more: live ps47.)
constexpr double Out=1.1,Least=2.5,More=3;                    // so far before that place; so much rope he has left at the least; and so much further than it is long he may have stood
inline leap::Tie bent(const leap::Tie& t,const Vec3& stood,const Vec3& me,const std::function<bool(const Vec3&,const Vec3&)>& blocked){
    const Vec3 hand{me[0],me[1],me[2]+Hand};if(!blocked||apart(stood,t.to)>t.metres+More||!blocked(t.to,hand))return t;
    double x=me[0]-stood[0],y=me[1]-stood[1],l=std::hypot(x,y);if(l<.05){x=stood[0]-t.to[0];y=stood[1]-t.to[1];l=std::hypot(x,y);}if(l<.05)return t;
    leap::Tie b;b.to={stood[0]+x/l*Out,stood[1]+y/l*Out,stood[2]+Hand};b.metres=std::max(Least,t.metres-apart(stood,t.to));b.onto=stood;return b;}
// The rope as it is seen: straight when it is tight, else it hangs through, and lies on the ground where that is higher (`ground`: under each of its points, from outside).
constexpr size_t Points=9;
inline std::vector<Vec3> drawn(const Vec3& a,const Vec3& b,double metres){
    std::vector<Vec3> v;const double d=apart(a,b),slack=std::max(0.,metres-d),deep=std::min(metres*.45,std::sqrt(std::max(0.,slack*std::max(d,1.)*3/8)));
    for(size_t i=0;i<Points;++i){const double t=double(i)/(Points-1);v.push_back({a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t,a[2]+(b[2]-a[2])*t-4*deep*t*(1-t)});}
    return v;}
}
