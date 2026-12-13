#include "core.h"
#include "../common/hash.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace ds {
namespace {
constexpr double Pi=3.14159265358979323846;
void put(Bytes& b,size_t at,uint64_t v,size_t n) { for(size_t i=0;i<n;++i) b[at+i]=uint8_t(v>>(8*i)); }
uint64_t get(const uint8_t* b,size_t at,size_t n) { uint64_t v=0; for(size_t i=0;i<n;++i) v|=uint64_t(b[at+i])<<(8*i); return v; }
int64_t signedGet(const uint8_t* b,size_t at,size_t n) { uint64_t v=get(b,at,n); return (v & (uint64_t(1)<<(n*8-1))) ? int64_t(v)-int64_t(uint64_t(1)<<(n*8)) : int64_t(v); }
uint32_t checksum(const uint8_t* b,size_t n=WireSize) { return common::fnv1a32Masked(b,n,120,4); }
double distance(const State& a,const State& b) { double d=0; for(int i=0;i<3;++i) d+=std::pow(a.position[i]-b.position[i],2); return std::sqrt(d); }
double speed(const State& a) { double v=0; for(double x:a.velocity) v+=x*x; return std::sqrt(v); }
}
bool vehicleValid(const State& s) {
    if(s.vehicle>VehicleKindMax || bool(s.flags&Vehicle)!=(s.vehicle!=0)) return false;
    for(double x:s.vehicleOffset) if(!std::isfinite(x)||std::abs(x)>VehicleOffsetMax||(!s.vehicle&&x!=0)) return false;
    for(double x:s.vehicleAngles) if(!std::isfinite(x)||std::abs(x)>Pi+1e-9||(!s.vehicle&&x!=0)) return false;
    if(!std::isfinite(s.steer)||std::abs(s.steer)>SteerMax||(!s.vehicle&&s.steer!=0)) return false;
    if(s.vehicleVariant>VehicleVariantMax||(!s.vehicle&&(s.vehicleVariant||s.vehicleLook))) return false;
    return true;
}
namespace {
bool valid(const State& s) {
    for(double x:s.position) if(!std::isfinite(x)||std::abs(x)>100000) return false;
    for(double x:s.velocity) if(!std::isfinite(x)||std::abs(x)>100) return false;
    return std::isfinite(s.yaw)&&std::abs(s.yaw)<=Pi+1e-9 && std::isfinite(s.phase)&&s.phase>=0&&s.phase<=1 && s.action<=31 && !(s.flags&~FlagMask) && speed(s)<=100.02;
}
Error parseAnimationPayload(const uint8_t* b,size_t from,size_t n,Animation& a,const Protection& p) {
size_t at=from;
    if(at+1>n) return Error::Length;
    size_t bools=b[at++]; if(bools>AnimationBoolBytes||at+2*bools+1>n) return Error::Length;
    std::copy(b+at,b+at+bools,a.held.begin()); at+=bools;
    std::copy(b+at,b+at+bools,a.rose.begin()); at+=bools;
    size_t floats=b[at++]; if(floats>AnimationFloats||at+5*floats+1>n) return Error::Length;
    int last=-1;
    for(size_t i=0;i<floats;++i,at+=5) {
        unsigned k=b[at]; uint32_t bits=uint32_t(get(b,at+1,4)); float v; std::memcpy(&v,&bits,4);
        if(p.animationRange && (int(k)<=last||k>=AnimationFloats||!std::isfinite(v)||std::abs(v)>AnimationFloatMax||v==0)) return Error::Range;
        last=int(k); if(k<AnimationFloats) a.floats[k]=v;
    }
    size_t hands=b[at++]; if(hands>AnimationHands||at+AnimationHandBytes*hands+1>n) return Error::Length;
    for(size_t i=0;i<hands;++i,at+=AnimationHandBytes) {
        HeldCase h; h.item=uint32_t(get(b,at,4)); h.tag=b[at+4];
        for(int k=0;k<3;++k) h.position[k]=int16_t(uint16_t(get(b,at+5+2*k,2)));
        h.rotation=get(b,at+11,6);
        if(p.animationRange && !h.item) return Error::Range;
        for(auto c:h.position) if(p.animationRange && std::abs(int(c))>AnimationHandMaxMm) return Error::Range;
        a.hands[i]=h;
    }
    a.handCount=uint8_t(hands);
    size_t joints=b[at++]; if(joints>AnimationJoints||(joints&&at+2>n)) return Error::Length;
    if(joints) { a.skeleton=uint16_t(get(b,at,2)); at+=2; }
    if(at+AnimationJointBytes*joints+1>n) return Error::Length;
    int lastJoint=-1;
    for(size_t i=0;i<joints;++i,at+=AnimationJointBytes) {
        VehicleJoint j; j.index=uint16_t(get(b,at,2));
        for(int k=0;k<4;++k) j.rotation[k]=int16_t(uint16_t(get(b,at+2+2*k,2)));
        for(int k=0;k<3;++k) j.position[k]=int16_t(uint16_t(get(b,at+10+2*k,2)));
        if(p.animationRange && (int(j.index)<=lastJoint||j.index>=a.skeleton)) return Error::Range;
        lastJoint=int(j.index); a.joints[i]=j;
    }
    a.jointCount=uint8_t(joints);
    size_t carts=b[at++]; if(carts>AnimationCarts||at+AnimationCartBytes*carts>n) return Error::Length;
    for(size_t i=0;i<carts;++i,at+=AnimationCartBytes) {
        CartPose c; for(int k=0;k<3;++k) c.offset[k]=int32_t(uint32_t(get(b,at+4*k,4)));
        c.rotation=get(b,at+12,6); c.flags=b[at+18];
        for(auto v:c.offset) if(p.animationRange && (v>AnimationCartMaxMm||v<-AnimationCartMaxMm)) return Error::Range;
        a.carts[i]=c;
    }
    a.cartCount=uint8_t(carts);
    a.pose.clear();
    if(at<n) {   // the final skeleton pose: [u16 n][n bytes], the payload's last part
        if(at+2>n) return Error::Length;
        size_t bytes=size_t(get(b,at,2)); at+=2;
        if(p.animationPose && (!bytes||bytes>AnimationPoseMax||at+bytes!=n)) return Error::Length;
        if(at+bytes>n) return Error::Length;   // never read past the datagram
        a.pose.assign(b+at,b+at+bytes);
    }
    return Error::None;
}
Error parseEnemiesPayload(const uint8_t* b,size_t from,size_t n,EnemyPoses& e,const Protection& p) {
    if(from+1>n) return Error::Length;
    size_t count=b[from]; if(count>EnemyPosesMax||from+1+EnemyPoseBytes*count!=n) return Error::Length;
    size_t at=from+1; uint64_t last=0;
    for(size_t i=0;i<count;++i,at+=EnemyPoseBytes) {
        EnemyPose q; q.key=get(b,at,7);
        for(int k=0;k<3;++k) q.position[k]=signedGet(b,at+7+4*k,4)/100.;
        q.heading=signedGet(b,at+19,2)*Pi/32767.; q.flags=b[at+21];
        if(p.enemiesRange) {
            if(!q.key||q.key>EnemyKeyMax||(i&&q.key<=last)||(q.flags&~EnemyFlagMask)||signedGet(b,at+19,2)==-32768) return Error::Range;
            for(double v:q.position) if(std::abs(v)>EnemyPositionMax) return Error::Range;
        }
        last=q.key; e.poses[i]=q;
    }
    e.count=uint8_t(count);
    return Error::None;
}
Error parse(const uint8_t* b,size_t n,Packet& out,const Protection& p) {
    // ANIMATION is the one kind longer than the header (its payload follows it).
    bool long_=b && n>WireSize && n<=AnimationWireMax && (b[6]==uint8_t(Kind::Animation)||b[6]==uint8_t(Kind::Enemies));
    if(!b || (p.length && n!=WireSize && !long_)) return Error::Length;
    if(p.magic && get(b,0,4)!=0x31505344) return Error::Magic;
    if(p.version && get(b,4,2)!=1) return Error::Version;
    if(p.length && get(b,8,2)!=n) return Error::Length;
    if(p.checksum && get(b,120,4)!=checksum(b,long_?n:WireSize)) return Error::Checksum;
    if(p.reserved && (get(b,10,2)||b[95]||get(b,124,4))) return Error::Reserved;
    if(p.kind && (b[6]<1||b[6]>11)) return Error::Kind;
    if(p.role && (b[7]<1||b[7]>2)) return Error::Role;
    Packet q; q.kind=Kind(b[6]); q.role=Role(b[7]); q.game=uint32_t(get(b,12,4));
    std::copy(b+16,b+32,q.mod.begin());
    if(p.build && (q.game!=GameBuild||q.mod!=ModBuild)) return Error::Build;
    q.session=get(b,32,8); q.nonce=get(b,40,8); q.echo=get(b,48,8);
    if(!q.session||!q.nonce) return Error::Nonce;
    q.sequence=uint32_t(get(b,56,4)); q.state.flags=uint16_t(get(b,60,2)); q.state.action=b[62]; q.state.phase=b[63]/255.;
    q.stamp=get(b,64,8);
    // Limit clocks to 53 bits so integer milliseconds convert exactly to double.
    if(q.kind==Kind::Hello||q.kind==Kind::Ack) {
        q.progress={uint32_t(get(b,96,4)),uint32_t(get(b,100,4))};
        q.progressPolicy=ProgressPolicy(b[104]);
        if(p.range&&b[104]>1)return Error::Range;
        if(p.reserved&&(get(b,105,7)||get(b,112,8)))return Error::Reserved;
    } else if(q.kind==Kind::Presence) {
        if(p.reserved&&get(b,114,6))return Error::Reserved;
        q.state.vehicle=b[96];
        for(int i=0;i<3;++i) { q.state.vehicleOffset[i]=signedGet(b,98+2*i,2)/100.; q.state.vehicleAngles[i]=signedGet(b,104+2*i,2)*Pi/32767.; }
        q.state.steer=signedGet(b,110,2)/100.;
        q.state.vehicleVariant=b[97]; q.state.vehicleLook=uint16_t(get(b,112,2));
    } else if(q.kind==Kind::Animation) {
        if(p.reserved && (get(b,96,8)||get(b,104,8)||get(b,112,8))) return Error::Reserved;
        { Error e=parseAnimationPayload(b,WireSize,n,q.animation,p); if(e!=Error::None) return e; }
    } else if(q.kind==Kind::Enemies) {
        if(n==WireSize) return Error::Length;
        if(p.reserved && (get(b,96,8)||get(b,104,8)||get(b,112,8))) return Error::Reserved;
        { Error e=parseEnemiesPayload(b,WireSize,n,q.enemies,p); if(e!=Error::None) return e; }
    } else { q.t0=get(b,96,8); q.t1=get(b,104,8); q.t2=get(b,112,8); }
    if(p.time && (q.stamp>(1ull<<53)||q.t0>(1ull<<53)||q.t1>(1ull<<53)||q.t2>(1ull<<53))) return Error::Time;
    for(int i=0;i<3;++i) { q.state.position[i]=signedGet(b,72+4*i,4)/100.; q.state.velocity[i]=signedGet(b,84+2*i,2)/100.; }
    q.state.yaw=signedGet(b,90,2)*Pi/32767.; q.state.health=b[92]; q.state.stamina=b[93]; q.byeReason=b[94];
    if(p.range && (!valid(q.state)||q.byeReason>3)) return Error::Range;
    if(p.vehicle && q.kind==Kind::Presence && !vehicleValid(q.state)) return Error::Range;
    if(q.kind==Kind::Environment) {
        if(p.environmentRange && q.t0>=EnvironmentDayMs)return Error::Range;
        // t1: bit 32 = a rain sample follows in bits 0..15 (int16 thousandths); nothing else may be set.
        if(p.reserved && (q.t1&~((uint64_t(1)<<32)|0xffffu)))return Error::Reserved;
        if(p.reserved && q.t1 && !(q.t1>>32))return Error::Reserved;
        if(p.environmentRange && (q.t1>>32) && std::abs(int16_t(uint16_t(q.t1&0xffffu))/1000.f)>EnvironmentRainMax)return Error::Range;
        if(p.reserved && (q.t2||q.state.flags||q.state.action||b[63]||q.byeReason||
            q.state.position!=State{}.position||q.state.velocity!=State{}.velocity||q.state.yaw||
            q.state.health!=255||q.state.stamina!=255))return Error::Reserved;
    }
    out=q; return Error::None;
}
// Height between two snapshots: blend gentle slopes and steps, snap real discontinuities (ledges, falls, lifts).
// Live 2026-11-02: the former rule (any change over 5 mm snaps) snapped 25-30 % of samples on outdoor terrain, which a
// puppet would show as constant jumps. Vertical EXTRApolation stays forbidden (see the end of sampling).
constexpr double FloorStepMax=1.0;   // metres in one snapshot interval
constexpr double FloorSpeedMax=8.0;  // vertical metres per second
bool verticalJump(const Snapshot& a,const Snapshot& z) {
    double dy=std::abs(a.state.position[1]-z.state.position[1]);
    if(dy>FloorStepMax) return true;
    if(z.time<=a.time) return dy>0.005;
    return dy/(double(z.time-a.time)/1000.)>FloorSpeedMax;
}
Render sampling(const std::deque<Snapshot>& b,uint64_t now,uint32_t delay,uint32_t extrap,const Protection& p) {
    Render r; r.delayMs=delay; if(b.empty()) return r;
    const auto& latest=b.back();
    uint64_t age=now>=latest.time?now-latest.time:0;
    // A longer presentation delay (a slow link) moves the staleness limits with it: 500 and 1500 ms at the least delay.
    uint64_t slack=delay>120?delay-120:0;
    r.stale=p.stale && age>500+slack; r.visible=(!p.stale||age<=1500+slack) && !(latest.state.flags&PrivateRoom);
    uint64_t target=now>delay?now-delay:0;
    r.state=b.front().state;
    for(size_t i=1;i<b.size();++i) {
        const auto& a=b[i-1]; const auto& z=b[i];
        bool jump=(z.state.flags&Teleport)||(a.state.flags&PrivateRoom)||(z.state.flags&PrivateRoom)||distance(a.state,z.state)>8 || (p.floor && verticalJump(a,z));
        if(target<z.time) {
            r.snapped=jump;
            if(!jump && target>=a.time && z.time>a.time) {
                double t=double(target-a.time)/double(z.time-a.time);
                r.state=a.state;
                for(int k=0;k<3;++k) { r.state.position[k]+=(z.state.position[k]-a.state.position[k])*t; r.state.velocity[k]+=(z.state.velocity[k]-a.state.velocity[k])*t; }
                double dy=std::remainder(z.state.yaw-a.state.yaw,2*Pi);
                r.state.yaw=std::remainder(a.state.yaw+t*dy,2*Pi);
                if(a.state.action==z.state.action) r.state.phase=std::fmod(a.state.phase+t*std::remainder(z.state.phase-a.state.phase,1.)+1.,1.);
                if(p.vehicleLerp && a.state.vehicle && a.state.vehicle==z.state.vehicle) for(int k=0;k<3;++k) {
                    r.state.vehicleOffset[k]+=(z.state.vehicleOffset[k]-a.state.vehicleOffset[k])*t;
                    r.state.vehicleAngles[k]=std::remainder(a.state.vehicleAngles[k]+t*std::remainder(z.state.vehicleAngles[k]-a.state.vehicleAngles[k],2*Pi),2*Pi);
                }
                if(p.vehicleLerp && a.state.vehicle && a.state.vehicle==z.state.vehicle) r.state.steer=a.state.steer+(z.state.steer-a.state.steer)*t;
            }
            return r;
        }
        r.state=z.state; r.snapped=jump;
    }
    // Do not invent vertical motion: without collision geometry even a 1 cm Y blend can cross a floor.
    r.late=target>latest.time;
    if(target>latest.time && !(latest.state.flags&(Teleport|PrivateRoom))) {
        double dt=double(p.extrapolate?std::min<uint64_t>(target-latest.time,extrap):target-latest.time)/1000.;
        for(int k:{0,2}) r.state.position[k]=std::clamp(r.state.position[k]+r.state.velocity[k]*dt,-100000.,100000.);
    }
    return r;
}
}
const char* reason(Error e) {
    static const char* names[]={"ok","bad length","bad magic","protocol version mismatch","checksum mismatch","reserved bits","unknown kind","role mismatch","game/mod build mismatch","wrong session","nonce mismatch","out of range","duplicate/reordered sequence","invalid timestamp","impossible motion","teleport rate limit","not connected","story progress mismatch"};
    return names[static_cast<unsigned>(e)];
}
namespace {
bool sanitiseImpl(State& s,const Protection& p) {
    for(double x:s.position) if(!std::isfinite(x)) return !p.finite;
    for(double x:s.velocity) if(!std::isfinite(x)) return !p.finite;
    if(!std::isfinite(s.yaw)||!std::isfinite(s.phase)) return !p.finite;
    if(!p.clamp) return true;
    for(double& x:s.position) x=std::clamp(x,-100000.,100000.);
    for(double& x:s.velocity) x=std::clamp(x,-100.,100.);
    double v=speed(s); if(v>100) for(double& x:s.velocity) x*=100/v;
    s.yaw=std::remainder(s.yaw,2*Pi); s.phase=std::clamp(s.phase,0.,1.); s.flags&=FlagMask; s.action=std::min<uint8_t>(s.action,31);
    bool riding=s.vehicle>0&&s.vehicle<=VehicleKindMax;
    for(double x:s.vehicleOffset) if(!std::isfinite(x)) riding=false;
    for(double x:s.vehicleAngles) if(!std::isfinite(x)) riding=false;
    if(!riding||!std::isfinite(s.steer)) { s.vehicle=0; s.vehicleOffset={}; s.vehicleAngles={}; s.steer=0; s.vehicleVariant=0; s.vehicleLook=0; s.flags&=uint16_t(~Vehicle); return true; }
    if(s.vehicleVariant>VehicleVariantMax) { s.vehicleVariant=0; s.vehicleLook=0; }
    s.steer=std::clamp(s.steer,-SteerMax,SteerMax);
    for(double& x:s.vehicleOffset) x=std::clamp(x,-VehicleOffsetMax,VehicleOffsetMax);
    for(double& x:s.vehicleAngles) x=std::remainder(x,2*Pi);
    s.flags|=Vehicle; return true;
}
}
bool sanitise(State& s) { return sanitiseImpl(s,{}); }
#ifdef DS_TESTING
bool sanitiseForTest(State& s,Protection p) { return sanitiseImpl(s,p); }
#endif
Bytes encode(Packet q) {
    if(!sanitise(q.state)) throw std::invalid_argument("nonfinite state");
    Bytes b{}; put(b,0,0x31505344,4); put(b,4,1,2); b[6]=uint8_t(q.kind); b[7]=uint8_t(q.role); put(b,8,WireSize,2); put(b,12,q.game,4); std::copy(q.mod.begin(),q.mod.end(),b.begin()+16);
    put(b,32,q.session,8); put(b,40,q.nonce,8); put(b,48,q.echo,8); put(b,56,q.sequence,4); put(b,60,q.state.flags,2); b[62]=q.state.action; b[63]=uint8_t(std::lround(q.state.phase*255)); put(b,64,q.stamp,8);
    for(int i=0;i<3;++i) { put(b,72+4*i,uint32_t(int32_t(std::lround(q.state.position[i]*100))),4); put(b,84+2*i,uint16_t(int16_t(std::lround(q.state.velocity[i]*100))),2); }
    put(b,90,uint16_t(int16_t(std::lround(q.state.yaw*32767/Pi))),2); b[92]=q.state.health; b[93]=q.state.stamina; b[94]=q.byeReason;
    if(q.kind==Kind::Hello||q.kind==Kind::Ack) {
        put(b,96,q.progress.episode,4);put(b,100,q.progress.id,4);b[104]=uint8_t(q.progressPolicy);
    } else if(q.kind==Kind::Presence) {
        // Vehicle block: [96] kind, [97] 0, [98..103] offset cm (int16 x3), [104..109] yaw/pitch/roll (int16 x3),
        // [110..111] steer (Turn_Heading, centidegrees, int16), [97] variant, [112..113] paint word, [114..119] 0.
        b[96]=q.state.vehicle;
        for(int i=0;i<3;++i) { put(b,98+2*i,uint16_t(int16_t(std::lround(q.state.vehicleOffset[i]*100))),2); put(b,104+2*i,uint16_t(int16_t(std::lround(q.state.vehicleAngles[i]*32767/Pi))),2); }
        put(b,110,uint16_t(int16_t(std::lround(q.state.steer*100))),2);
        b[97]=q.state.vehicleVariant; put(b,112,q.state.vehicleLook,2);
    } else { put(b,96,q.t0,8); put(b,104,q.t1,8); put(b,112,q.t2,8); }
    put(b,120,checksum(b.data()),4); return b;
}
void appendAnimationPayload(std::vector<uint8_t>& b,const Animation& a) {
    size_t bools=0;
    for(size_t i=0;i<AnimationBoolBytes;++i) if(a.held[i]||a.rose[i]) bools=i+1;
    b.push_back(uint8_t(bools));
    b.insert(b.end(),a.held.begin(),a.held.begin()+bools); b.insert(b.end(),a.rose.begin(),a.rose.begin()+bools);
    size_t count=b.size(); b.push_back(0); uint8_t floats=0;
    for(size_t k=0;k<AnimationFloats;++k) {
        float v=a.floats[k]; if(v==0) continue;
        if(!std::isfinite(v)||std::abs(v)>AnimationFloatMax) throw std::invalid_argument("animation control out of range");
        uint32_t bits; std::memcpy(&bits,&v,4); b.push_back(uint8_t(k)); for(int i=0;i<4;++i) b.push_back(uint8_t(bits>>(8*i))); ++floats;
    }
    b[count]=floats;
    if(a.handCount>AnimationHands) throw std::invalid_argument("animation hand count");
    b.push_back(a.handCount);
    for(size_t i=0;i<a.handCount;++i) {
        const auto& h=a.hands[i];
        if(!h.item||h.rotation>>48) throw std::invalid_argument("animation hand case");
        for(auto c:h.position) if(std::abs(int(c))>AnimationHandMaxMm) throw std::invalid_argument("animation hand position");
        for(int k=0;k<4;++k) b.push_back(uint8_t(h.item>>(8*k)));
        b.push_back(h.tag);
        for(auto c:h.position) { b.push_back(uint8_t(uint16_t(c))); b.push_back(uint8_t(uint16_t(c)>>8)); }
        for(int k=0;k<6;++k) b.push_back(uint8_t(h.rotation>>(8*k)));
    }
    if(a.jointCount>AnimationJoints) throw std::invalid_argument("animation joint count");
    b.push_back(a.jointCount);
    if(a.jointCount) { b.push_back(uint8_t(a.skeleton)); b.push_back(uint8_t(a.skeleton>>8)); }
    for(size_t i=0;i<a.jointCount;++i) {
        const auto& j=a.joints[i];
        if(j.index>=a.skeleton||(i&&j.index<=a.joints[i-1].index)) throw std::invalid_argument("animation joint index");
        b.push_back(uint8_t(j.index)); b.push_back(uint8_t(j.index>>8));
        for(auto c:j.rotation) { b.push_back(uint8_t(uint16_t(c))); b.push_back(uint8_t(uint16_t(c)>>8)); }
        for(auto c:j.position) { b.push_back(uint8_t(uint16_t(c))); b.push_back(uint8_t(uint16_t(c)>>8)); }
    }
    if(a.cartCount>AnimationCarts) throw std::invalid_argument("animation cart count");
    b.push_back(a.cartCount);
    for(size_t i=0;i<a.cartCount;++i) {
        const auto& c=a.carts[i];
        if(c.rotation>>48) throw std::invalid_argument("animation cart rotation");
        for(auto v:c.offset) { if(v>AnimationCartMaxMm||v<-AnimationCartMaxMm) throw std::invalid_argument("animation cart offset");
            for(int k=0;k<4;++k) b.push_back(uint8_t(uint32_t(v)>>(8*k))); }
        for(int k=0;k<6;++k) b.push_back(uint8_t(c.rotation>>(8*k)));
        b.push_back(c.flags);
    }
    if(!a.pose.empty()) {
        if(a.pose.size()>AnimationPoseMax) throw std::invalid_argument("animation pose too long");
        b.push_back(uint8_t(a.pose.size())); b.push_back(uint8_t(a.pose.size()>>8));
        b.insert(b.end(),a.pose.begin(),a.pose.end());
    }
}
std::vector<uint8_t> encodeAnimationPayload(const Animation& a) { std::vector<uint8_t> b; appendAnimationPayload(b,a); return b; }
bool decodeAnimationPayload(const uint8_t* b,size_t n,Animation& a) { Animation x; if(!b||parseAnimationPayload(b,0,n,x,{})!=Error::None) return false; a=x; return true; }
std::vector<uint8_t> encodeAnimation(const Packet& q) {
    Packet h=q; h.kind=Kind::Animation; h.t0=h.t1=h.t2=0;
    auto head=encode(h); std::vector<uint8_t> b(head.begin(),head.end());
    appendAnimationPayload(b,q.animation);
    if(b.size()>AnimationWireMax) throw std::invalid_argument("animation sample too long");
    b[8]=uint8_t(b.size()); b[9]=uint8_t(b.size()>>8);
    uint32_t c=checksum(b.data(),b.size()); for(int i=0;i<4;++i) b[120+i]=uint8_t(c>>(8*i));
    return b;
}
namespace {
bool enemiesValid(const EnemyPoses& e) {
    if(e.count>EnemyPosesMax) return false;
    for(size_t i=0;i<e.count;++i) { auto& q=e.poses[i];
        if(!q.key||q.key>EnemyKeyMax||(i&&q.key<=e.poses[i-1].key)||(q.flags&~EnemyFlagMask)) return false;
        if(!std::isfinite(q.heading)||std::abs(q.heading)>Pi+1e-9) return false;
        for(double v:q.position) if(!std::isfinite(v)||std::abs(v)>EnemyPositionMax) return false; }
    return true;
}
}
std::vector<uint8_t> encodeEnemies(const Packet& q) {
    if(!enemiesValid(q.enemies)) throw std::invalid_argument("enemy sample out of range");
    Packet h=q; h.kind=Kind::Enemies; h.t0=h.t1=h.t2=0; h.state={};
    auto head=encode(h); std::vector<uint8_t> b(head.begin(),head.end());
    b.push_back(q.enemies.count);
    auto append=[&](uint64_t v,size_t n){ for(size_t i=0;i<n;++i) b.push_back(uint8_t(v>>(8*i))); };
    for(size_t i=0;i<q.enemies.count;++i) { auto& e=q.enemies.poses[i];
        append(e.key,7); for(double v:e.position) append(uint32_t(int32_t(std::lround(v*100))),4);
        append(uint16_t(int16_t(std::lround(e.heading*32767/Pi))),2); b.push_back(e.flags); }
    b[8]=uint8_t(b.size()); b[9]=uint8_t(b.size()>>8);
    uint32_t c=checksum(b.data(),b.size()); for(int i=0;i<4;++i) b[120+i]=uint8_t(c>>(8*i));
    return b;
}
Error decode(const uint8_t* b,size_t n,Packet& q) { return parse(b,n,q,{}); }
#ifdef DS_TESTING
Error decodeForTest(const uint8_t* b,size_t n,Packet& q,Protection p) { return parse(b,n,q,p); }
#endif
Render sample(const std::deque<Snapshot>& b,uint64_t now,uint32_t delay,uint32_t extrap) { return sampling(b,now,delay,extrap,{}); }
#ifdef DS_TESTING
Render sampleForTest(const std::deque<Snapshot>& b,uint64_t now,uint32_t delay,uint32_t extrap,Protection p) { return sampling(b,now,delay,extrap,p); }
#endif
ProgressStatus compareProgress(Progress a,Progress b) {
    if((a.episode!=UnknownProgress&&b.episode!=UnknownProgress&&a.episode!=b.episode)||
       (a.id!=UnknownProgress&&b.id!=UnknownProgress&&a.id!=b.id))return ProgressStatus::Mismatch;
    if(a.episode==UnknownProgress||b.episode==UnknownProgress||a.id==UnknownProgress||b.id==UnknownProgress)return ProgressStatus::Unknown;
    return ProgressStatus::Equal;
}
const char* progressReason(ProgressStatus s) {
    return s==ProgressStatus::Mismatch?"mismatch":s==ProgressStatus::Equal?"equal":"unknown";
}
}
