#pragma once
// A checkpoint that stands in the air: a ring to go through, on foot, with a leap or in a flying truck (jobs.h Checkpoint::gate). Going
// through is asked of the way between two samples, not of a place: at 400 m/s he is never near it when somebody looks.
// Header-only and pure: the game, the server and the launcher read jobs with it.
#include "route.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>
namespace mod::gate {
constexpr unsigned TiltMax=90,UpMax=2000,RadiusMin=3,RadiusDefault=12,UpDefault=30;
constexpr double Body=1;               // his middle over his feet: it is what goes through
constexpr double SpeedMost=1000,JumpFree=30;   // m/s, m: a way longer than this in the time was no flight but a teleport
// yaw: which way it is gone through (0 north, 90 east, as everything placed), tilt: how steeply that leads up, 90 a ring that lies flat;
// up: its middle over the checkpoint's place on the ground, metres. Either way through counts.
struct Gate {
    bool on=false;unsigned yaw=0,tilt=0,up=UpDefault;
    bool operator==(const Gate& o) const {return on==o.on&&(!on||(yaw==o.yaw&&tilt==o.tilt&&up==o.up));}
};
using route::Point;using Way=std::array<double,3>;   // x, y (up), z
inline Way way(const Gate& g){const double a=g.yaw*3.14159265358979/180,b=g.tilt*3.14159265358979/180;return {std::sin(a)*std::cos(b),std::sin(b),std::cos(a)*std::cos(b)};}
inline Point middle(const Point& at,const Gate& g){return g.on?Point{at.x,at.y+g.up,at.z}:at;}
inline double apart(const Point& a,const Point& b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z));}
// Whether the way from `from` to `to` (feet) led through it. slack: how much wider and thicker than drawn it counts, for a track whose
// places are rounded and for the server's few looks a second.
inline bool through(const Point& at,double radius,const Gate& g,Point from,Point to,uint64_t ms,double slack=0){
    if(!g.on||apart(from,to)>SpeedMost*double(ms)/1000+JumpFree)return false;
    from.y+=Body;to.y+=Body;const Point m=middle(at,g);const auto n=way(g);
    auto off=[&](const Point& p){return (p.x-m.x)*n[0]+(p.y-m.y)*n[1]+(p.z-m.z)*n[2];};
    const double a=off(from),b=off(to);double t=0;
    if((a>0&&b>0)||(a<0&&b<0)){if(std::min(std::fabs(a),std::fabs(b))>slack)return false;t=std::fabs(a)<=std::fabs(b)?0:1;}   // all of it on one side
    else t=a==b?0:a/(a-b);
    return apart({from.x+(to.x-from.x)*t,from.y+(to.y-from.y)*t,from.z+(to.z-from.z)*t},m)<=radius+slack;}
// Its ring, `n` places on it, `wider` than it is; y up.
inline std::vector<Point> ring(const Point& at,double radius,const Gate& g,unsigned n=48,double wider=0){
    const auto w=way(g);const Point m=middle(at,g);const double a=g.yaw*3.14159265358979/180;const Way side{std::cos(a),0,-std::sin(a)};   // level, and across the way through
    const Way top{side[1]*w[2]-side[2]*w[1],side[2]*w[0]-side[0]*w[2],side[0]*w[1]-side[1]*w[0]};std::vector<Point> q;const double r=radius+wider;
    for(unsigned i=0;i<n;++i){const double k=i*6.283185307179586/n,s=std::sin(k)*r,c=std::cos(k)*r;q.push_back({m.x+side[0]*s+top[0]*c,m.y+side[1]*s+top[1]*c,m.z+side[2]*s+top[2]*c});}
    return q;}
// Where a ring floats that is in the hand: this far before the eye the way it looks, nearer where the ground is, and standing on that. It is
// flown through the way he looks. look: a unit vector, y up; hit: how far the ground is that way; ground: its height under a place.
constexpr double Ahead=45;
struct Place { Point at;unsigned yaw=0,tilt=0,up=0; };
template<class Ground> Place ahead(const Point& eye,const Way& look,double far,std::optional<double> hit,double radius,const Ground& ground){
    const double d=hit?std::min(far,*hit):far;const Point m{eye.x+look[0]*d,eye.y+look[1]*d,eye.z+look[2]*d};const double low=ground(m.x,m.y,m.z);
    Place p;p.at={m.x,low,m.z};p.up=unsigned(std::clamp(std::lround(std::max(m.y-low,std::ceil(radius))),0L,long(UpMax)));
    const double steep=std::asin(std::clamp(look[1],-1.,1.))*57.29577951308232;p.tilt=std::fabs(steep)<12?0:unsigned(std::min<long>(TiltMax,std::lround(std::fabs(steep)/5)*5));
    const double turn=std::atan2(look[0],look[2])*57.29577951308232+(steep<0&&p.tilt?180:0);p.yaw=unsigned((std::lround(turn/5)*5%360+360)%360);return p;}
}
