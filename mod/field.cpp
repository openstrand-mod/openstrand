#include "field.h"
#include <algorithm>
#include <cmath>
namespace mod::field {
namespace { constexpr double Rad=3.14159265358979323846/180; }
const std::vector<Info>& kinds(){
    static const std::vector<Info> v={
        {Kind::Light,"light","Low gravity","Everyone in it weighs next to nothing. Jumps go high and falls are slow.",40,17,0,90,false},
        {Kind::Heavy,"heavy","High gravity","Everyone in it weighs much more. Leaps are short here.",40,250,110,600,false},
        {Kind::Well,"well","Gravity well","It drags everyone in it to its middle.",35,14,2,60,false},
        {Kind::Burst,"burst","Repulsor","It pushes everyone away from its middle.",25,18,2,60,false},
        {Kind::Lift,"lift","Updraft","Rising air: it carries everyone up.",12,12,2,40,false},
        {Kind::Wind,"wind","Slipstream","A wind the way it points. Ride it for speed.",15,25,2,120,true},
        {Kind::Pad,"pad","Launch pad","Step or drive on it, and it throws you the way it points.",4,120,10,1000,true}};
    return v;}
const Info* find(const std::string& n){for(auto& k:kinds())if(n==k.name)return &k;return nullptr;}
const Info& info(Kind k){return kinds()[size_t(k)];}
Vec3 heading(double yaw,double tilt){const double a=yaw*Rad,t=tilt*Rad;return {std::sin(a)*std::cos(t),std::cos(a)*std::cos(t),std::sin(t)};}
double throwSpeed(double metres,double tilt,double weight){
    const double s=std::max(.17,std::sin(2*std::clamp(tilt,5.,85.)*Rad));return std::sqrt(std::max(0.,metres)*G*std::max(.05,weight)/s);}
bool inside(const Field& f,const Vec3& p){
    const double x=p[0]-f.at[0],y=p[1]-f.at[1],z=p[2]-f.at[2],d=std::hypot(x,y);
    if(f.kind==Kind::Well||f.kind==Kind::Burst)return std::hypot(d,z)<=f.radius;       // a ball
    if(f.kind==Kind::Pad)return d<=f.radius&&z>-2&&z<2.5;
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
            case Kind::Well:{const double s=f.strength*std::min(1.,d/std::max(1.,f.radius*.25));const double n=std::max(d,1e-6);add({-x/n*s,-y/n*s,-z/n*s},1.6);least=0;break;}
            case Kind::Burst:{const double n=std::max(d,.5),up=.35;Vec3 o{x/n,y/n,z/n+up};const double l=std::sqrt(o[0]*o[0]+o[1]*o[1]+o[2]*o[2]);const double s=f.strength*(1.4-.8*d/f.radius);add({o[0]/l*s,o[1]/l*s,o[2]/l*s},3);break;}
            case Kind::Lift:add({0,0,f.strength},1.8);least=std::min(least,.15);break;
            case Kind::Wind:{const auto h=heading(f.yaw,0);add({h[0]*f.strength,h[1]*f.strength,v[2]},1.2);break;}
            case Kind::Pad:{const auto h=heading(f.yaw,f.tilt);const double s=throwSpeed(f.strength,f.tilt,1);out.thrown=Vec3{h[0]*s,h[1]*s,h[2]*s};break;}}}
    if(out.grip>0)for(auto& q:out.flow)q/=out.grip;
    out.weight=least<1?least*(most>1?1:1):most;          // where both reach, the light one wins: he can always get out
    return out;}
}
