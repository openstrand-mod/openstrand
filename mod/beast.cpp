#include "beast.h"
#include <algorithm>
#include <cmath>
#include <vector>
namespace mod::beast {
namespace {
constexpr double Deg=57.29577951308232;
double wrap(double d){return std::remainder(d,360.);}
double toward(double v,double to,double by){return v<to?std::min(to,v+by):std::max(to,v-by);}
}
const Nature* of(uint8_t type){
    // How fast each goes, and which of its animations are its strikes, was seen live (2026-12-24, game_offsets.md "A monster that is led").
    static const Nature all[]={
        //  type,   kind,     walk,run,turn,push,  far,eye,side,near,  up,back,  flies,high,climb,drop,lies
        {Octopus,"octopus",5,11,60,6, 34,7,0,15, 9,2, false,0,0,0,0, {{{"Lash out",1,12,15,950,2700,300,{{{"Damage_Type",1,0,1500},{"Damaged",1,60,400}}}},
            {"Rear up",3,17,26,4400,5300,500,{{{"MorphGesture",1,0,400}}}},{}}}},
        {Quad,"quad",5,15,100,12, 22,3.2,0,12, 4.2,.5, false,0,0,0,0, {{{"Strike",5.5,6.5,13,1150,1900,150,{{{"Gesture_Type",8,0,1900},{"Gesture",1,60,400}}}},
            {"Tail",0,12,20,3400,4200,300,{{{"Gesture_Type",3,0,4200},{"Gesture",1,60,400}}}},{"Leap",3,6,12,1050,1400,250,{{{"Step",1,0,300}}},25,4.5}}}},
        {Whale,"whale",13,30,30,9, 95,4,0,25, 9,-8, true,160,14,36,22, {{{"Crash",6,20,26,2650,4400,300,{{{"Gesture_Type_1",2,0,4400},{"Gesture",1,60,460}}}},
            {"Breach",9,27,34,4200,6600,500,{{{"Small_Jump_Type",1,0,6600},{"Small_Jump",1,60,460}}}},{}}}},
        {Titan,"titan",3.4,7,26,3, 92,27,21,20, 42,1, false,0,0,0,0, {{{"Strike",60,9,22,2900,4800,300,{{{"Combo",1,0,500}}},0,0,true},
            {"Throw a rock",150,16,34,6100,7200,500,{{{"Spawn_Hunter",1,0,500}}},0,0,true,4950},{}}}},
        {Ghost,"ghost",4,9,70,6, 24,6,0,13, 7,1, false,0,0,0,0, {{{"Strike",7,8,12,600,1300,500,{{{"Attack",1,0,300}}}},{},{}}}},
    };
    for(auto& n:all)if(n.type==type)return &n;
    return nullptr;}
Out Led::step(double dt,const In& in,const Ground& ground){
    Out o;dt=std::clamp(std::isfinite(dt)?dt:0.,0.,.1);t_+=dt;
    const double stick=std::min(1.,std::hypot(in.forward,in.right));
    const Blow* w=&n_.blows[size_t(blow_)];double ms=(t_-struck_)*1000;bool busy=ms<w->strikeMs;
    if(ms>=w->strikeMs+w->restMs)for(int i=0;i<Blows;++i)if(in.strike[size_t(i)]&&n_.blows[size_t(i)].name){blow_=i;w=&n_.blows[size_t(i)];struck_=t_;ms=0;landed_=false;busy=true;o.began=true;target_.reset();
        if(w->aims&&in.aim){const double x=(*in.aim)[0]-at_[0],y=(*in.aim)[1]-at_[1],d=std::max(.01,std::hypot(x,y)),to=std::clamp(d,w->wide,w->reach);   // no farther than it reaches, and not on its own feet
            target_=Vec3{at_[0]+x/d*to,at_[1]+y/d*to,(*in.aim)[2]};if(to!=d&&ground)if(const auto z=ground((*target_)[0],(*target_)[1],(*in.aim)[2]+40))(*target_)[2]=*z;}
        break;}
    if(!landed_&&ms>=w->hitMs)o.hits=landed_=true;
    if(busy){o.blow=blow_;o.ms=unsigned(ms);}
    // Its nose comes round to where the stick points; what lies behind it, it turns to on the spot.
    const bool faces=busy&&target_&&!landed_;                                        // it turns to what it is about to strike
    if(faces)o.off=wrap(std::atan2((*target_)[0]-at_[0],(*target_)[1]-at_[1])*Deg-yaw_);else if(stick>.2)o.off=wrap(in.look+std::atan2(in.right,in.forward)*Deg-yaw_);
    const double most=n_.turn*(faces?1:busy?.25:1)*dt,by=faces||stick>.2?std::clamp(o.off,-most,most):0;
    yaw_=wrap(yaw_+by);o.turned=dt>0?by/dt:0;
    const double ahead=std::fabs(o.off)>80?0:std::cos(o.off/Deg),want=stick>.2?(in.fast?n_.run:n_.walk)*stick*ahead*(busy?.12:1):0;
    const bool leaps=busy&&w->goes>0&&ms<w->hitMs;const double f=leaps?ms/w->hitMs:0;
    if(leaps)speed_=w->goes*1000/w->hitMs;else if(busy&&w->goes>0)speed_=std::min(speed_,n_.run);   // it flies, and lands running
    speed_=leaps?speed_:toward(speed_,want,(want>speed_?n_.push:n_.push*2.5)*dt);o.spins=stick>.2&&ahead==0&&speed_<.3;
    at_[0]+=std::sin(yaw_/Deg)*speed_*dt;at_[1]+=std::cos(yaw_/Deg)*speed_*dt;
    // The ground, a little at a time: a step of a rock is no jump for it. What flies is so far over it as it was told to be.
    if(n_.flies)high_=std::clamp(high_+std::clamp(in.up,-1.,1.)*n_.climb*dt,0.,n_.high);
    // Something long lies on most of what is under it: a gap no longer than half of it is nothing to it, and into a wider one it sinks.
    const auto look=[&](double x,double y,double z){const auto g=ground(x,y,z);return g?g:ground(x,y,z+90);};   // (from high above where it stands before a wall: it climbs that)
    const auto under=[&](double z)->std::optional<double>{
        if(!ground)return std::nullopt;
        if(n_.lies<=0)return look(at_[0],at_[1],z);
        std::vector<double> all;for(int i=-3;i<=3;++i){const double m=n_.lies*i/3;if(const auto g=look(at_[0]+std::sin(yaw_/Deg)*m,at_[1]+std::cos(yaw_/Deg)*m,i?z+10:z))all.push_back(*g);}
        if(all.empty())return std::nullopt;
        std::sort(all.begin(),all.end());return all[all.size()/2];};
    if(const auto z=under(at_[2]-high_)){const double gap=*z+high_-at_[2];at_[2]+=std::min(gap*(1-std::exp(-dt*(high_>.5?1.5:n_.lies>0&&gap<-3?.6:7))),24*dt);}
    else if(n_.flies)at_[2]+=std::clamp(in.up,-1.,1.)*n_.climb*dt;
    o.lift=leaps?4*f*(1-f)*w->up:0;
    o.at={at_[0],at_[1],at_[2]+o.lift};o.yaw=yaw_;o.speed=speed_;o.goes=speed_>.15;o.flying=high_>1||leaps;o.strikes=busy;
    o.hit={at_[0]+std::sin(yaw_/Deg)*w->reach,at_[1]+std::cos(yaw_/Deg)*w->reach,at_[2]-std::min(high_,n_.drop)};
    if(busy&&target_)o.hit=*target_;
    else if(o.hits&&ground&&high_<=n_.drop)if(const auto z=ground(o.hit[0],o.hit[1],o.hit[2]+3))o.hit[2]=*z;
    return o;}
Vec3 eye(const Vec3& focus,const Vec3& look,double far,const std::function<double(const Vec3&,const Vec3&)>& free){
    const auto back=[&](double m){return Vec3{focus[0]-look[0]*m,focus[1]-look[1]*m,focus[2]-look[2]*m};};
    if(free)far=std::clamp(free(focus,back(far))-.6,2.5,far);
    return back(far);}
double felt(const Blow& n,const Vec3& hit,const Vec3& who){
    if(std::fabs(who[2]-hit[2])>6)return 0;
    const double d=std::hypot(who[0]-hit[0],who[1]-hit[1]);return d>=n.wide?0:std::clamp(1.15-d/n.wide,0.,1.);}
}
