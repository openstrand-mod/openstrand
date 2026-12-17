#include "spotcheck.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace mod::spotcheck {
namespace {
constexpr double Pi=3.14159265358979323846;
bool finite(const Vec3& v){return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]);}
double dist(const Vec3& a,const Vec3& b){return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));}
std::string metres(double m){char b[32];std::snprintf(b,sizeof b,"%.2f",m);return b;}
// The nearest hit's distance from `from` (nullopt: no hit).
std::optional<double> first(const std::vector<groundz::Hit>& hits,const Vec3& from){
    if(const auto h=groundz::nearest(hits,from))return dist(h->at,from);
    return std::nullopt;
}
}
const char* name(Verdict v){
    switch(v){case Verdict::Clear:return "clear";case Verdict::Underground:return "underground";case Verdict::Inside:return "inside";
              case Verdict::NoGround:return "noground";default:return "unknown";}
}
Spot classify(const groundz::RayCast& cast,const Vec3& p,uint32_t layer){
    Spot s;
    if(!cast){s.why="no ray query";return s;}
    if(!finite(p)){s.why="not a point";return s;}
    // The column: what is over the point, and whether anything is at its own height.
    const Vec3 top{p[0],p[1],p[2]+TopM},bottom{p[0],p[1],p[2]-DownM};
    const auto v=cast(top,bottom,layer);
    if(!v){s.why="the ray query did not run";return s;}
    std::optional<double> highest;
    for(const auto& h:*v){
        const double z=h.at[2];if(!std::isfinite(z)||z>top[2]+0.01)continue;
        if(!highest||z>*highest)highest=z;
#ifndef MUTANT_SPOTCHECK_SUPPORT_ANY
        if(z>=p[2]-SupportBelowM&&z<=p[2]+UnderM)s.support=true;
#else
        s.support=true;
#endif
    }
    if(!highest){s.verdict=Verdict::NoGround;s.why="nothing under the point within "+metres(DownM)+" m";return s;}
    s.above=std::max(0.0,*highest-p[2]);
    if(*highest>p[2]+UnderM){
        if(!s.support){s.verdict=Verdict::Underground;s.why="the ground is "+metres(s.above)+" m over the point";return s;}
        // Something over a point that has ground under it: a roof, or the point is inside a body (nothing seen going up:
        // the query reports no hit from inside a shape).
        const Vec3 from{p[0],p[1],p[2]+0.1},to{p[0],p[1],*highest-0.05};
        if(to[2]>from[2])if(const auto up=cast(from,to,layer)){
#ifndef MUTANT_SPOTCHECK_UP_IGNORED
            const auto d=first(*up,from);
#else
            const std::optional<double> d=*highest-from[2];
#endif
            if(!d){s.verdict=Verdict::Inside;s.why="inside a body whose top is "+metres(s.above)+" m over the point";return s;}
            s.roof=*d+0.1;
            if(s.roof<=RoofM){s.verdict=Verdict::Inside;s.why="a roof "+metres(s.roof)+" m over the point";return s;}}
    }
    // Walls around the chest: most directions closed within CloseM.
    const Vec3 c{p[0],p[1],p[2]+ChestM};
#ifndef MUTANT_SPOTCHECK_ANY_CLOSED
    constexpr int need=ClosedOf;
#else
    constexpr int need=1;
#endif
    for(int i=0;i<Dirs;++i){
        const double a=2*Pi*i/Dirs;const Vec3 out{c[0]+OutM*std::cos(a),c[1]+OutM*std::sin(a),c[2]};
        const auto o=cast(c,out,layer);if(!o)continue;
        ++s.asked;
        if(const auto d=first(*o,c);d&&*d<=CloseM)++s.closed;
        if(s.closed>=need){s.verdict=Verdict::Inside;s.why=std::to_string(s.closed)+" of "+std::to_string(Dirs)+" directions closed within "+metres(CloseM)+" m at chest height";return s;}
        if(s.asked-s.closed>Dirs-need)break;   // enough open ways out: not inside
    }
    if(!s.asked){s.why="the ray query did not run";return s;}
    s.verdict=Verdict::Clear;s.why=s.closed?std::to_string(s.closed)+" of "+std::to_string(Dirs)+" directions closed":"open";
    return s;
}
std::vector<Vec3> candidates(const Vec3& p){
    std::vector<Vec3> out;
#ifndef MUTANT_SPOTCHECK_NUDGE_FARTHEST
    for(size_t r=0;r<Rings.size();++r){
#else
    for(size_t r=Rings.size();r-->0;){
#endif
        const double turn=(r%2)?Pi/NudgeDirs:0;
        for(int k=0;k<NudgeDirs;++k){const double a=turn+2*Pi*k/NudgeDirs;out.push_back({p[0]+Rings[r]*std::cos(a),p[1]+Rings[r]*std::sin(a),p[2]});}}
    return out;
}
Nudge nudge(const groundz::RayCast& cast,const Vec3& p,uint32_t layer){
    Nudge n;n.at=p;n.spot=classify(cast,p,layer);n.after=n.spot;
    if(n.spot.verdict==Verdict::Clear||n.spot.verdict==Verdict::Unknown)return n;
    auto ground=[&](const Vec3& c,double up)->std::optional<Vec3>{
        const Vec3 from{c[0],c[1],p[2]+up},to{c[0],c[1],p[2]-StepM};
        const auto hits=cast(from,to,layer);if(!hits)return std::nullopt;
        std::vector<Vec3> places;for(const auto& h:*hits)places.push_back(h.at);
        const auto z=groundz::highest(places,from[2]);if(!z)return std::nullopt;
        return Vec3{c[0],c[1],*z};};
    // Ring by ring (the own column first when under the ground); in a ring the Clear point level with P (within LevelM: not
    // on top of the rock next door) with the fewest closed directions.
    std::vector<std::vector<Vec3>> rings;
    if(n.spot.verdict==Verdict::Underground)rings.push_back({p});
    const auto all=candidates(p);
    for(size_t i=0;i<all.size();i+=NudgeDirs)rings.emplace_back(all.begin()+long(i),all.begin()+long(std::min(all.size(),i+NudgeDirs)));
    for(const auto& ring:rings){
        std::optional<Vec3> best;Spot bestSpot;int bestKey=0;
        for(const auto& c:ring){
            const bool own=c[0]==p[0]&&c[1]==p[1];
            const auto g=ground(c,own?std::max(StepM,n.spot.above+0.05):StepM);if(!g)continue;
            ++n.tried;
#ifndef MUTANT_SPOTCHECK_NUDGE_UNJUDGED
            const Spot s=classify(cast,*g,layer);
            if(s.verdict!=Verdict::Clear)continue;
#else
            Spot s;s.verdict=Verdict::Clear;
#endif
#ifndef MUTANT_SPOTCHECK_NUDGE_ONTOP
            const int key=(std::fabs((*g)[2]-p[2])>LevelM?100:0)+s.closed;
#else
            const int key=s.closed;
#endif
            if(!best||key<bestKey){best=*g;bestSpot=s;bestKey=key;}}
        if(best){n.at=*best;n.moved=true;n.metres=std::hypot((*best)[0]-p[0],(*best)[1]-p[1]);n.after=bestSpot;return n;}}
    return n;
}
std::optional<std::vector<Vec3>> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::string verb;in>>verb;if(verb!="spotcheck"||stamp.empty())return std::nullopt;
    std::string rest;std::getline(in,rest);
    const auto end=rest.rfind(stamp);if(end==std::string::npos||rest.find_first_not_of(" \t",end+stamp.size())!=std::string::npos)return std::nullopt;
    rest=rest.substr(0,end);
    std::vector<Vec3> out;std::stringstream points(rest);std::string one;
    while(std::getline(points,one,';')){
        std::istringstream q(one);std::vector<std::string> w;for(std::string t;q>>t;)w.push_back(t);
        if(w.empty())continue;
        if(w.size()!=3)return std::nullopt;
        Vec3 v{};
        for(size_t i=0;i<3;++i){char* e=nullptr;const double d=std::strtod(w[i].c_str(),&e);if(!e||*e||!std::isfinite(d)||std::fabs(d)>groundz::Limit)return std::nullopt;v[i]=d;}
        out.push_back(v);
        if(out.size()>32)return std::nullopt;}
    if(out.empty())return std::nullopt;
    return out;
}
std::string row(const Vec3& p,const Nudge& n){
    char b[512];
    std::snprintf(b,sizeof b,"SPOTCHECK %.2f %.2f %.2f verdict %s above %.2f support %d closed %d/%d roof %.2f nudged %.2f %.2f %.2f moved %.2f after %s tried %d why ",
                  p[0],p[1],p[2],name(n.spot.verdict),n.spot.above,n.spot.support?1:0,n.spot.closed,n.spot.asked,n.spot.roof,
                  n.at[0],n.at[1],n.at[2],n.metres,name(n.after.verdict),n.tried);
    return b+n.spot.why;
}
std::string warning(const Vec3& p,const Nudge& n){
    if(n.spot.verdict==Verdict::Clear||n.spot.verdict==Verdict::Unknown)return {};
    char b[256];
    if(n.moved)std::snprintf(b,sizeof b,"%.2f %.2f %.2f is %s (%s): moved %.2f m to %.2f %.2f %.2f",p[0],p[1],p[2],name(n.spot.verdict),n.spot.why.c_str(),n.metres,n.at[0],n.at[1],n.at[2]);
    else std::snprintf(b,sizeof b,"%.2f %.2f %.2f is %s (%s): no clear point within %.1f m, kept",p[0],p[1],p[2],name(n.spot.verdict),n.spot.why.c_str(),NudgeMaxM);
    return b;
}
}
