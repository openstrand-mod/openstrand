#include "beast.h"
#include <algorithm>
#include <cmath>
namespace mod::beast {
namespace {
constexpr double Deg=57.29577951308232;
double wrap(double d){return std::remainder(d,360.);}
double toward(double v,double to,double by){return v<to?std::min(to,v+by):std::max(to,v-by);}
}
const Nature* of(uint8_t type){
    static const Nature all[]={
        //  type,   kind,     walk,run,turn,push,  far,eye,  up,back,  flies,high,climb,  reach,wide,throw,  hit,strike,rest
        {Octopus,"octopus",5,10,55,6, 30,8, 9,2, false,0,0, 9,10,16, 700,1500,500},
        {Quad,"quad",6,15,95,10, 20,4, 4.2,1, false,0,0, 6,7,12, 450,1000,400},
        {Whale,"whale",9,22,32,7, 44,6, 6,0, true,120,9, 16,13,22, 800,1800,700},
        {Titan,"titan",4,8,45,5, 36,12, 17,1, false,0,0, 11,10,20, 900,1900,600},
        {Ghost,"ghost",4,9,70,6, 24,6, 7,1, false,0,0, 7,8,12, 600,1300,500},
    };
    for(auto& n:all)if(n.type==type)return &n;
    return nullptr;}
Out Led::step(double dt,const In& in,const Ground& ground){
    Out o;dt=std::clamp(std::isfinite(dt)?dt:0.,0.,.1);t_+=dt;
    const double stick=std::min(1.,std::hypot(in.forward,in.right));
    const double ms=(t_-struck_)*1000;bool busy=ms<n_.strikeMs;
    if(in.strike&&ms>=n_.strikeMs+n_.restMs){struck_=t_;landed_=false;busy=true;o.began=true;}
    if(!landed_&&(t_-struck_)*1000>=n_.hitMs)o.hits=landed_=true;
    // Its nose comes round to where the stick points; what lies behind it, it turns to on the spot.
    if(stick>.2)o.off=wrap(in.look+std::atan2(in.right,in.forward)*Deg-yaw_);
    const double most=n_.turn*(busy?.25:1)*dt,by=stick>.2?std::clamp(o.off,-most,most):0;
    yaw_=wrap(yaw_+by);o.turned=dt>0?by/dt:0;
    const double ahead=std::fabs(o.off)>80?0:std::cos(o.off/Deg),want=stick>.2?(in.fast?n_.run:n_.walk)*stick*ahead*(busy?.12:1):0;
    speed_=toward(speed_,want,(want>speed_?n_.push:n_.push*2.5)*dt);
    at_[0]+=std::sin(yaw_/Deg)*speed_*dt;at_[1]+=std::cos(yaw_/Deg)*speed_*dt;
    // The ground, a little at a time: a step of a rock is no jump for it. What flies is so far over it as it was told to be.
    if(n_.flies)high_=std::clamp(high_+std::clamp(in.up,-1.,1.)*n_.climb*dt,0.,n_.high);
    if(const auto z=ground?ground(at_[0],at_[1],at_[2]-high_):std::nullopt)at_[2]+=(*z+high_-at_[2])*(1-std::exp(-dt*(high_>.5?1.5:7)));
    else if(n_.flies)at_[2]+=std::clamp(in.up,-1.,1.)*n_.climb*dt;
    o.at=at_;o.yaw=yaw_;o.speed=speed_;o.goes=speed_>.15;o.flying=high_>1;o.strikes=busy;
    o.hit={at_[0]+std::sin(yaw_/Deg)*n_.reach,at_[1]+std::cos(yaw_/Deg)*n_.reach,at_[2]-(n_.flies?high_:0)};
    if(o.hits&&ground)if(const auto z=ground(o.hit[0],o.hit[1],o.hit[2]+3))o.hit[2]=*z;
    return o;}
Vec3 eye(const Vec3& focus,const Vec3& look,double far,const std::function<double(const Vec3&,const Vec3&)>& free){
    const auto back=[&](double m){return Vec3{focus[0]-look[0]*m,focus[1]-look[1]*m,focus[2]-look[2]*m};};
    if(free)far=std::clamp(free(focus,back(far))-.6,2.5,far);
    return back(far);}
double felt(const Nature& n,const Vec3& hit,const Vec3& who){
    if(std::fabs(who[2]-hit[2])>6)return 0;
    const double d=std::hypot(who[0]-hit[0],who[1]-hit[1]);return d>=n.wide?0:std::clamp(1.15-d/n.wide,0.,1.);}
}
