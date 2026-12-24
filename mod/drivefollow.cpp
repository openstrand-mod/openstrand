#include "drivefollow.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
// The pure rules of the driven follower (drivefollow.h). Mutants: MUTANT_DRIVEFOLLOW_* (drivefollow_test.cpp).
// Design from Stranded Together (TrollTaylor/stranded-together@937adbe): native/mod/vehicle_wire.{hpp,cpp} (HermitePos,
// Extrapolate, FollowVelocity, SteerTrim, DriveTeleport, FootprintsOverlap), vehicle_drive.cpp (the follow rules).
namespace mod::drivefollow {
namespace {
constexpr double Pi=3.141592653589793;
bool finite3(const Vec& v){return std::isfinite(v[0])&&std::isfinite(v[1])&&std::isfinite(v[2]);}
double norm3(const Vec& v){return std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);}
bool velOk(const Vec& v){return finite3(v)&&norm3(v)<=100.0;}
double clampd(double x,double lo,double hi){return x<lo?lo:x>hi?hi:x;}
bool rowsOk(const Rows& r){
    for(float x:r)if(!std::isfinite(x)||std::fabs(x)>1.5f)return false;
    for(int i=0;i<3;++i){const double n=std::sqrt(double(r[3*i])*r[3*i]+double(r[3*i+1])*r[3*i+1]+double(r[3*i+2])*r[3*i+2]);if(n<0.9||n>1.1)return false;}
    return true;
}
}
// ---------------------------------------------------------------- inputs
Inputs idleInputs(){
    Inputs in;in.valid=true;const float one=1.0f;
    for(int off:{0x14,0x18,0x1C,0x2C})std::memcpy(in.bytes.data()+off-8,&one,4);
    in.bytes[0x34-8]=1;
    return in;
}
namespace { float mostOf(size_t offset){return offset==BrakeOffset?BrakeMost:InputMost;} }
bool inputsOk(const Inputs& in){
    for(size_t i=0;i<44;i+=4){float f;std::memcpy(&f,in.bytes.data()+i,4);if(!std::isfinite(f)||std::fabs(f)>mostOf(i))return false;}
    for(size_t i=44;i<47;++i)if(in.bytes[i]>1)return false;
    return in.bytes[47]==0;
}
Inputs saneInputs(const Inputs& given){
    Inputs in=given;
    for(size_t i=0;i<44;i+=4){float f;std::memcpy(&f,in.bytes.data()+i,4);f=std::isfinite(f)?std::fmin(mostOf(i),std::fmax(-mostOf(i),f)):0;std::memcpy(in.bytes.data()+i,&f,4);}
    for(size_t i=44;i<47;++i)in.bytes[i]=in.bytes[i]?1:0;
    in.bytes[47]=0;in.valid=true;return in;
}
Inputs withSteer(Inputs in,double trim){
    float f;std::memcpy(&f,in.bytes.data()+SteerOffset,4);
    if(!std::isfinite(f))f=0;
    double v=f+(std::isfinite(trim)?trim:0.0);
    v=clampd(v,-1.0,1.0);f=float(v);
    std::memcpy(in.bytes.data()+SteerOffset,&f,4);
    return in;
}
// ---------------------------------------------------------------- maths
double wrapPi(double a){
    if(!std::isfinite(a))return 0;
    while(a>Pi)a-=2*Pi;
    while(a<-Pi)a+=2*Pi;
    return a;
}
double yawOf(const Rows& r){return std::atan2(double(r[4]),double(r[3]));}
Rows yawed(const Rows& r,double rad){
    const double c=std::cos(rad),s=std::sin(rad);Rows o=r;
    for(int i=0;i<3;++i){const double x=r[3*i],y=r[3*i+1];o[3*i]=float(x*c-y*s);o[3*i+1]=float(x*s+y*c);}
    return o;
}
double angleBetween(const Rows& a,const Rows& b){
    double tr=0;for(int i=0;i<9;++i)tr+=double(a[i])*b[i];
    return std::acos(clampd((tr-1.0)/2.0,-1.0,1.0))*180.0/Pi;
}
std::array<float,4> quatOf(const Rows& r){
    const double m00=r[0],m01=r[1],m02=r[2],m10=r[3],m11=r[4],m12=r[5],m20=r[6],m21=r[7],m22=r[8];
    double x,y,z,w;const double tr=m00+m11+m22;
    if(tr>0){const double s=std::sqrt(tr+1.0)*2;w=0.25*s;x=(m21-m12)/s;y=(m02-m20)/s;z=(m10-m01)/s;}
    else if(m00>m11&&m00>m22){const double s=std::sqrt(1.0+m00-m11-m22)*2;w=(m21-m12)/s;x=0.25*s;y=(m01+m10)/s;z=(m02+m20)/s;}
    else if(m11>m22){const double s=std::sqrt(1.0+m11-m00-m22)*2;w=(m02-m20)/s;x=(m01+m10)/s;y=0.25*s;z=(m12+m21)/s;}
    else{const double s=std::sqrt(1.0+m22-m00-m11)*2;w=(m10-m01)/s;x=(m02+m20)/s;y=(m12+m21)/s;z=0.25*s;}
    const double n=std::sqrt(x*x+y*y+z*z+w*w);
    if(!(n>1e-9))return {0,0,0,1};
    return {float(x/n),float(y/n),float(z/n),float(w/n)};
}
Rows rowsOf(const std::array<float,4>& q){
    const double n=std::sqrt(double(q[0])*q[0]+double(q[1])*q[1]+double(q[2])*q[2]+double(q[3])*q[3]);
    if(!(n>1e-9))return Identity;
    const double x=q[0]/n,y=q[1]/n,z=q[2]/n,w=q[3]/n;
    return {float(1-2*(y*y+z*z)),float(2*(x*y-z*w)),float(2*(x*z+y*w)),
            float(2*(x*y+z*w)),float(1-2*(x*x+z*z)),float(2*(y*z-x*w)),
            float(2*(x*z-y*w)),float(2*(y*z+x*w)),float(1-2*(x*x+y*y))};
}
// ---------------------------------------------------------------- the track
bool Track::push(Frame f){
    if(!finite3(f.pos)||std::fabs(f.pos[0])>1e7||std::fabs(f.pos[1])>1e7||std::fabs(f.pos[2])>1e7||!rowsOk(f.rows))return false;
    if(f.haveVel&&!finite3(f.vel))f.haveVel=false;
    if(f.haveYaw&&!std::isfinite(f.yawRate))f.haveYaw=false;
    if(f.inputs.valid&&!inputsOk(f.inputs))f.inputs.valid=false;
#ifndef MUTANT_DRIVEFOLLOW_TRACK_ORDER
    if(!frames_.empty()&&f.t<=frames_.back().t)return false;
#endif
    if(!frames_.empty()){
        Frame& p=frames_.back();const double dt=(double(f.t)-double(p.t))/1000.0;
        if(dt>=0.015&&dt<=1.0){
            const Vec d{(f.pos[0]-p.pos[0])/dt,(f.pos[1]-p.pos[1])/dt,(f.pos[2]-p.pos[2])/dt};
            const double w=wrapPi(yawOf(f.rows)-yawOf(p.rows))/dt;
            if(!f.haveVel){f.vel=d;f.haveVel=true;f.derivedVel=true;}
            if(!f.haveYaw){f.yawRate=w;f.haveYaw=true;f.derivedYaw=true;}
            // the earlier frame had nothing of its own (the first of a stream, or derived from a longer gap): the interval's mean
            if(!p.haveVel){p.vel=d;p.haveVel=true;p.derivedVel=true;}
            if(!p.haveYaw){p.yawRate=w;p.haveYaw=true;p.derivedYaw=true;}
        }
    }
    frames_.push_back(std::move(f));
    if(frames_.size()>FrameCap)frames_.erase(frames_.begin());
    return true;
}
std::optional<Target> Track::at(uint64_t ms) const{
    if(frames_.empty())return std::nullopt;
    auto make=[](const Frame& f,Source s){Target t;t.pos=f.pos;t.rows=f.rows;t.vel=f.haveVel?f.vel:Vec{};t.yawRate=f.haveYaw?f.yawRate:0;t.source=s;t.newest=f.t;return t;};
    const Frame& last=frames_.back();
    if(ms>=last.t){
        const double ahead=double(ms-last.t);
        if(ahead<=0)return make(last,Source::Interpolated);
        Target t=make(last,Source::Extrapolated);
#ifndef MUTANT_DRIVEFOLLOW_EXTRAPOLATE_FOREVER
        const double used=std::min(ahead,ExtrapolateMaxMs);
#else
        const double used=ahead;
#endif
        const bool ok=last.haveVel&&velOk(last.vel);
        for(int i=0;i<3;++i)t.pos[i]=last.pos[i]+(ok?last.vel[i]*used/1000.0:0.0);
        if(last.haveYaw&&std::isfinite(last.yawRate))t.rows=yawed(last.rows,last.yawRate*used/1000.0);
        if(ahead>ExtrapolateMaxMs){t.source=Source::Held;t.vel={};t.yawRate=0;}   // a lost stream: it stands where it was last going
        return t;
    }
    if(ms<=frames_.front().t)return make(frames_.front(),Source::Interpolated);
    size_t i=1;while(i<frames_.size()&&frames_[i].t<ms)++i;
    const Frame& a=frames_[i-1];const Frame& b=frames_[i];
    const double span=double(b.t-a.t),f=(double(ms)-double(a.t))/span,h=span/1000.0;
    Target t=make(a,Source::Interpolated);
    const bool cubic=a.haveVel&&b.haveVel&&velOk(a.vel)&&velOk(b.vel)&&h>0&&h<1.0;
    if(cubic){
        const double f2=f*f,f3=f2*f,h00=2*f3-3*f2+1,h10=f3-2*f2+f,h01=-2*f3+3*f2,h11=f3-f2;
        for(int k=0;k<3;++k)t.pos[k]=h00*a.pos[k]+h10*h*a.vel[k]+h01*b.pos[k]+h11*h*b.vel[k];
    }else for(int k=0;k<3;++k)t.pos[k]=a.pos[k]+(b.pos[k]-a.pos[k])*f;
    auto qa=quatOf(a.rows),qb=quatOf(b.rows);
    if(qa[0]*qb[0]+qa[1]*qb[1]+qa[2]*qb[2]+qa[3]*qb[3]<0)for(float& v:qb)v=-v;
    std::array<float,4> q;for(int k=0;k<4;++k)q[k]=float(qa[k]+(qb[k]-qa[k])*f);
    t.rows=rowsOf(q);
    if(a.haveVel&&b.haveVel)for(int k=0;k<3;++k)t.vel[k]=a.vel[k]+(b.vel[k]-a.vel[k])*f;
    if(a.haveYaw&&b.haveYaw)t.yawRate=a.yawRate+(b.yawRate-a.yawRate)*f;
    return t;
}
Track::Replay Track::inputsAt(uint64_t ms,double staleMs) const{
    Replay r;
    const double want=double(ms)+InputLeadMs;const Frame* best=nullptr;double bd=1e18;
    for(auto& f:frames_){if(!f.inputs.valid)continue;const double d=std::fabs(double(f.t)-want);if(d<bd){bd=d;best=&f;}}
    if(!best)return r;
    r.inputs=best->inputs;
#ifndef MUTANT_DRIVEFOLLOW_INPUTS_STALE
    r.fresh=double(ms)-double(best->t)<=staleMs;
#else
    r.fresh=true;
#endif
    return r;
}
double Track::silentMs(uint64_t ms) const{
    if(frames_.empty()||ms<=frames_.back().t)return 0;
    return double(ms-frames_.back().t);
}
// ---------------------------------------------------------------- what is heard
void HeardStream::add(uint32_t clock,uint64_t heardMs,const Heard& h){
    if(!have_){have_=true;ext_=int64_t(clock);}
    else{
        const int32_t d=int32_t(clock-lastClock_);   // the sender's clock wraps; a small step back is an old datagram
        if(d<=0&&d>-5000)return;                    // reordered or repeated: the newest stays newest
        if(d<=-5000){items_.clear();ext_=int64_t(clock);}   // another clock (the sender restarted): start again
        else ext_+=d;
    }
    lastClock_=clock;
    items_.push_back({ext_,heardMs,h});
    if(items_.size()>Cap)items_.pop_front();
}
std::optional<Heard> HeardStream::at(uint64_t ms,double maxGapMs) const{
    if(items_.empty())return std::nullopt;
    // The sender's clock on ours: the quickest datagram of the window arrived after the link's least delay, as the core's clock does it.
    int64_t offset=INT64_MAX;
    for(auto& i:items_)offset=std::min(offset,int64_t(i.heard)-i.sent);
    Heard out;out.kind=items_.back().h.kind;
    double bi=1e18,bb=1e18;
    for(auto& i:items_){
        if(i.h.kind!=out.kind)continue;
        const double d=std::fabs(double(i.sent+offset)-double(ms));
        if(i.h.inputs.valid&&d<bi&&d<=maxGapMs){bi=d;out.inputs=i.h.inputs;}
        if(i.h.haveBody&&d<bb&&d<=maxGapMs){bb=d;out.haveBody=true;out.vel=i.h.vel;out.yawRate=i.h.yawRate;}
    }
    return out;
}
// ---------------------------------------------------------------- the controller
void follow(const FollowIn& in,const Gains& g,std::array<double,3>& bias,FollowOut& out){
    FollowOut o;
    double dt=in.dt;if(!(dt>0.001))dt=0.001;if(dt>0.1)dt=0.1;
    Vec up{in.rows[6],in.rows[7],in.rows[8]};
    const double un=norm3(up);
    if(!(un>0.5)||!std::isfinite(un))up={0,0,1};else for(double& c:up)c/=un;
    auto horiz=[&](Vec v){const double d=v[0]*up[0]+v[1]*up[1]+v[2]*up[2];for(int i=0;i<3;++i)v[i]-=d*up[i];return v;};
    Vec e=in.err;for(double& c:e)if(!std::isfinite(c))c=0;
    Vec f=horiz(Vec{in.rows[3],in.rows[4],in.rows[5]});
    double fn=norm3(f);
    if(!(fn>0.3)||!std::isfinite(fn)){f={0,1,0};fn=1;}
    for(double& c:f)c/=fn;
    const Vec right{f[1]*up[2]-f[2]*up[1],f[2]*up[0]-f[0]*up[2],f[0]*up[1]-f[1]*up[0]};
    auto dot=[](const Vec& x,const Vec& y){return x[0]*y[0]+x[1]*y[1]+x[2]*y[2];};
    const double en=norm3(e),gain=en>g.farM?g.farGain:1.0;
    const double beta=1.0-std::exp(-dt/(g.tau>0.001?g.tau:0.001));
    Vec vn,vt;
    for(int i=0;i<3;++i){vn[i]=std::isfinite(in.vNow[i])?in.vNow[i]:0.0;vt[i]=std::isfinite(in.vTarget[i])?in.vTarget[i]:0.0;}
    const double eAl=dot(e,f),eLat=dot(e,right),vAl=dot(vn,f),vLat=dot(vn,right),tAl=dot(vt,f),tLat=dot(vt,right);
    if(in.still)bias={0,0,0};
    else{
#ifndef MUTANT_DRIVEFOLLOW_NO_BIAS_CLAMP
        bias[0]=clampd(bias[0]+g.ki*eAl*dt,-g.maxBias,g.maxBias);
#else
        bias[0]+=g.ki*eAl*dt;
#endif
        bias[1]=bias[2]=0;
    }
    const double mc=g.maxCorr*gain;
#ifndef MUTANT_DRIVEFOLLOW_NO_CORR_CLAMP
    const double cAl=clampd(g.kp*gain*eAl+bias[0],-mc,mc);
#else
    const double cAl=g.kp*gain*eAl+bias[0];
#endif
#ifndef MUTANT_DRIVEFOLLOW_CORR_SIGN
    double dvAl=beta*(tAl+cAl-vAl);
#else
    double dvAl=beta*(tAl-cAl-vAl);
#endif
    const double mal=g.maxDv*gain;
#ifndef MUTANT_DRIVEFOLLOW_NO_DV_CLAMP
    dvAl=clampd(dvAl,-mal,mal);
#endif
    // sideways only a little: a push at the centre of mass tips a truck over; the side error goes through the yaw below
#ifndef MUTANT_DRIVEFOLLOW_LAT_PUSH
    const double dvLat=clampd(beta*(tLat+g.kpLat*eLat-vLat),-g.maxDvLat,g.maxDvLat);
#else
    const double dvLat=beta*(tLat+g.kpLat*eLat-vLat)*20;
#endif
    for(int i=0;i<3;++i){const double d=dvAl*f[i]+dvLat*right[i];o.dv[i]=float(d);o.vSet[i]=float(vn[i]+d);}
    double yawErr=wrapPi(in.yawErr);
    if(std::fabs(vAl)>g.latMinSpeed){
        const double ahead=std::max(g.latMinM,std::fabs(vAl)*g.latAheadS);
        double th=clampd(std::atan2(eLat,ahead),-g.latMaxRad,g.latMaxRad)*g.latSign;
        yawErr-=vAl>0?th:-th;   // the target to the right: turn right (negative yaw) going forward
    }
#ifndef MUTANT_DRIVEFOLLOW_NO_YAW_CLAMP
    const double yc=clampd(g.kyaw*gain*yawErr,-g.maxYawCorr,g.maxYawCorr);
#else
    const double yc=g.kyaw*gain*yawErr;
#endif
    const double wn=std::isfinite(in.wNow)?in.wNow:0.0,wt=std::isfinite(in.wTarget)?in.wTarget:0.0;
    double dw=in.yaw?beta*(wt+yc-wn):0.0;
    const double mdw=g.maxDw*gain;
    dw=clampd(dw,-mdw,mdw);
    o.dw=dw;o.wSet=wn+dw;o.yawCmd=yawErr;
    out=o;
}
double steerTrim(double yawCmd,double vAlong,const Gains& g){
    if(!std::isfinite(yawCmd)||!std::isfinite(vAlong)||std::fabs(vAlong)<g.latMinSpeed)return 0;
    return clampd(-g.kSteer*yawCmd*(vAlong>0?1.0:-1.0),-g.maxSteer,g.maxSteer);
}
// ---------------------------------------------------------------- the snap rule
const char* snapName(Snap s){
    switch(s){case Snap::None:return "none";case Snap::Far:return "far";case Snap::Angle:return "angle";case Snap::Stuck:return "stuck";case Snap::Stopped:return "stopped";}
    return "?";
}
Snap snapDecision(const SnapIn& in){
    if(in.sinceLastMs<GapMs)return Snap::None;
    if(in.errM>=(in.carried?FarCarriedM:FarM))return Snap::Far;
#ifndef MUTANT_DRIVEFOLLOW_SNAP_ANGLE
    if(in.angDeg>=(in.carried?AngleCarriedDeg:AngleDeg))return Snap::Angle;
#endif
    if(in.carried){
        // a re-seat at a standstill: both stand, the owner's for ParkedMs, ours still off
        if(in.stillMs>=StoppedMs&&in.ownerStillMs>=ParkedMs&&(in.errM>=StoppedM||in.angDeg>=ParkedDeg))return Snap::Stopped;
        return Snap::None;
    }
#ifndef MUTANT_DRIVEFOLLOW_SNAP_STUCK
    if(in.stuckMs>=StuckMs&&in.errM>=StuckM&&in.errM>=StuckFall*in.stuckErr0)return Snap::Stuck;
#endif
    if(in.ownerStillMs>=ParkedMs&&(in.errM>=ParkedM||in.angDeg>=ParkedDeg))return Snap::Stopped;
    if(in.stillMs>=StoppedMs&&in.errM>=StoppedM&&in.samDistM>StoppedNearM)return Snap::Stopped;
    return Snap::None;
}
Foot footOf(uint8_t kind,const Vec& c,const Rows& rows){
    Foot f;f.c=c;f.rows=rows;
    if(kind==1)f.half={0.6f,1.4f,0.9f};          // bike (with a margin)
    else f.half={1.5f,4.4f,2.0f};                // truck
    return f;
}
bool footprintsOverlap(const Foot& a,const Foot& b){
    if(std::fabs(a.c[2]-b.c[2])>double(a.half[2])+b.half[2])return false;
    auto axis=[](const Foot& f,int k,double (&o)[2]){
        o[0]=f.rows[3*k];o[1]=f.rows[3*k+1];const double n=std::sqrt(o[0]*o[0]+o[1]*o[1]);
        if(n>1e-6){o[0]/=n;o[1]/=n;}else{o[0]=k==0?1:0;o[1]=k==0?0:1;}
    };
    double ax[4][2];axis(a,0,ax[0]);axis(a,1,ax[1]);axis(b,0,ax[2]);axis(b,1,ax[3]);
    const double d[2]={b.c[0]-a.c[0],b.c[1]-a.c[1]};
    for(auto& n:ax){
        auto radius=[&](const Foot& f){double r=0;for(int k=0;k<2;++k){double e[2];axis(f,k,e);r+=f.half[k]*std::fabs(e[0]*n[0]+e[1]*n[1]);}return r;};
        if(std::fabs(d[0]*n[0]+d[1]*n[1])>radius(a)+radius(b))return false;
    }
    return true;
}
bool clearAt(const Foot& target,const std::optional<Vec>& porter,const std::vector<Foot>& others){
    if(porter){
        const Vec d{(*porter)[0]-target.c[0],(*porter)[1]-target.c[1],(*porter)[2]-target.c[2]};bool inside=true;
        for(int k=0;k<3;++k){const double along=d[0]*target.rows[3*k]+d[1]*target.rows[3*k+1]+d[2]*target.rows[3*k+2];if(std::fabs(along)>target.half[k]+0.6){inside=false;break;}}
#ifndef MUTANT_DRIVEFOLLOW_CLEAR_PORTER
        if(inside)return false;
#endif
    }
    for(auto& o:others)
#ifndef MUTANT_DRIVEFOLLOW_CLEAR_VEHICLES
        if(footprintsOverlap(target,o))return false;
#else
        (void)o;
#endif
    return true;
}
// ---------------------------------------------------------------- sign probe
void SignProbe::add(double a,double b,double minA,double minB){
    if(!std::isfinite(a)||!std::isfinite(b)||std::fabs(a)<minA||std::fabs(b)<minB)return;
    if(n_<Needed)++n_;
    sum_+=a*b>0?1.0:-1.0;   // a vote each, not a size: one violent sample cannot decide
}
int SignProbe::sign() const{
    if(n_<Needed||sum_==0)return 0;
    return sum_>0?1:-1;
}
// ---------------------------------------------------------------- the follower
const char* readyName(Ready r){
    switch(r){case Ready::None:return "none";case Ready::LocalDriver:return "local_driver";case Ready::Rearm:return "rearm";
        case Ready::GaveUp:return "gave_up";case Ready::OwnerAbsent:return "owner_absent";case Ready::OwnerOff:return "owner_off";
        case Ready::NotReady:return "not_ready";case Ready::NoTrack:return "no_track";case Ready::Silent:return "silent";
        case Ready::NoInputs:return "no_inputs";case Ready::Spawning:return "spawning";case Ready::Attaching:return "attaching";
        case Ready::Following:return "following";}
    return "?";
}
const char* whyName(Why w){
    switch(w){case Why::None:return "none";case Why::LocalDrives:return "the local porter drives it";case Why::OwnerGone:return "the owner left";
        case Why::OwnerGotOff:return "the owner got off";case Why::Silent:return "no frames";case Why::VehicleGone:return "the vehicle is gone";
        case Why::AttachFailed:return "the attach failed";case Why::Reset:return "reset";}
    return "?";
}
void Follower::reset(){
    track_.clear();stage_=Stage::Idle;failures_=0;rearmAt_=0;bias_={};lastNow_=-1;absentSince_=offSince_=stuckSince_=-1;ownerStillSince_=bothStillSince_=-1;
    stuckErr0_=0;lastTp_=-1e18;havePrevYaw_=false;havePos_=false;errAtRest_=0;restSince_=-1;rested_=false;yawProbe_=SignProbe{};steerProbe_=SignProbe{};
}
void Follower::attached(bool ok,uint64_t now){
    if(stage_!=Stage::Attaching)return;
    if(ok){stage_=Stage::Following;failures_=0;bias_={};absentSince_=offSince_=stuckSince_=-1;ownerStillSince_=bothStillSince_=-1;lastTp_=-1e18;havePrevYaw_=false;havePos_=false;rested_=false;restSince_=-1;return;}
    ++failures_;stage_=Stage::Idle;rearmAt_=now+RearmMs;
}
void Follower::leave(Step& s,Why why,bool handOver,const Observation& o){
    s.detach=true;s.why=why;stage_=Stage::Released;rearmAt_=o.now+RearmMs;bias_={};stuckSince_=-1;rested_=false;
    if(!handOver)return;
    // Hand-over: the owner left. The vehicle stays in this world as a parked one where the owner's last frames put it (the server's
    // vehicle record owns it from now on); one settle to that place when it is off by more than SettleM / SettleDeg.
    s.handOver=true;++counts.handOvers;
    if(auto t=track_.at(o.play)){
        s.to=t->pos;s.toRows=t->rows;
        Vec e{t->pos[0]-o.pos[0],t->pos[1]-o.pos[1],t->pos[2]-o.pos[2]};
        s.errM=norm3(e);s.angDeg=angleBetween(t->rows,o.rows);
#ifndef MUTANT_DRIVEFOLLOW_NO_SETTLE
        s.settle=s.errM>SettleM||s.angDeg>SettleDeg;
#endif
    }
}
Step Follower::step(const Observation& o){
    Step s;const double now=double(o.now);
    auto setReady=[&](Ready r){
#ifndef MUTANT_DRIVEFOLLOW_READY_BLANK
        s.ready=r;
#else
        (void)r;
#endif
    };
    const double dt=lastNow_<0?1.0/30:clampd((now-lastNow_)/1000.0,0.001,0.1);lastNow_=now;
    if(o.ownerPresent)absentSince_=-1;else if(absentSince_<0)absentSince_=now;
    if(o.ownerDriving)offSince_=-1;else if(offSince_<0)offSince_=now;
    const bool active=stage_==Stage::Attaching||stage_==Stage::Following;
    // Never a vehicle the local porter drives: no attach, and one already attached lets go at once.
#ifndef MUTANT_DRIVEFOLLOW_LOCAL_DRIVES
    if(o.local==Seat::Driver){
        setReady(Ready::LocalDriver);
        if(active)leave(s,Why::LocalDrives,false,o);
        else if(o.ownerDriving)++counts.refused;
        return s;
    }
#endif
    if(stage_==Stage::Idle||stage_==Stage::Released){
        if(now<double(rearmAt_)){setReady(Ready::Rearm);return s;}
        if(gaveUp()){setReady(Ready::GaveUp);return s;}
        if(!o.ownerPresent){setReady(Ready::OwnerAbsent);return s;}
        if(!o.ownerDriving){setReady(Ready::OwnerOff);return s;}
        if(!o.vehicleLive&&!o.canSpawn){setReady(Ready::NotReady);return s;}
        const auto target=track_.at(o.play);
        if(!target){setReady(Ready::NoTrack);return s;}
        if(track_.silentMs(o.play)>StallEndMs){setReady(Ready::Silent);return s;}
#ifndef MUTANT_DRIVEFOLLOW_ATTACH_NO_INPUTS
        if(needInputs){const auto rep=track_.inputsAt(o.play);if(!rep.fresh||!rep.inputs.valid){++counts.noInputs;setReady(Ready::NoInputs);return s;}}
#endif
#ifndef MUTANT_DRIVEFOLLOW_WAIT_FOR_COPY
        if(!o.vehicleLive){
            s.spawn=true;
            setReady(Ready::Spawning);
            s.to=target->pos;
            s.toRows=target->rows;
            return s;
        }
#endif
        s.attach=true;setReady(Ready::Attaching);stage_=Stage::Attaching;return s;
    }
    if(stage_==Stage::Attaching){if(!o.vehicleLive){stage_=Stage::Idle;setReady(Ready::NotReady);}else setReady(Ready::Attaching);return s;}
    // Following
    if(!o.vehicleLive){setReady(Ready::NotReady);leave(s,Why::VehicleGone,false,o);return s;}
    setReady(Ready::Following);
    const bool carried=o.local==Seat::Passenger;
    Why why=Why::None;
#ifndef MUTANT_DRIVEFOLLOW_NO_HANDOVER
    if(absentSince_>=0&&now-absentSince_>=GoneMs)why=Why::OwnerGone;
    else if(offSince_>=0&&now-offSince_>=GotOffMs)why=Why::OwnerGotOff;
#ifndef MUTANT_DRIVEFOLLOW_CARRIED_STALL
    else if(track_.silentMs(o.play)>(carried?StallEndCarriedMs:StallEndMs))why=Why::Silent;
#else
    else if(track_.silentMs(o.play)>StallEndMs)why=Why::Silent;
#endif
#endif
    if(why!=Why::None){leave(s,why,true,o);return s;}
    auto t=track_.at(o.play);
    if(!t){leave(s,Why::Silent,true,o);return s;}
    ++counts.ticks;
    const Vec e{t->pos[0]-o.pos[0],t->pos[1]-o.pos[1],t->pos[2]-o.pos[2]};
    const double errM=norm3(e),angDeg=angleBetween(t->rows,o.rows);
    s.errM=errM;s.angDeg=angDeg;counts.errSum+=errM;counts.errMax=std::max(counts.errMax,errM);
    // our speed: the body's, else the change of place
    double ourSpeed=0;
    if(o.bodyRead)ourSpeed=std::hypot(o.vel[0],o.vel[1]);
    else if(havePos_)ourSpeed=std::hypot(o.pos[0]-lastPos_[0],o.pos[1]-lastPos_[1])/dt;
    lastPos_=o.pos;havePos_=true;
    const double ownerSpeed=std::hypot(t->vel[0],t->vel[1]);
    s.bodyRead=o.bodyRead;s.carried=carried;s.ourSpeed=ourSpeed;s.ownerSpeed=ownerSpeed;
    const bool ourStill=ourSpeed<0.2,ownerStill=ownerSpeed<0.2;
    if(ownerStill){if(ownerStillSince_<0)ownerStillSince_=now;}else ownerStillSince_=-1;
    if(ownerStill&&ourStill){if(bothStillSince_<0)bothStillSince_=now;}else{bothStillSince_=-1;rested_=false;restSince_=-1;}
    if(errM>=StuckM){if(stuckSince_<0){stuckSince_=now;stuckErr0_=errM;}}else stuckSince_=-1;
    // the inputs the controller's input object shows
    const auto rep=track_.inputsAt(o.play,carried?InputHoldCarriedMs:InputStaleMs);
    Inputs in=rep.fresh&&rep.inputs.valid?rep.inputs:idleInputs();
    // the two signs, measured on the first turns
    const double rowsRate=havePrevYaw_?wrapPi(yawOf(o.rows)-prevYaw_)/dt:0;
    prevYaw_=yawOf(o.rows);havePrevYaw_=true;
    double vAl=0;{const double fx=o.rows[3],fy=o.rows[4];if(o.bodyRead)vAl=o.vel[0]*fx+o.vel[1]*fy;}
    if(o.bodyRead){
        yawProbe_.add(o.yawRate,rowsRate,0.05,0.05);
        if(std::fabs(vAl)>1.0)steerProbe_.add(o.steerNow,-rowsRate*(vAl>0?1.0:-1.0),0.1,0.05);   // +1: a positive value steers right
    }
    const int ws=yawProbe_.sign(),ss=steerProbe_.sign();
    // a visible jump only for a reason, only where the vehicle fits
    SnapIn si;si.errM=errM;si.angDeg=angDeg;si.carried=carried;
    si.stuckMs=stuckSince_>=0?now-stuckSince_:0;si.stuckErr0=stuckErr0_;
    si.stillMs=bothStillSince_>=0?now-bothStillSince_:0;si.ownerStillMs=ownerStillSince_>=0?now-ownerStillSince_:0;
    si.samDistM=o.samDistM;si.sinceLastMs=now-lastTp_;
    const Snap sn=snapDecision(si);
    s.feed=true;s.inputs=in;
    if(sn!=Snap::None){
        if(o.clear){
            s.teleport=true;s.snap=sn;s.to=t->pos;s.toRows=t->rows;lastTp_=now;++counts.teleports;bias_={};stuckSince_=-1;rested_=false;restSince_=-1;
            return s;
        }
        ++counts.blocked;   // it waits until the place is free; the controller goes on meanwhile
    }
    // the velocity change on the chassis body; none once a standing follower stopped closing its error
    if(bothStillSince_>=0&&now-bothStillSince_>=StoppedMs){
        if(restSince_<0){restSince_=now;errAtRest_=errM;}
        else if(now-restSince_>=500){if(std::fabs(errM-errAtRest_)<0.01)rested_=true;restSince_=now;errAtRest_=errM;}
    }
#ifndef MUTANT_DRIVEFOLLOW_NO_REST
    if(rested_){++counts.rested;return s;}
#endif
    if(!o.bodyRead)return s;
    FollowIn fi;fi.err=e;fi.rows=o.rows;
    for(int i=0;i<3;++i){fi.vNow[i]=float(o.vel[i]);fi.vTarget[i]=float(t->vel[i]);}
    fi.yawErr=wrapPi(yawOf(t->rows)-yawOf(o.rows));
    fi.wNow=ws!=0?ws*o.yawRate:o.yawRate;fi.wTarget=t->yawRate;fi.dt=dt;fi.still=ownerStill&&ourStill;
#ifndef MUTANT_DRIVEFOLLOW_YAW_BEFORE_SIGN
    fi.yaw=ws!=0;
#else
    fi.yaw=true;
#endif
    FollowOut fo;
    Gains g=gains;
    follow(fi,g,bias_,fo);
    s.setVelocity=true;s.v=fo.vSet;s.wz=ws!=0?ws*fo.wSet:fo.wSet;   // unmeasured: the yaw rate is left as it is (dw is 0)
    ++counts.sets;
    // the same yaw command as a steering trim on the replayed axis (the tyres take the chassis back to where the wheels point)
    if(ss!=0){
#ifndef MUTANT_DRIVEFOLLOW_NO_TRIM
        const double trim=ss*steerTrim(fo.yawCmd,vAl,g);
        s.inputs=withSteer(in,trim);
#endif
    }
    return s;
}
// ---------------------------------------------------------------- whom to follow
std::vector<uint64_t> chooseFollowers(const std::vector<Candidate>& cs,const Vec& local,const std::vector<uint64_t>& current,size_t cap){
    struct Row{uint64_t id;double d;};
    auto dist=[&](const Candidate& c){return std::hypot(c.at[0]-local[0],c.at[1]-local[1]);};
    auto eligible=[](const Candidate& c){return c.driving&&(c.kind==1||c.kind==2);};
    std::vector<uint64_t> out;
    for(uint64_t id:current){
        if(out.size()>=cap)break;
        for(auto& c:cs)if(c.id==id&&eligible(c)&&dist(c)<=KeepM){out.push_back(id);break;}
    }
    std::vector<Row> rest;
    for(auto& c:cs){
        if(!eligible(c)||std::find(out.begin(),out.end(),c.id)!=out.end())continue;
        const double d=dist(c);
#ifndef MUTANT_DRIVEFOLLOW_CHOOSE_FAR
        if(d>NearM)continue;
#endif
        rest.push_back({c.id,d});
    }
    std::sort(rest.begin(),rest.end(),[](const Row& a,const Row& b){return a.d!=b.d?a.d<b.d:a.id<b.id;});
    for(auto& r:rest){
#ifndef MUTANT_DRIVEFOLLOW_CHOOSE_NO_CAP
        if(out.size()>=cap)break;
#endif
        out.push_back(r.id);
    }
    return out;
}
}
