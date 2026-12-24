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
Vec3 Leaper::hop(const In& in){
    const double on=std::min(1.,std::hypot(in.forward,in.right));const auto h=field::heading(in.yaw+(on>.3?std::atan2(in.right,in.forward)/Rad:0),0);return {h[0]*HopOn*on,h[1]*HopOn*on,HopUp};}
namespace {
Vec3 lies(const field::Barrel& b,double yaw,double tilt){   // his feet: his head looks out of the mouth
    const auto h=field::heading(yaw,tilt);return {b.middle[0]+h[0]*.35,b.middle[1]+h[1]*.35,b.middle[2]+field::barrelLift(tilt)+h[2]*.35};}
}
std::array<double,9> Leaper::rows() const {
    // How far he leans forward from standing: not at all (90), along the barrel, along his way up, and then upright again within a good second.
    double t=90;if(phase_==Phase::Barrel)t=aim_;else if(flying()&&shot_)t=down_>1e8?std::clamp(std::atan2(v_[2],std::hypot(v_[0],v_[1]))/Rad,0.,90.):std::min(90.,down_*75);
    const double y=yaw_*Rad,s=std::sin(y),c=std::cos(y),a=std::sin(t*Rad),b=std::cos(t*Rad);return {c,-s,0,s*a,c*a,-b,s*b,c*b,a};}
void Leaper::toss(const Vec3& from,const Vec3& speed){at_=from;v_=speed;phase_=Phase::Air;air_=0;held_=0;bounds_=0;weight_=1;shot_=false;loose_=0;down_=1e9;if(std::hypot(speed[0],speed[1])>.5)yaw_=std::atan2(speed[0],speed[1])/Rad;}
void Leaper::stop(){phase_=Phase::Ground;v_={};held_=0;bounds_=0;since_=1e9;shot_=false;}
std::vector<Vec3> Leaper::arc(const Vec3& sam,const In& in,const Tune& t,const World& w,unsigned most) const {
    std::vector<Vec3> out{sam};const bool gun=phase_==Phase::Barrel;if(t.metres<=0&&!gun)return out;
    Vec3 p=sam,v;double g=field::G*t.weight;
    if(gun){const auto h=field::heading(yaw_,aim_);const double s=std::min(SpeedMax,field::throwSpeed(in_.metres,aim_,1));v={h[0]*s,h[1]*s,h[2]*s};g=field::G;p=lies(in_,yaw_,aim_);for(size_t i=0;i<3;++i)p[i]+=h[i]*2;out[0]=p;}
    else v=launch(in,t,std::clamp((held_-TapS)/(ChargeS-TapS),0.,1.));
    const double all=std::max(.6,2*v[2]/g),dt=std::max(.05,all*1.5/double(most));
    for(unsigned i=0;i<most;++i){
        Vec3 q{p[0]+v[0]*dt,p[1]+v[1]*dt,p[2]+v[2]*dt-g*dt*dt/2};v[2]-=g*dt;
        if(w.hit)if(const auto h=w.hit({p[0],p[1],p[2]+.3},{q[0],q[1],q[2]+.1})){out.push_back(*h);return out;}
        out.push_back(q);p=q;}
    return out;}
