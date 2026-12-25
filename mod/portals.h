#pragma once
// Two places that are one (jobs: Strandbox "Forces", a portal): whoever goes through the one comes out of the one it leads to, with the speed they had, the way that one faces. So a fall into
// one that lies on the ground is a shot out of one that stands in a wall. Pure: where somebody was a moment ago and is now says whether they went through; mod_runtime_portals.cpp puts them there.
// Axes: the game's (x and y on the ground, z up), metres, seconds, degrees clockwise from +y.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>
namespace mod::portals {
using Vec3=std::array<double,3>;
struct Portal { std::string id;Vec3 at{};double radius=3,yaw=0,tilt=0,quick=1;int to=-1; };   // at: its middle; tilt: how far its front looks up, 0 a ring that stands, 90 one that lies; quick: so many times the speed one had; to: which of them it leads to, -1 none (it is shut)
constexpr double LeastOut=3,ClearM=.7,JumpM=60,StepM=.6;                      // nobody comes out slower than this, and nearer to it; a longer way than this in one step was no way through anything; so far may one that lies be under his feet when he steps in
struct Frame { Vec3 ahead{},side{},top{}; };                          // out of its front, to its right as one looks out of it, up along it
inline double dot(const Vec3& a,const Vec3& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline Frame frame(const Portal& p){
    const double a=p.yaw*3.14159265358979/180,t=std::clamp(p.tilt,-90.,90.)*3.14159265358979/180,s=std::sin(a),c=std::cos(a),u=std::sin(t),l=std::cos(t);
    return {{s*l,c*l,u},{c,-s,0},{-s*u,-c*u,l}};}
// What looks this way before one, looks that way behind the other: half a turn about its own upright.
inline Vec3 across(const Frame& a,const Frame& b,const Vec3& v,double wide=1){
    const double n=-dot(v,a.ahead),r=-dot(v,a.side)*wide,u=dot(v,a.top)*wide;return {b.ahead[0]*n+b.side[0]*r+b.top[0]*u,b.ahead[1]*n+b.side[1]*r+b.top[1]*u,b.ahead[2]*n+b.side[2]*r+b.top[2]*u};}
// A way nobody goes by himself in that time: something else put him there (back at a checkpoint, set down beside a friend), so it led through nothing. fast: how quick he has been, m/s. A picture
// that took long is told a moment later than what moved in it, so no way counts as shorter than two or three of them.
inline bool carried(const Vec3& was,const Vec3& is,double seconds,double fast){
#ifndef MUTANT_PORTALS_CARRIED
    return std::hypot(is[0]-was[0],is[1]-was[1],is[2]-was[2])>3+(2*fast+60)*std::max(seconds,.05);
#else
    (void)was;(void)is;(void)seconds;(void)fast;return false;
#endif
}
struct Passed { size_t in=0,out=0;Vec3 at{},speed{};double yaw=0;Frame from,to; };   // at: his middle on the other side; yaw: the way he faces there
// Whether the way from `was` to `is` (the middle of somebody, or of a vehicle) led through one, and where to. faces: the way he looks now, degrees. half: how far his feet are under his middle, and
// his head over it: what lies on the ground or hangs over him is touched with those first, and whoever steps over the rim of one that lies falls in.
inline std::optional<Passed> through(const std::vector<Portal>& all,const Vec3& was,const Vec3& is,const Vec3& speed,double faces,double half=0){
    if(std::hypot(is[0]-was[0],is[1]-was[1],is[2]-was[2])>JumpM)return std::nullopt;
    std::optional<Passed> best;double first=2;
    for(size_t i=0;i<all.size();++i){const auto& p=all[i];if(p.to<0||size_t(p.to)>=all.size()||size_t(p.to)==i)continue;
        const auto f=frame(p);const Vec3 a{was[0]-p.at[0],was[1]-p.at[1],was[2]-p.at[2]},b{is[0]-p.at[0],is[1]-p.at[1],is[2]-p.at[2]};const double x=dot(a,f.ahead),y=dot(b,f.ahead);
#ifndef MUTANT_PORTALS_FEET
        const double reach=half*std::fabs(f.ahead[2]);
#else
        const double reach=0;
#endif
        const auto off=[&](const Vec3& v){return std::hypot(dot(v,f.side),dot(v,f.top));};   // from its middle, in the ring
        double way=0,u=1;                                              // way: 1 into its front, -1 into its back; 0 not at all
        if(x>reach&&y<=reach){way=1;u=(x-reach)/(x-y);}else if(x<=-reach&&y>-reach){way=-1;u=(x+reach)/(x-y);}
        if(way&&off({a[0]+(b[0]-a[0])*u,a[1]+(b[1]-a[1])*u,a[2]+(b[2]-a[2])*u})>p.radius)way=0;
#ifndef MUTANT_PORTALS_RIM
        if(const double up=f.ahead[2]>0?y:-y;!way&&half>0&&std::fabs(f.ahead[2])>.7&&up>=0&&up<=reach+StepM&&off(a)>p.radius&&off(b)<=p.radius){way=f.ahead[2]>0?1:-1;u=1;}
#endif
        if(way==0||u>=first)continue;
        const auto& q=all[size_t(p.to)];const auto g=frame(q);Passed o;o.in=i;o.out=size_t(p.to);o.from=f;o.to=g;first=u;
        auto rest=across(f,g,b,q.radius/std::max(.1,p.radius));const double far=dot(rest,g.ahead)*way;   // out of its front, or its back for whoever went into the back of the first
        if(far<ClearM)for(size_t k=0;k<3;++k)rest[k]+=g.ahead[k]*way*(ClearM-far);
        for(size_t k=0;k<3;++k)o.at[k]=q.at[k]+rest[k];
        o.speed=across(f,g,speed);for(double& v:o.speed)v*=p.quick;
        if(const double out=dot(o.speed,g.ahead)*way;out<LeastOut)for(size_t k=0;k<3;++k)o.speed[k]+=g.ahead[k]*way*(LeastOut-out);
        const double r=faces*3.14159265358979/180;const auto look=across(f,g,{std::sin(r),std::cos(r),0});
        // The way he looked, seen through both; where that is up or down, the way he is thrown, and else the way it faces.
        const Vec3& h=std::hypot(look[0],look[1])>.5?look:std::hypot(o.speed[0],o.speed[1])>1?o.speed:g.ahead;o.yaw=std::hypot(h[0],h[1])>1e-6?std::atan2(h[0],h[1])*180/3.14159265358979:q.yaw;best=o;}
    return best;}
// The same for what has a body of its own: the rows of it (right, forward, up) on the other side.
inline std::array<double,9> turned(const Passed& p,const std::array<double,9>& rows){
    std::array<double,9> o{};for(size_t r=0;r<3;++r){const auto v=across(p.from,p.to,{rows[3*r],rows[3*r+1],rows[3*r+2]});for(size_t k=0;k<3;++k)o[3*r+k]=v[k];}
    return o;}
}
