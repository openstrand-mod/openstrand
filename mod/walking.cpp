#include "walking.h"
#include <algorithm>
#include <cmath>
namespace mod::walking {
namespace {
constexpr double Pi=3.14159265358979323846,Beside=.095,Sole=.085,Ball=.14,ClimbM=4;            // from the middle to an ankle; how high that is; from there to the ball of the foot
double ease(double x){x=std::clamp(x,0.,1.);return x*x*(3-2*x);}
double wrap(double a){return std::remainder(a,2*Pi);}
double lerpAngle(double a,double b,double k){return a+wrap(b-a)*k;}
V3 ahead(double yaw){return {std::sin(yaw),std::cos(yaw),0};}
V3 right(double yaw){return {std::cos(yaw),-std::sin(yaw),0};}
V3 along(const V3& p,const V3& d,double m){return {p[0]+d[0]*m,p[1]+d[1]*m,p[2]+d[2]*m};}
double level(const Ground& g,double x,double y,double z){if(g)if(const auto h=g(x,y,z);h&&*h-z<ClimbM)return *h;return z;}   // up: no further than one can climb; down: however far it is
}
V3 Walker::home(int i,const V3& body,double yaw) const {const auto p=along(body,right(yaw),(i?-1:1)*Beside*k_);return along(p,ahead(yaw),(i?-.02:.02)*k_);}
void Walker::stand(const V3& at,double yaw,double height){
    k_=std::clamp(height,.5,1.6);at_=at;yaw_=wrap(yaw);speed_=phase_=go_=turn_=fall_=steps_=0;there_=true;strides_=false;
    for(int i=0;i<2;++i){feet_[size_t(i)]={};feet_[size_t(i)].at=home(i,at,yaw_);feet_[size_t(i)].yaw=yaw_;}}
void Walker::carried(const std::function<V3(const V3&)>& to,double turn){
    at_=to(at_);yaw_=wrap(yaw_+turn);for(auto& f:feet_){f.rest=to({f.from[0],f.from[1],f.rest})[2];f.down=to({f.at[0],f.at[1],f.down})[2];f.at=to(f.at);f.from=to(f.from);f.yaw=wrap(f.yaw+turn);f.fromYaw=wrap(f.fromYaw+turn);}}
// How long both steps take, and for which part of that a foot is down: longer steps the quicker, and off the ground when running.
double Walker::period() const {const double v=std::max(speed_,.75);return 2*k_*(v<2.4?.34+.25*v:.94+.26*(v-2.4))/v;}
double Walker::down() const {return .62-.27*ease((speed_-1.45)/1.4);}
void Walker::step(double dt,const V3& to,double pace,std::optional<double> facing,const Ground& ground,bool passes){
    dt=std::clamp(dt,0.,.1);if(dt<=0)return;
    const double dx=to[0]-at_[0],dy=to[1]-at_[1],far=std::hypot(dx,dy),way=std::atan2(dx,dy);const bool arrived=far<.12||(there_&&far<.35);
    // Which way the body turns, and how quick it goes: it slows down for the end, and for a sharp turn.
#ifdef MUTANT_WALKING_ANY_FACING
    facing.reset();
#endif
    const double wants=!arrived?way:facing?*facing:yaw_,off=wrap(wants-yaw_),most=speed_>.3?2.6:3.4;
    turn_+=(std::clamp(off*5,-most,most)-turn_)*(1-std::exp(-dt*9));yaw_=wrap(yaw_+turn_*dt);
    const double sharp=std::fabs(off)>2?0:std::fabs(off)>1?.45:std::fabs(off)>.5?.7:1,goal=arrived?0:passes?pace*sharp:std::min({pace*sharp,std::sqrt(2*1.9*far),far/dt});
    speed_+=std::clamp(goal-speed_,-3.6*dt,2.4*dt);if(speed_<.02&&arrived)speed_=0;
    const V3 d=ahead(yaw_);at_=along(at_,d,speed_*dt);
    // Its feet: each comes down where the body will be over it halfway through the time it stands there.
    const double T=period(),D=down();const V3 r=right(yaw_);bool settled=true;
    const auto lift=[&](Foot& f){f.rest=f.air<0?f.at[2]:f.rest+(f.down-f.rest)*f.air;f.down=f.rest;f.from=f.at;f.fromYaw=f.yaw;f.air=0;};
    if(speed_>.12){
        // Off with the left foot, at once; or with the one that is in the air already.
        if(!strides_){const auto up=[&](int i){return D+(1-D)*feet_[size_t(i)].air;};phase_=feet_[0].air>=0?up(0):(feet_[1].air>=0?up(1):D)-.5;strides_=true;for(int i=0;i<2;++i){auto& f=feet_[size_t(i)];f.last=phase_+(i?.5:0);f.last-=std::floor(f.last);f.off=D;}}
        go_=std::min(1.,go_+dt*4);phase_+=dt/T;phase_-=std::floor(phase_);settled=false;
        for(int i=0;i<2;++i){auto& f=feet_[size_t(i)];double p=phase_+(i?.5:0);p-=std::floor(p);
            // Down it stays where it is. It is lifted when its time is over, and comes down as its next stride begins, however quick he is by then.
#ifdef MUTANT_WALKING_FEET_SLIDE
            if(f.air<0)f.at=along(f.at,d,speed_*dt*.2);
#endif
            const bool again=p<f.last-.3;f.last=p;if(f.air>=0&&again){f.at[2]=f.down;f.air=-1;}
            const double behind=(at_[0]-f.at[0])*d[0]+(at_[1]-f.at[1])*d[1];if(f.air<0){if((p<D&&(p<.1||behind<(.50+.10*ease((speed_-1.7)/1.4))*k_))||p>.95)continue;lift(f);f.off=p;}   // (or when the leg is no longer than that)
            const double u=std::clamp((p-f.off)/(1-f.off),0.,1.);
            const double on=((1-u)*(1-D)+D*.5)*T*speed_-(.055*std::min(1.,speed_)+.09*ease((speed_-1.7)/1.4))*k_;V3 land=along(along(at_,d,on),r,(i?-1:1)*Beside*k_*(1-.45*ease((speed_-1.6)/2)));land[2]=f.down=level(ground,land[0],land[1],at_[2]);
            const double e=ease(u);f.air=u;for(size_t n=0;n<2;++n){f.at[n]=f.from[n]+(land[n]-f.from[n])*e;}
            f.at[2]=f.from[2]+(land[2]-f.from[2])*ease(u*1.15)+(.055+.030*speed_)*k_*std::pow(std::sin(Pi*std::pow(u,.8)),2);
            f.yaw=lerpAngle(f.fromYaw,yaw_,e);}}
    else{   // it stands: a foot that is not beside it, or looks elsewhere, takes one more step, one after the other
        if(strides_)for(auto& f:feet_)if(f.air>=0)lift(f);                                 // one that was on its way goes on from where it is
        strides_=false;if(go_<=0)phase_=0;
        const int busy=feet_[0].air>=0?0:feet_[1].air>=0?1:-1;double worst=0;int next=-1;
        for(int i=0;i<2;++i){auto& f=feet_[size_t(i)];const auto h=home(i,at_,yaw_);const double w=std::hypot(h[0]-f.at[0],h[1]-f.at[1])/(.05*k_)+std::fabs(wrap(yaw_-f.yaw))/.3;if(f.air<0&&w>1&&w>worst){worst=w;next=i;}}
        if(busy<0&&next>=0)lift(feet_[size_t(next)]);
        for(int i=0;i<2;++i){auto& f=feet_[size_t(i)];if(f.air<0)continue;f.air=std::min(1.,f.air+dt/.34);auto h=home(i,at_,yaw_);h[2]=f.down=level(ground,h[0],h[1],at_[2]);const double e=ease(f.air);
            for(size_t n=0;n<3;++n){f.at[n]=f.from[n]+(h[n]-f.from[n])*e;}
            f.at[2]+=.05*k_*std::pow(std::sin(Pi*f.air),2);f.yaw=lerpAngle(f.fromYaw,yaw_,e);if(f.air>=1){f.at=h;f.air=-1;}}
        settled=feet_[0].air<0&&feet_[1].air<0&&next<0;go_=std::max(0.,go_-dt*(settled?3.5:1.2));}
    steps_=settled?std::max(0.,steps_-dt*3.5):std::min(1.,steps_+dt*9);
    there_=arrived&&settled&&std::fabs(wrap(wants-yaw_))<.04;
    // How far the heels are raised: it rolls from the heel to the toes; never from one moment to the next.
    {const double run=ease((speed_-1.7)/1.4),off=34+22*run,land=-(13-9*run);
     for(int i=0;i<2;++i){auto& f=feet_[size_t(i)];double heel=0;
        if(speed_>.12){double p=phase_+(i?.5:0);p-=std::floor(p);
            if(f.air<0)heel=p<.08?land*(1-ease(p/.08)):off*ease((p-(D-.24))/.24);
            else{const double u=f.air;heel=off+(26*run+8)*std::sin(Pi*std::min(1.,u*2));heel+=(land-heel)*ease((u-.25)/.65);}
            heel*=std::min(1.,speed_/.9);}
        else if(f.air>=0)heel=16*std::pow(std::sin(Pi*f.air),2);
        const double most=(260+520*run)*dt;f.heel+=std::clamp(heel-f.heel,-most,most);}}
    // The body is as high as the ground its feet are on.
    double low=0,all=0;for(auto& f:feet_){const double w=f.air<0?1:.25;low+=w*(f.air<0?f.at[2]:f.rest+(f.down-f.rest)*f.air);all+=w;}
    // Over an edge it falls, as anybody does.
    const double up=low/all-at_[2];if(up<-1.1||(fall_>0&&up<-.02)){fall_+=9.8*dt;at_[2]+=std::max(up,-fall_*dt);}else{fall_=0;at_[2]+=std::min(up*(1-std::exp(-dt*9)),6*dt);}}
acting::Gait Walker::gait() const {
    acting::Gait g;g.go=ease(go_);g.steps=ease(steps_);g.speed=speed_;g.phase=phase_;const V3 d=ahead(yaw_),r=right(yaw_);const double run=ease((speed_-1.7)/1.4);
    for(int i=0;i<2;++i){const auto& f=feet_[size_t(i)];const double x=f.at[0]-at_[0],y=f.at[1]-at_[1];auto& o=g.foot[i];const double heel=f.heel;
        // The ankle goes up and ahead as the heel is raised over the ball of the foot.
        const double e=std::max(0.,heel)*Pi/180;double fore=x*d[0]+y*d[1],side=x*r[0]+y*r[1],up=f.at[2]-at_[2]+Sole*k_;
        if(e>0){fore+=(Ball*(1-std::cos(e))+Sole*std::sin(e))*k_;up+=(Ball*std::sin(e)-Sole*(1-std::cos(e)))*k_;}
        o.ankle={(i?-1:1)*side,fore,up};o.toe=wrap(f.yaw-yaw_)*(i?-1:1)*180/Pi+7-4*run;o.heel=heel;o.air=f.air;}
    return g;}
}
