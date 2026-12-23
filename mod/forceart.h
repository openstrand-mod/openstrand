#pragma once
// How a force (forcekinds.h) is drawn, in the Strandbox and while its job is played: a pad's flight to the place where it comes down on this
// ground, a wind's way, a well's and a repulsor's arrows in and out, rising air. And a job's forces as places that pull (field.h). Header-only.
#include "field.h"
#include "jobs.h"
#include "overlay.h"
#include <functional>
namespace mod::forceart {
using overlay::Vec3;using Ground=std::function<double(double,double,double)>;
struct Look { forcekinds::Id kind;Vec3 at{};double radius=1,strength=0,yaw=0,tilt=0; };
// Where a well's middle hangs: over the ground, so that whoever it holds is not pressed into it.
inline double middle(forcekinds::Id k,double radius){return k==forcekinds::Id::Well?std::clamp(radius*.25,3.,40.):0;}
inline std::vector<Vec3> flight(const Look& f,const Ground& ground,unsigned most=80){
    const auto a=field::heading(f.yaw,f.tilt);const double v=field::throwSpeed(f.strength,f.tilt,1);std::vector<Vec3> q;Vec3 at{f.at[0],f.at[1],f.at[2]+.3},u{a[0]*v,a[1]*v,a[2]*v};const double dt=std::max(.08,u[2]/field::G/12);
    for(unsigned k=0;k<most;++k){q.push_back(at);
        for(size_t n=0;n<3;++n)at[n]+=u[n]*dt;
        u[2]-=field::G*dt;if(u[2]>=0)continue;
        const double z=ground?ground(at[0],at[1],at[2]):f.at[2];if(at[2]<=z){at[2]=z;q.push_back(at);break;}}
    return q;}
inline void draw(overlay::Scene& s,const Look& f,uint32_t colour,float width,const Ground& ground){
    const auto& p=f.at;const double r=std::max(1.,f.radius);using I=forcekinds::Id;
    auto line=[&](std::vector<Vec3> q,bool arrow){overlay::Line l;l.color=colour;l.width=width;l.flows=true;l.arrow=arrow;l.points=std::move(q);s.lines.push_back(std::move(l));};
    switch(f.kind){
    case I::Pad:{auto q=flight(f,ground);overlay::Ring e;e.at=q.back();e.radius=float(std::max(2.,r));e.color=(colour&0xffffff)|0xB0000000;e.width=2.5f;s.rings.push_back(e);line(std::move(q),true);break;}
    case I::Wind:{const auto h=field::heading(f.yaw,0);for(double k:{-.5,0.,.5}){const Vec3 m{p[0]+h[1]*r*k,p[1]-h[0]*r*k,p[2]+1.2};const double l=r*std::sqrt(1-k*k)*.85;line({{m[0]-h[0]*l,m[1]-h[1]*l,m[2]},{m[0]+h[0]*l,m[1]+h[1]*l,m[2]}},true);}break;}
    case I::Lift:for(int k=0;k<5;++k){const double a=k*1.2566,d=k?r*.6:0;const Vec3 m{p[0]+std::sin(a)*d,p[1]+std::cos(a)*d,p[2]+.3};line({m,{m[0],m[1],m[2]+std::clamp(f.strength*1.2,4.,24.)}},false);}break;
    case I::Well:case I::Burst:{const double up=middle(f.kind,r);for(int k=0;k<6;++k){const double a=k*1.0472;const Vec3 out{p[0]+std::sin(a)*r*.92,p[1]+std::cos(a)*r*.92,p[2]+1},in{p[0]+std::sin(a)*r*.2,p[1]+std::cos(a)*r*.2,p[2]+1+up*.8};if(f.kind==I::Well)line({out,in},true);else line({in,out},true);}break;}
    case I::Light:case I::Heavy:for(int k=0;k<4;++k){const double a=k*1.5708+.6,d=r*.5;const Vec3 low{p[0]+std::sin(a)*d,p[1]+std::cos(a)*d,p[2]+.4},high{low[0],low[1],low[2]+3};if(f.kind==I::Light)line({low,high},false);else line({high,low},false);}break;}}
inline Look look(const jobs::Object& o){Look l;const auto* k=forcekinds::find(o.force);l.kind=k?k->id:forcekinds::Id::Light;l.at={o.spawn.at.x,o.spawn.at.z,o.spawn.at.y};l.radius=o.spawn.spread;l.strength=o.strength;l.yaw=o.yaw;l.tilt=o.tilt;return l;}
inline std::vector<field::Field> fields(const jobs::Job& j){
    std::vector<field::Field> v;for(auto& o:j.objects){if(o.force.empty())continue;const auto l=look(o);field::Field f;f.kind=l.kind;f.at=l.at;f.at[2]+=middle(l.kind,l.radius);f.radius=l.radius;f.strength=l.strength;f.yaw=l.yaw;f.tilt=l.tilt;v.push_back(f);}
    return v;}
}
