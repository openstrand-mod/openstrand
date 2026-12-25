#pragma once
// Shoving (jobs: what everyone can do): whoever stands close before him flies a few metres, unhurt. His game says whom he meant (jobs.h EventKind::Shove), theirs throws them (leap.h). Pure.
// Axes: the game's (x and y on the ground, z up), metres, degrees clockwise from +y.
#include "field.h"
#include <cstdint>
#include <utility>
#include <vector>
namespace mod::shove {
using field::Vec3;
constexpr double ReachM=3.4,WideDeg=65,HighM=2.4,SlackM=5,Steep=36;constexpr uint64_t EveryMs=900;   // so far before him, to each side of where he looks, over and under him; how much further it may look in the other's game, who has gone on meanwhile; how steeply they fly; so soon again
// Whom he gets: everybody close before him, whoever stands right in him too.
inline std::vector<uint64_t> before(const Vec3& me,double yaw,const std::vector<std::pair<uint64_t,Vec3>>& others){
    std::vector<uint64_t> v;const auto h=field::heading(yaw,0);
    for(auto& [id,p]:others){const double x=p[0]-me[0],y=p[1]-me[1],d=std::hypot(x,y);if(d>ReachM||std::fabs(p[2]-me[2])>HighM)continue;if(d<.6||(x*h[0]+y*h[1])/d>=std::cos(WideDeg*3.14159265358979/180))v.push_back(id);}
    return v;}
// The other game: is whoever shoved him near enough for it, and which way does he go? Away from them; the way they look when they stand in him.
inline bool near(const Vec3& me,const Vec3& them){return std::hypot(me[0]-them[0],me[1]-them[1])<=ReachM+SlackM&&std::fabs(me[2]-them[2])<=HighM+SlackM;}
inline Vec3 thrown(const Vec3& me,const Vec3& them,double metres){
    double x=me[0]-them[0],y=me[1]-them[1];const double d=std::hypot(x,y);if(d<.05){x=0;y=1;}else{x/=d;y/=d;}
    const double v=field::throwSpeed(metres,Steep,1),c=std::cos(Steep*3.14159265358979/180),s=std::sin(Steep*3.14159265358979/180);return {x*c*v,y*c*v,s*v};}
// Where a strand holds, as somebody else's game hears it: the way from him to there, in one number; none: 0xffff. How far it is their game sees for itself.
constexpr uint16_t NoStrand=0xffff;
inline uint16_t strandWord(const Vec3& from,const Vec3& to){
    const double x=to[0]-from[0],y=to[1]-from[1],z=to[2]-from[2];double yaw=std::atan2(x,y)*180/3.14159265358979;if(yaw<0)yaw+=360;const double up=std::atan2(z,std::hypot(x,y))*180/3.14159265358979;
    return uint16_t(std::min(359l,std::lround(yaw)%360)*181+std::clamp(std::lround(up)+90,0l,180l));}                                  // 360 x 181 = 65160: a degree each way
inline std::pair<double,double> strandWay(uint16_t w){return {double(w/181),double(w%181)-90};}                                       // yaw, and up; degrees
}
