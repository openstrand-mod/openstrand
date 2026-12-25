#include "flycam.h"
#include "gamelayout.h"
#include "codepins.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>
namespace mod::flycam {
namespace {
constexpr double Deg=3.14159265358979323846/180;
bool finite(const Vec3& v){for(double d:v)if(!std::isfinite(d))return false;return true;}
bool inWorld(const Vec3& v){if(!finite(v))return false;for(double d:v)if(std::fabs(d)>MaxCoord)return false;return true;}
double clampPitch(double p){
#ifndef MUTANT_FLYCAM_PITCH
    return std::clamp(p,MinPitch,MaxPitch);
#else
    return p;
#endif
}
double axis(double a){return std::isfinite(a)?std::clamp(a,-1.0,1.0):0;}
}
View step(const View& v,const Input& in,double dt){
    View out=v;
    out.yaw=std::remainder(v.yaw+in.mouseDx*MouseRadians,2*3.14159265358979323846);
    out.pitch=clampPitch(v.pitch+in.mouseDy*MouseRadians);
    if(!std::isfinite(dt)||dt<=0)return out;
#ifndef MUTANT_FLYCAM_LONG_STEP
    dt=std::min(dt,MaxStep);
#endif
    const double speed=in.fast?FastSpeed:in.slow?SlowSpeed:Speed;
    const double sy=std::sin(out.yaw),cy=std::cos(out.yaw);
    const double f=axis(in.forward),r=axis(in.right),u=axis(in.up);
    // Flat: forward along the heading in the ground plane, right across it, up along Z.
    Vec3 next{v.at[0]+(f*sy+r*cy)*speed*dt,v.at[1]+(f*cy-r*sy)*speed*dt,v.at[2]+u*speed*dt};
    if(inWorld(next))out.at=next;
    return out;
}
Vec3 forward(const View& v){
    const double sy=std::sin(v.yaw),cy=std::cos(v.yaw),sp=std::sin(v.pitch),cp=std::cos(v.pitch);
    return {cp*sy,cp*cy,-sp};
}
std::optional<puppet::Transform> transform(const View& v){
    if(!inWorld(v.at)||!std::isfinite(v.yaw)||!std::isfinite(v.pitch))return std::nullopt;
    const double pitch=clampPitch(v.pitch);
    const double sy=std::sin(v.yaw),cy=std::cos(v.yaw),sp=std::sin(pitch),cp=std::cos(pitch);
    puppet::Transform t;t.position=v.at;
    t.rotation={float(cy),float(-sy),0.0f, float(cp*sy),float(cp*cy),float(-sp), float(sp*sy),float(sp*cy),float(cp)};
    return t;
}
std::optional<View> viewOf(const puppet::Transform& t){
    if(!inWorld(t.position))return std::nullopt;
    const double fx=t.rotation[3],fy=t.rotation[4],fz=t.rotation[5];
    const double n=std::sqrt(fx*fx+fy*fy+fz*fz);
    if(!std::isfinite(n)||n<0.5||n>1.5)return std::nullopt;
    View v;v.at=t.position;v.yaw=std::atan2(fx/n,fy/n);v.pitch=clampPitch(-std::asin(std::clamp(fz/n,-1.0,1.0)));
    return v;
}
View over(const std::vector<Vec3>& places,double yaw,double fovDegrees,double aspect){
    View v;v.yaw=yaw;v.pitch=MaxPitch;if(places.empty())return v;
    const double s=std::sin(yaw),c=std::cos(yaw);double lx=1e300,hx=-1e300,ly=1e300,hy=-1e300,top=-1e300;
    for(auto& p:places){const double x=p[0]*c-p[1]*s,y=p[0]*s+p[1]*c;lx=std::min(lx,x);hx=std::max(hx,x);ly=std::min(ly,y);hy=std::max(hy,y);top=std::max(top,p[2]);}
    const double t=std::tan(std::clamp(fovDegrees,20.,120.)*3.14159265358979/360),high=std::clamp(std::max((hx-lx)/2/t,(hy-ly)/2*std::max(1.,aspect)/t)*1.3+20,OverMin,OverMax);
    const double x=(lx+hx)/2,y=(ly+hy)/2-high/std::tan(MaxPitch);   // it does not look quite straight down
    v.at={x*c+y*s,-x*s+y*c,top+high};return v;}
View facing(const Vec3& place,double yaw,double size){
    const double far=std::clamp(size*2.2+14,16.,160.);View v;v.yaw=yaw;v.pitch=0.6;
    v.at={place[0]-std::sin(yaw)*far*std::cos(v.pitch),place[1]-std::cos(yaw)*far*std::cos(v.pitch),place[2]+far*std::sin(v.pitch)+1};return v;}
View between(const View& a,const View& b,double u){
    u=std::clamp(u,0.,1.);u=u*u*(3-2*u);View v;for(size_t i=0;i<3;++i)v.at[i]=a.at[i]+(b.at[i]-a.at[i])*u;
    v.yaw=a.yaw+std::remainder(b.yaw-a.yaw,2*3.14159265358979323846)*u;v.pitch=a.pitch+(b.pitch-a.pitch)*u;return v;}
std::optional<Vec3> nearest(const std::vector<Vec3>& hits,const Vec3& from,const Vec3& to){
    const Vec3 d{to[0]-from[0],to[1]-from[1],to[2]-from[2]};
    const double len2=d[0]*d[0]+d[1]*d[1]+d[2]*d[2];
    if(!(len2>0))return std::nullopt;
    std::optional<Vec3> best;double bestT=0;
    for(const auto& h:hits){
        if(!finite(h))continue;
        const Vec3 w{h[0]-from[0],h[1]-from[1],h[2]-from[2]};
        const double t=(w[0]*d[0]+w[1]*d[1]+w[2]*d[2])/len2;
        if(t<-1e-6||t>1+1e-6)continue;
        const Vec3 off{w[0]-t*d[0],w[1]-t*d[1],w[2]-t*d[2]};
        if(off[0]*off[0]+off[1]*off[1]+off[2]*off[2]>0.25)continue;   // not on the ray
#ifndef MUTANT_FLYCAM_FARTHEST
        if(!best||t<bestT){best=h;bestT=t;}
#else
        if(!best||t>bestT){best=h;bestT=t;}
#endif
    }
    return best;
}
Aim aim(const Cast& cast,const View& v,double range){
    Aim a;
    if(!cast){a.why="no ray query";return a;}
    if(!inWorld(v.at)){a.why="the camera is not in the world";return a;}
    if(!std::isfinite(range))range=300;
    range=std::clamp(range,1.0,MaxRange);
    const Vec3 f=forward(v),to{v.at[0]+f[0]*range,v.at[1]+f[1]*range,v.at[2]+f[2]*range};
    const auto hits=cast(v.at,to);
    if(!hits){a.why="the ray query did not run";return a;}
    a.hits=hits->size();
    if(const auto h=nearest(*hits,v.at,to)){
        a.found=true;a.at=*h;a.distance=std::sqrt(std::pow((*h)[0]-v.at[0],2)+std::pow((*h)[1]-v.at[1],2)+std::pow((*h)[2]-v.at[2],2));
        return a;}
    a.why=hits->empty()?"nothing within "+std::to_string(int(range))+" m (or not streamed in)":"no hit on the ray";
    return a;
}
Command parse(const std::string& line,const std::string& stamp){
    Command c;
    std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);
#ifndef MUTANT_FLYCAM_STAMP
    if(stamp.empty()||w.size()<2||w.back()!=stamp)return c;
#else
    if(w.size()<2)return c;
#endif
    w.pop_back();
    std::vector<double> n;bool numbers=true;
    for(size_t i=1;i<w.size();++i){char* e=nullptr;const double d=std::strtod(w[i].c_str(),&e);if(!e||*e||!std::isfinite(d)){numbers=false;break;}n.push_back(d);}
    const std::string& verb=w[0];
    if(verb=="on"&&w.size()==1)c.kind=Command::Kind::On;
    else if(verb=="off"&&w.size()==1)c.kind=Command::Kind::Off;
    else if(verb=="status"&&w.size()==1)c.kind=Command::Kind::Status;
    else if(verb=="behind"&&numbers&&n.size()<=1){c.kind=Command::Kind::Behind;c.hasLook=!n.empty();if(c.hasLook)c.yaw=n[0]*3.14159265358979/180;}
    else if(verb=="observer"&&w.size()==2&&(w[1]=="on"||w[1]=="off")){c.kind=Command::Kind::Observer;c.flag=w[1]=="on";}
    else if(verb=="outline"&&w.size()==2&&(w[1]=="on"||w[1]=="off")){c.kind=Command::Kind::Outline;c.flag=w[1]=="on";}   // what the overlay takes for solid, drawn (silhouette.h)
    else if(verb=="make"&&w.size()==5){
        std::array<double,3> at{};for(size_t i=0;i<3;++i){char* e=nullptr;at[i]=std::strtod(w[2+i].c_str(),&e);if(!e||*e||!std::isfinite(at[i]))return c;}
        c.v=at;c.item=w[1];if(inWorld(c.v))c.kind=Command::Kind::Make;}
    else if(!numbers)return c;
    else if(verb=="goto"&&(n.size()==3||n.size()==5)){
        c.v={n[0],n[1],n[2]};if(!inWorld(c.v))return c;
        if(n.size()==5){c.hasLook=true;c.yaw=n[3]*Deg;c.pitch=n[4]*Deg;}
        c.kind=Command::Kind::Goto;}
    else if(verb=="move"&&n.size()==3){c.v={n[0],n[1],n[2]};if(!inWorld(c.v))return c;c.kind=Command::Kind::Move;}
    else if(verb=="lens"&&(n.size()==1||n.size()==7)&&n[0]>=5&&n[0]<=140){c.lens.across=float(n[0]);if(n.size()==7){auto& l=c.lens;l.nearFuzzy=float(n[1]);l.nearSharp=float(n[2]);l.farSharp=float(n[3]);l.farFuzzy=float(n[4]);l.softNear=float(n[5]);l.softFar=float(n[6]);}c.kind=Command::Kind::Lens;}
    else if(verb=="look"&&n.size()==2){c.hasLook=true;c.yaw=n[0]*Deg;c.pitch=n[1]*Deg;c.kind=Command::Kind::Look;}
    else if(verb=="aim"&&n.size()<=1){if(n.size()==1)c.range=n[0];c.kind=Command::Kind::Aim;}
    return c;
}
#ifdef _WIN32
ObserverApi nativeObserver(discovery::Sampler& s){
    // Set: mov rax,[rip+GameModule]; mov byte [rip+..],0; mov byte [rax+0x481],1; ... Clear: sub rsp,0x28; mov rax,[rip+GameModule].
    uint8_t set[21]{},clear[11]{};
    if(!mod::codepins::read(s,s.base+SetObserverRva,set,sizeof set)||!mod::codepins::read(s,s.base+ClearObserverRva,clear,sizeof clear))throw std::runtime_error("the observer exports are unreadable");
    auto ripTarget=[](uint64_t at,const uint8_t* rel){int32_t r=0;std::memcpy(&r,rel,4);return at+7+int64_t(r);};
    const uint8_t on[7]={0xc6,0x80,0x81,0x04,0x00,0x00,0x01};
    if(set[0]!=0x48||set[1]!=0x8b||set[2]!=0x05||ripTarget(SetObserverRva,set+3)!=game::GameModule::Slot||std::memcmp(set+14,on,7))throw std::runtime_error("SetObserverPositionOverride 0x2642ba0 differs");
    if(clear[0]!=0x48||clear[1]!=0x83||clear[2]!=0xec||clear[4]!=0x48||clear[5]!=0x8b||clear[6]!=0x05||ripTarget(ClearObserverRva+4,clear+7)!=game::GameModule::Slot)throw std::runtime_error("ClearObserverPositionOverride 0x2642a70 differs");
    const mod::ImageBase base=s.base;
    auto module=[base]{uint64_t m=0;std::memcpy(&m,reinterpret_cast<const void*>(base+game::GameModule::Slot),8);return m;};
    ObserverApi a;
    a.set=[base,module](const Vec3& at){if(!module()||!inWorld(at))return false;alignas(16) double p[3]={at[0],at[1],at[2]};
        reinterpret_cast<void(*)(const double*)>(base+SetObserverRva)(p);return true;};
    a.clear=[base,module]{if(module())reinterpret_cast<void(*)()>(base+ClearObserverRva)();};
    a.noSave=[module]()->std::optional<uint8_t>{const uint64_t m=module();if(!m)return std::nullopt;uint8_t b=0;std::memcpy(&b,reinterpret_cast<const void*>(m+ObserverNoSave),1);return b;};
    a.setNoSave=[module](uint8_t b){const uint64_t m=module();if(!m)return false;std::memcpy(reinterpret_cast<void*>(m+ObserverNoSave),&b,1);return true;};
    a.read=[module]()->std::optional<std::pair<bool,Vec3>>{const uint64_t m=module();if(!m)return std::nullopt;uint8_t on=0;Vec3 at{};
        std::memcpy(&on,reinterpret_cast<const void*>(m+ObserverOn),1);std::memcpy(at.data(),reinterpret_cast<const void*>(m+ObserverAt),24);return std::make_pair(on!=0,at);};
    return a;
}
std::function<bool(uint64_t,float,float)> nativeTurn(discovery::Sampler& s){
    return [&s](uint64_t player,float yaw,float pitch){
        const auto at=[&](uint64_t a){uint64_t v=0;return a&&s.read(a,&v,8)?v:0;};const auto part=[](uint64_t p){return p>game::WeakPtrRTTITarget::Bias?p-game::WeakPtrRTTITarget::Bias:0;};
        const uint64_t entity=player?at(player+PlayerEntityAt):0,holder=entity?part(at(entity+EntityCameraAt)):0,mode=holder?part(at(holder+CameraModeAt)):0;
        float now[2]{};if(!mode||at(mode)!=s.base+CameraModeVtable||!s.read(mode+CameraModePitch,now,sizeof now)||!std::isfinite(now[0])||!std::isfinite(now[1])||!std::isfinite(yaw)||!std::isfinite(pitch))return false;
        const float to[2]={-pitch,-float(std::remainder(double(yaw),2*3.14159265358979))};std::memcpy(reinterpret_cast<void*>(mode+CameraModePitch),to,sizeof to);return true;};
}
#endif
}
