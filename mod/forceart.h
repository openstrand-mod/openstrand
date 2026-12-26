#pragma once
// How a force (forcekinds.h) is drawn, in the Strandbox and while its job is played: a pad's flight to the place where it comes down on this
// ground, a wind's way, a well's and a repulsor's arrows in and out, rising air. And a job's forces as places that pull (field.h). Header-only.
#include "field.h"
#include "jobs.h"
#include "overlay.h"
#include "portals.h"
#include <functional>
#include <map>
#include <string>
namespace mod::forceart {
using overlay::Vec3;using Ground=std::function<double(double,double,double)>;
struct Look { forcekinds::Id kind;Vec3 at{};double radius=1,strength=0,yaw=0,tilt=0; };
// Where a well's middle hangs: over the ground, so that whoever it holds is not pressed into it.
inline double middle(forcekinds::Id k,double radius){return k==forcekinds::Id::Well?std::clamp(radius*.25,3.,40.):0;}
inline std::vector<Vec3> flight(const Look& f,const Ground& ground,unsigned most=80){
    const bool gun=f.kind==forcekinds::Id::Cannon;const double tilt=gun?std::clamp(f.tilt,field::BarrelLow,field::BarrelHigh):f.tilt;const auto a=field::heading(f.yaw,tilt);const double v=field::throwSpeed(f.strength,tilt,1);std::vector<Vec3> q;Vec3 at{f.at[0],f.at[1],f.at[2]+.3};
    if(gun){at[2]=f.at[2]+field::barrelLift(tilt);for(size_t n=0;n<3;++n)at[n]+=a[n]*field::BarrelHalf;}   // from its mouth
    Vec3 u{a[0]*v,a[1]*v,a[2]*v};const double dt=std::max(.08,u[2]/field::G/12);
    for(unsigned k=0;k<most;++k){q.push_back(at);
        for(size_t n=0;n<3;++n)at[n]+=u[n]*dt;
        u[2]-=field::G*dt;if(u[2]>=0)continue;
        const double z=ground?ground(at[0],at[1],at[2]):f.at[2];if(at[2]<=z){at[2]=z;q.push_back(at);break;}}
    return q;}
inline void draw(overlay::Scene& s,const Look& f,uint32_t colour,float width,const Ground& ground){
    const auto& p=f.at;const double r=std::max(1.,f.radius);using I=forcekinds::Id;
    auto line=[&](std::vector<Vec3> q,bool arrow){overlay::Line l;l.color=colour;l.width=width;l.flows=true;l.arrow=arrow;l.points=std::move(q);s.lines.push_back(std::move(l));};
    switch(f.kind){
    case I::Pad:case I::Cannon:{auto q=flight(f,ground);overlay::Ring e;e.at=q.back();e.radius=float(std::max(2.,r));e.color=(colour&0xffffff)|0xB0000000;e.width=2.5f;s.rings.push_back(e);line(std::move(q),true);break;}
    case I::Wind:{const auto h=field::heading(f.yaw,0);for(double k:{-.5,0.,.5}){const Vec3 m{p[0]+h[1]*r*k,p[1]-h[0]*r*k,p[2]+1.2};const double l=r*std::sqrt(1-k*k)*.85;line({{m[0]-h[0]*l,m[1]-h[1]*l,m[2]},{m[0]+h[0]*l,m[1]+h[1]*l,m[2]}},true);}break;}
    case I::Lift:for(int k=0;k<5;++k){const double a=k*1.2566,d=k?r*.6:0;const Vec3 m{p[0]+std::sin(a)*d,p[1]+std::cos(a)*d,p[2]+.3};line({m,{m[0],m[1],m[2]+std::clamp(f.strength*1.2,4.,24.)}},false);}break;
    case I::Well:case I::Burst:{const double up=middle(f.kind,r);for(int k=0;k<6;++k){const double a=k*1.0472;const Vec3 out{p[0]+std::sin(a)*r*.92,p[1]+std::cos(a)*r*.92,p[2]+1},in{p[0]+std::sin(a)*r*.2,p[1]+std::cos(a)*r*.2,p[2]+1+up*.8};if(f.kind==I::Well)line({out,in},true);else line({in,out},true);}break;}
    case I::Portal:break;                                                               // (portal, below)
    case I::Light:case I::Heavy:for(int k=0;k<4;++k){const double a=k*1.5708+.6,d=r*.5;const Vec3 low{p[0]+std::sin(a)*d,p[1]+std::cos(a)*d,p[2]+.4},high{low[0],low[1],low[2]+3};if(f.kind==I::Light)line({low,high},false);else line({high,low},false);}break;}}
// A gate: its rim, a fainter one around it, and a thread down to its place on the ground. `from`: whoever looks, an arrow leads through it away
// from him.
inline void gate(overlay::Scene& s,const route::Point& at,double radius,const gate::Gate& g,uint32_t colour,float width,const Vec3* from=nullptr){
    auto up=[](const route::Point& p){return Vec3{p.x,p.z,p.y};};const uint32_t faint=(colour&0xffffff)|0x70000000;
    auto rim=[&](double wider,uint32_t c,float w,bool flows){overlay::Line l;l.closed=true;l.color=c;l.width=w;l.flows=flows;for(auto& p:gate::ring(at,radius,g,radius<20?40:64,wider))l.points.push_back(up(p));s.lines.push_back(std::move(l));};
    rim(0,colour,width,false);rim(std::max(.5,radius*.07),faint,width*.6f,true);
    const auto m=gate::middle(at,g);const auto w=gate::way(g);const double low=m.y-radius*std::cos(g.tilt*3.14159265358979/180);
    if(low-at.y>1.5){overlay::Line l;l.color=(colour&0xffffff)|0x48000000;l.width=1.5f;const double lean=radius*std::sin(g.tilt*3.14159265358979/180),a=g.yaw*3.14159265358979/180;l.points={up({m.x+std::sin(a)*lean,low,m.z+std::cos(a)*lean}),up(at)};s.lines.push_back(std::move(l));}
    if(from){const double side=(m.x-(*from)[0])*w[0]+(m.y-(*from)[2])*w[1]+(m.z-(*from)[1])*w[2]<0?-1:1,half=std::clamp(radius*.45,2.,12.);overlay::Line l;l.color=colour;l.width=width;l.arrow=true;l.flows=true;
        l.points={up({m.x-w[0]*half*side,m.y-w[1]*half*side,m.z-w[2]*half*side}),up({m.x+w[0]*half*side,m.y+w[1]*half*side,m.z+w[2]*half*side})};s.lines.push_back(std::move(l));}}
// A portal: its rim, and what turns in it. Both ends of a pair have one colour, and every pair another; one that leads nowhere is grey and empty.
inline constexpr uint32_t PortalTints[]={0xffffb04a,0xff3c9dff,0xffff7ac8,0xff8ae06a,0xff5ad1ff,0xff7a6aff};constexpr uint32_t PortalShut=0xffb0a8a0;
inline void portal(overlay::Scene& s,const portals::Portal& p,uint32_t colour,float width){
    const auto f=portals::frame(p);const auto on=[&](double r,double a){const double x=std::sin(a)*r,y=std::cos(a)*r;return Vec3{p.at[0]+f.side[0]*x+f.top[0]*y,p.at[1]+f.side[1]*x+f.top[1]*y,p.at[2]+f.side[2]*x+f.top[2]*y};};
    const auto rim=[&](double r,uint32_t c,float w,bool flows){overlay::Line l;l.closed=true;l.color=c;l.width=w;l.flows=flows;const int n=p.radius<6?40:64;for(int i=0;i<n;++i)l.points.push_back(on(r,i*6.283185307179586/n));s.lines.push_back(std::move(l));};
    rim(p.radius,colour,width,false);rim(p.radius*1.06+.08,(colour&0xffffff)|0x60000000,width*.8f,true);if(p.to<0)return;
    for(double k:{.72,.45})rim(p.radius*k,(colour&0xffffff)|0x50000000,width*.5f,true);
    for(int arm=0;arm<6;++arm){overlay::Line l;l.color=(colour&0xffffff)|0xA0000000;l.width=width*.7f;l.flows=true;for(int i=0;i<=14;++i){const double u=i/14.;l.points.push_back(on(p.radius*(.96-.9*u),arm*1.0471975511965976+u*2.6));}s.lines.push_back(std::move(l));}}
// The portals of a job; with `tints` which colour each has. An editor's come with ids that may lead nowhere.
struct Doors { std::vector<portals::Portal> all;std::vector<uint32_t> tints; };
inline portals::Portal door(const std::string& id,const Vec3& ground,double radius,double yaw,double tilt,double lift,double percent){
    portals::Portal p;p.id=id;p.radius=std::max(1.,radius);p.yaw=yaw;p.tilt=std::clamp(tilt,-90.,90.);p.quick=percent/100;p.at=ground;p.at[2]+=lift*.1+.12+p.radius*std::cos(p.tilt*3.14159265358979/180);return p;}
inline void link(Doors& d,const std::vector<std::string>& to){
    std::map<std::string,int> at;for(size_t i=0;i<d.all.size();++i)at[d.all[i].id]=int(i);
    for(size_t i=0;i<d.all.size();++i){const auto k=at.find(i<to.size()?to[i]:std::string());d.all[i].to=k==at.end()||k->second==int(i)?-1:k->second;}
    d.tints.assign(d.all.size(),PortalShut);size_t pair=0;constexpr size_t N=sizeof PortalTints/sizeof *PortalTints;
    for(size_t i=0;i<d.all.size();++i){const int t=d.all[i].to;if(d.tints[i]!=PortalShut)continue;if(t>=0&&d.tints[size_t(t)]!=PortalShut){d.tints[i]=d.tints[size_t(t)];continue;}
        if(t>=0){d.tints[i]=d.tints[size_t(t)]=PortalTints[pair++%N];}}}
inline Doors doors(const jobs::Job& j){
    Doors d;std::vector<std::string> to;for(auto& o:j.objects)if(const auto* k=forcekinds::find(o.force);k&&k->id==forcekinds::Id::Portal){d.all.push_back(door(o.id,{o.spawn.at.x,o.spawn.at.z,o.spawn.at.y},o.spawn.spread,o.yaw,o.tilt,o.lift,o.strength));to.push_back(o.leads);}
    link(d,to);return d;}
// The portals of the places that stay (places.h). One that has no other, and that nothing leads to, leads on: to `Beyond`, the last of them, which stands nowhere.
inline const std::string Beyond="beyond";constexpr uint32_t PortalBeyond=0xffa8f0ff;
inline Doors placeDoors(const jobs::Job& j){
    auto d=doors(j);const size_t n=d.all.size();std::vector<bool> led(n);for(auto& p:d.all)if(p.to>=0)led[size_t(p.to)]=true;
    for(size_t i=0;i<n;++i)if(d.all[i].to<0&&!led[i]){d.all[i].to=int(n);d.tints[i]=PortalBeyond;}
    portals::Portal far;far.id=Beyond;far.at={0,0,1e6};far.radius=1;d.all.push_back(far);d.tints.push_back(PortalBeyond);return d;}
inline Look look(const jobs::Object& o){Look l;const auto* k=forcekinds::find(o.force);l.kind=k?k->id:forcekinds::Id::Light;l.at={o.spawn.at.x,o.spawn.at.z,o.spawn.at.y};l.radius=o.spawn.spread;l.strength=o.strength;l.yaw=o.yaw;l.tilt=o.tilt;return l;}
inline std::vector<field::Field> fields(const jobs::Job& j){
    std::vector<field::Field> v;for(auto& o:j.objects){if(o.force.empty())continue;const auto l=look(o);if(l.kind==forcekinds::Id::Portal)continue;field::Field f;f.kind=l.kind;f.at=l.at;f.at[2]+=middle(l.kind,l.radius);f.radius=l.radius;f.strength=l.strength;f.yaw=l.yaw;f.tilt=l.tilt;v.push_back(f);}
    return v;}
}
