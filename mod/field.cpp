#include "field.h"
#include <algorithm>
#include <cmath>
namespace mod::field {
bool inside(const Field& f,const Vec3& p){
    const double x=p[0]-f.at[0],y=p[1]-f.at[1],z=p[2]-f.at[2],d=std::hypot(x,y);if(f.kind==Kind::Portal)return false;
    if(f.kind==Kind::Well||f.kind==Kind::Burst)return std::hypot(d,z)<=f.radius;       // a ball
    if(forcekinds::steep(f.kind))return d<=(f.kind==Kind::Cannon?BarrelReach:f.radius)&&z>-2&&z<2.5;
    return d<=f.radius&&z>-5&&z<=HighM;}
Pull at(const std::vector<Field>& all,const Vec3& p,const Vec3& v){
    Pull out;double least=1,most=1;
    for(auto& f:all){if(!inside(f,p))continue;
        const double x=p[0]-f.at[0],y=p[1]-f.at[1],z=p[2]-f.at[2],d=std::hypot(std::hypot(x,y),z);
        auto add=[&](const Vec3& flow,double grip){for(size_t i=0;i<3;++i)out.flow[i]+=flow[i]*grip;out.grip+=grip;};
        switch(f.kind){
            case Kind::Light:least=std::min(least,std::clamp(f.strength,0.,100.)/100);break;
            case Kind::Heavy:most=std::max(most,f.strength/100);break;
            // Its strength is the speed at the rim; near the middle it slows to a stop, so that he hangs there instead of shooting through.
            case Kind::Well:{const double s=f.strength*std::min(1.,d/std::max(1.,f.radius*.25));const double n=std::max(d,1e-6);add({-x/n*s,-y/n*s,-z/n*s},1.6);least=0;out.sling=std::max({out.sling,f.strength*2,f.radius*1.1});break;}
            case Kind::Burst:{const double n=std::max(d,.5),up=.35;Vec3 o{x/n,y/n,z/n+up};const double l=std::sqrt(o[0]*o[0]+o[1]*o[1]+o[2]*o[2]);const double s=f.strength*(1.4-.8*d/f.radius);add({o[0]/l*s,o[1]/l*s,o[2]/l*s},3);break;}
            case Kind::Lift:add({0,0,f.strength},1.8);least=std::min(least,.15);break;
            case Kind::Wind:{const auto h=heading(f.yaw,0);add({h[0]*f.strength,h[1]*f.strength,v[2]},1.2);break;}
            case Kind::Pad:{const auto h=heading(f.yaw,f.tilt);const double s=throwSpeed(f.strength,f.tilt,1);out.thrown=Vec3{h[0]*s,h[1]*s,h[2]*s};break;}
            case Kind::Portal:break;                                                            // (portals.h)
            case Kind::Cannon:out.barrel=Barrel{f.at,f.yaw,std::clamp(f.tilt,BarrelLow,BarrelHigh),f.strength};break;}}
    if(out.grip>0)for(auto& q:out.flow)q/=out.grip;
    out.weight=least<1?least*(most>1?1:1):most;          // where both reach, the light one wins: he can always get out
    return out;}
}
