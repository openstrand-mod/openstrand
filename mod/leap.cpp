#include "leap.h"
#include <algorithm>
#include <cmath>
namespace mod::leap {
namespace {
constexpr double Rad=3.14159265358979323846/180;
double len(const Vec3& v){return std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);}
}
double pitchOf(const In& in){return std::clamp(42+in.pitch*.8,18.,82.);}
Vec3 Leaper::launch(const In& in,const Tune& t,double part) const {
    // From a tenth of the way with a short press to all of it; bounding on makes it longer.
    const double more=std::min(BoundMax,std::pow(BoundMore,double(bounds_))),metres=std::min(MetresMax,t.metres*(.12+.88*part)*more),tilt=pitchOf(in);
    // The way he steers, else the way he looks.
    double yaw=in.yaw;if(std::hypot(in.forward,in.right)>.3)yaw+=std::atan2(in.right,in.forward)/Rad;
    const auto h=field::heading(yaw,tilt);const double s=std::min(SpeedMax,field::throwSpeed(metres,tilt,t.weight));return {h[0]*s,h[1]*s,h[2]*s};}
void Leaper::toss(const Vec3& from,const Vec3& speed){at_=from;v_=speed;phase_=Phase::Air;air_=0;held_=0;bounds_=0;if(std::hypot(speed[0],speed[1])>.5)yaw_=std::atan2(speed[0],speed[1])/Rad;}
void Leaper::stop(){phase_=Phase::Ground;v_={};held_=0;bounds_=0;since_=1e9;}
std::vector<Vec3> Leaper::arc(const Vec3& sam,const In& in,const Tune& t,const World& w,unsigned most) const {
    std::vector<Vec3> out{sam};if(t.metres<=0)return out;
    Vec3 p=sam,v=launch(in,t,std::clamp((held_-TapS)/(ChargeS-TapS),0.,1.));const double g=field::G*t.weight,all=std::max(.6,2*v[2]/g),dt=std::max(.05,all*1.5/double(most));
    for(unsigned i=0;i<most;++i){
        Vec3 q{p[0]+v[0]*dt,p[1]+v[1]*dt,p[2]+v[2]*dt-g*dt*dt/2};v[2]-=g*dt;
        if(w.hit)if(const auto h=w.hit({p[0],p[1],p[2]+.3},{q[0],q[1],q[2]+.1})){out.push_back(*h);return out;}
        out.push_back(q);p=q;}
    return out;}
Out Leaper::step(double dt,const Vec3& sam,const In& in,const Tune& t,const World& w,const field::Pull& pull){
    Out out;dt=std::clamp(dt,0.,.1);const bool pressed=in.jump&&!was_,released=!in.jump&&was_;was_=in.jump;since_+=dt;padAt_+=dt;
    auto leave=[&](const Vec3& v){v_=v;at_=sam;phase_=Phase::Air;air_=0;left_=t.again;out.left=true;if(std::hypot(v[0],v[1])>.5)yaw_=std::atan2(v[0],v[1])/Rad;};
    if(!flying()){
        at_=sam;
        if(since_>BoundS&&phase_==Phase::Ground)bounds_=0;
        if(pull.thrown&&padAt_>1.2){padAt_=0;held_=0;leave(*pull.thrown);}                                   // on a pad: at once, whatever he does
        else if(pull.grip>0&&(len(pull.flow)*pull.grip>field::G*1.5||pull.flow[2]>1.5)){leave({pull.flow[0]*.2,pull.flow[1]*.2,std::max(2.5,pull.flow[2]*.4)});}   // a well or a rising wind takes his feet off the ground
        else if(t.metres>0){
            if(pressed&&since_<=BoundS){++bounds_;held_=0;leave(launch(in,t,1));}                              // as he lands: on, and further
            else if(in.jump){held_+=dt;if(held_>TapS)phase_=Phase::Charge;}
            else{const double held=held_;held_=0;phase_=Phase::Ground;if(released&&held>TapS)leave(launch(in,t,std::clamp((held-TapS)/(ChargeS-TapS),0.,1.)));}
        }else{held_=0;phase_=Phase::Ground;}
        out.charge=phase_==Phase::Charge?std::clamp((held_-TapS)/(ChargeS-TapS),0.,1.):0;out.phase=phase_;return out;}
    // In the air.
    air_+=dt;
    if(pressed&&left_>0&&air_>.25){--left_;v_=launch(in,t,.8);air_=0;out.again=true;yaw_=std::atan2(v_[0],v_[1])/Rad;}
    const auto ahead=field::heading(in.yaw,0),side=field::heading(in.yaw+90,0);const double g=field::G*t.weight*pull.weight;
    if(pull.thrown&&padAt_>1.2){padAt_=0;v_=*pull.thrown;}
    phase_=t.glide&&in.jump&&v_[2]<0&&air_>.4?Phase::Glide:Phase::Air;
    for(size_t i=0;i<2;++i)v_[i]+=(ahead[i]*in.forward+side[i]*in.right)*t.steer*dt;
    if(phase_!=Phase::Glide)v_[2]-=g*dt;
    else{const double k=1-std::exp(-dt*3);v_[2]+=(-GlideSink-v_[2])*k;const double s=std::hypot(v_[0],v_[1]);const auto h=field::heading(yaw_,0);
        if(s<GlideSpeed)for(size_t i=0;i<2;++i)v_[i]+=(h[i]*GlideSpeed-v_[i])*k*.6;}
    if(pull.grip>0){const double k=1-std::exp(-dt*pull.grip);for(size_t i=0;i<3;++i)v_[i]+=(pull.flow[i]-v_[i])*k;}
    if(const double s=len(v_);s>SpeedMax)for(auto& q:v_)q*=SpeedMax/s;
    if(const double s=std::hypot(v_[0],v_[1]);s>1.5){double d=std::remainder(std::atan2(v_[0],v_[1])/Rad-yaw_,360.);yaw_+=d*(1-std::exp(-dt*6));}
    Vec3 next{at_[0]+v_[0]*dt,at_[1]+v_[1]*dt,at_[2]+v_[2]*dt};
    // A wall at his middle: he loses what he has into it and falls along it.
    if(w.hit&&std::hypot(v_[0],v_[1])>.1){const Vec3 a{at_[0],at_[1],at_[2]+Body};const double s=std::hypot(next[0]-at_[0],next[1]-at_[1]),m=(s+.5)/std::max(s,1e-9);
        if(const auto h=w.hit(a,{at_[0]+(next[0]-at_[0])*m,at_[1]+(next[1]-at_[1])*m,next[2]+Body});h&&(*h)[2]>next[2]+.6){v_[0]*=-.12;v_[1]*=-.12;next[0]=at_[0];next[1]=at_[1];}}
    // The ground: reached on the way down, or on the way up against a slope.
    if(w.ground&&(v_[2]<=0||air_>.15))if(const auto z=w.ground(next[0],next[1],std::max(at_[2],next[2])+.5);z&&next[2]<=*z+(v_[2]<=0?.02:-.1)){
        out.landed=true;out.fall=std::max(0.,-v_[2]);next[2]=*z;at_=next;v_={};phase_=Phase::Ground;since_=0;held_=0;out.phase=Phase::Ground;return out;}
    at_=next;out.phase=phase_;return out;}
}