Out Leaper::step(double dt,const Vec3& sam,const In& in,const Tune& t,const World& w,const field::Pull& pull){
    Out out;dt=std::clamp(dt,0.,.1);const bool pressed=in.jump&&!was_,released=!in.jump&&was_;was_=in.jump;since_+=dt;padAt_+=dt;
    auto leave=[&](const Vec3& v,double weight){v_=v;at_=sam;phase_=Phase::Air;air_=loose_=0;left_=t.again;weight_=weight;shot_=false;down_=1e9;out.left=true;if(std::hypot(v[0],v[1])>.5)yaw_=std::atan2(v[0],v[1])/Rad;};
    // In a cannon: it follows his look. The jump button fires, and he can climb out again.
    if(phase_==Phase::Barrel){
        yaw_+=std::remainder(in.yaw-yaw_,360.)*(1-std::exp(-dt*7));aim_+=(std::clamp(35+in.pitch*1.1,field::BarrelLow,field::BarrelHigh)-aim_)*(1-std::exp(-dt*7));at_=lies(in_,yaw_,aim_);
        if(pressed){const auto h=field::heading(yaw_,aim_);const double s=std::min(SpeedMax,field::throwSpeed(in_.metres,aim_,1));Vec3 mouth=at_;for(size_t i=0;i<3;++i)mouth[i]+=h[i]*2;
            leave({h[0]*s,h[1]*s,h[2]*s},1);at_=mouth;shot_=true;out.fired=true;padAt_=0;out.phase=phase_;return out;}
        if(in.out){const auto h=field::heading(yaw_,0);at_={in_.middle[0]-h[0]*(field::BarrelReach+.8),in_.middle[1]-h[1]*(field::BarrelReach+.8),in_.middle[2]+.1};v_={};phase_=Phase::Ground;padAt_=0;since_=1e9;out.landed=true;}
        out.phase=phase_;return out;}
    if(!flying()){
        at_=sam;
        if(since_>BoundS&&phase_==Phase::Ground)bounds_=0;
        if(pull.thrown&&padAt_>1.2){padAt_=0;held_=0;leave(*pull.thrown,1);}                                   // on a pad: at once, whatever he does
        else if(pull.barrel&&padAt_>2.5){padAt_=0;held_=0;in_=*pull.barrel;yaw_=in_.yaw;aim_=in_.tilt;phase_=Phase::Barrel;at_=lies(in_,yaw_,aim_);out.loaded=true;out.phase=phase_;return out;}   // into it; not at once again after a shot
        else if(pull.grip>0&&(len(pull.flow)*pull.grip>field::G*1.5||pull.flow[2]>1.5)){leave({pull.flow[0]*.2,pull.flow[1]*.2,std::max(2.5,pull.flow[2]*.4)},1);}   // a well or a rising wind takes his feet off the ground
        else if(t.metres>0){
            if(pressed&&since_<=BoundS){++bounds_;held_=0;leave(launch(in,t,1),t.weight);}                              // as he lands: on, and further
            else if(in.jump){held_+=dt;if(held_>TapS)phase_=Phase::Charge;}
            else{const double held=held_;held_=0;phase_=Phase::Ground;if(released&&held>TapS)leave(launch(in,t,std::clamp((held-TapS)/(ChargeS-TapS),0.,1.)),t.weight);else if(released&&pull.weight<=Moon)leave(hop(in),1);}
        }else{held_=0;phase_=Phase::Ground;if(pressed&&pull.weight<=Moon)leave(hop(in),1);}
        out.charge=phase_==Phase::Charge?std::clamp((held_-TapS)/(ChargeS-TapS),0.,1.):0;out.phase=phase_;return out;}
    // In the air.
    air_+=dt;
    // In a well the jump throws him out of it, the way he looks, whatever else he can do here.
    loose_=pull.sling>0?std::max(0.,loose_-dt):0;
    if(pressed&&pull.sling>0&&loose_<=0&&air_>.25){const auto h=field::heading(in.yaw,std::clamp(in.pitch+15,-40.,85.));for(size_t i=0;i<3;++i)v_[i]=h[i]*std::min(SpeedMax,pull.sling);weight_=1;shot_=false;air_=0;loose_=SlingS;out.again=true;yaw_=in.yaw;}
    else if(pressed&&left_>0&&air_>.25){--left_;v_=launch(in,t,.8);weight_=t.weight;shot_=false;air_=0;out.again=true;yaw_=std::atan2(v_[0],v_[1])/Rad;}
    const auto ahead=field::heading(in.yaw,0),side=field::heading(in.yaw+90,0);if(pull.thrown&&padAt_>1.2){padAt_=0;v_=*pull.thrown;weight_=1;shot_=false;}
    const double g=field::G*weight_*(loose_>0?1:pull.weight);
    phase_=t.glide&&in.jump&&v_[2]<0&&air_>.4?Phase::Glide:Phase::Air;
    for(size_t i=0;i<2;++i)v_[i]+=(ahead[i]*in.forward+side[i]*in.right)*t.steer*dt;
    if(phase_!=Phase::Glide)v_[2]-=g*dt;
    else{const double k=1-std::exp(-dt*3);v_[2]+=(-GlideSink-v_[2])*k;const double s=std::hypot(v_[0],v_[1]);const auto h=field::heading(yaw_,0);
        if(s<GlideSpeed)for(size_t i=0;i<2;++i)v_[i]+=(h[i]*GlideSpeed-v_[i])*k*.6;}
    if(v_[2]<0)down_=down_>1e8?0:down_+dt;
    if(pull.grip>0&&loose_<=0){const double k=1-std::exp(-dt*pull.grip);for(size_t i=0;i<3;++i)v_[i]+=(pull.flow[i]-v_[i])*k;}
    if(const double s=len(v_);s>SpeedMax)for(auto& q:v_)q*=SpeedMax/s;
    if(const double s=std::hypot(v_[0],v_[1]);s>1.5){double d=std::remainder(std::atan2(v_[0],v_[1])/Rad-yaw_,360.);yaw_+=d*(1-std::exp(-dt*6));}
    Vec3 next{at_[0]+v_[0]*dt,at_[1]+v_[1]*dt,at_[2]+v_[2]*dt};
    // A wall at his middle: he loses what he has into it and falls along it.
    if(w.hit&&std::hypot(v_[0],v_[1])>.1){const Vec3 a{at_[0],at_[1],at_[2]+Body};const double s=std::hypot(next[0]-at_[0],next[1]-at_[1]),m=(s+.5)/std::max(s,1e-9);
        if(const auto h=w.hit(a,{at_[0]+(next[0]-at_[0])*m,at_[1]+(next[1]-at_[1])*m,next[2]+Body});h&&(*h)[2]>next[2]+.6){v_[0]*=-.12;v_[1]*=-.12;next[0]=at_[0];next[1]=at_[1];}}
    // The ground: reached on the way down, or on the way up against a slope.
    if(w.ground&&(v_[2]<=0||air_>.15))if(const auto z=w.ground(next[0],next[1],std::max(at_[2],next[2])+.5);z&&next[2]<=*z+(v_[2]<=0?.02:-.1)){
        out.landed=true;out.fall=std::max(0.,-v_[2]);next[2]=*z;at_=next;v_={};shot_=false;phase_=Phase::Ground;since_=0;held_=0;out.phase=Phase::Ground;return out;}
    at_=next;out.phase=phase_;return out;}
}
