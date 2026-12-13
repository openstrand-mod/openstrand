#include "skeleton.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace mod::skeleton {
namespace {
constexpr float HipsStep=0.0005f;
bool unitQ(const Quat& q){
    double n=0;
    for(float c:q){if(!std::isfinite(c))return false;n+=double(c)*c;}
    return std::fabs(n-1)<=0.02;
}
bool hipsOk(const Vec3f& h){for(float c:h)if(!std::isfinite(c)||std::fabs(c)>HipsMax)return false;return true;}
void put(std::vector<uint8_t>& o,uint64_t v,int n){for(int i=0;i<n;++i)o.push_back(uint8_t(v>>(8*i)));}
uint64_t get(const uint8_t* p,int n){uint64_t v=0;for(int i=0;i<n;++i)v|=uint64_t(p[i])<<(8*i);return v;}
int16_t quantHips(float h){long v=std::lround(double(h)/HipsStep);return int16_t(std::max(-32767L,std::min(32767L,v)));}
Quat normalised(const Quat& q){
    double n=std::sqrt(double(q[0])*q[0]+double(q[1])*q[1]+double(q[2])*q[2]+double(q[3])*q[3]);
    if(!(n>1e-9))return {0,0,0,1};
    return {float(q[0]/n),float(q[1]/n),float(q[2]/n),float(q[3]/n)};
}
}
unsigned Pose::count() const {unsigned n=0;for(bool b:set)n+=b;return n;}
size_t bytes(unsigned joints,unsigned set){return Head+(joints+7)/8+4*size_t(set);}
std::vector<uint8_t> encode(const Pose& p){
    if(p.joints<1||p.joints>JointsMax||p.set.size()!=p.joints||p.q.size()!=p.joints||p.hipsJoint>=p.joints)
        throw std::invalid_argument("skeleton: shape");
    if(!hipsOk(p.hips))throw std::invalid_argument("skeleton: hips");
    std::vector<uint8_t> o;o.reserve(bytes(p.joints,p.count()));
    o.push_back(Version);put(o,p.layout,4);put(o,p.joints,2);put(o,p.hipsJoint,2);
    for(float c:p.hips)put(o,uint16_t(quantHips(c)),2);
    std::vector<uint8_t> bits((p.joints+7)/8,0);
    for(size_t j=0;j<p.joints;++j)if(p.set[j])bits[j/8]=uint8_t(bits[j/8]|(1u<<(j%8)));
    o.insert(o.end(),bits.begin(),bits.end());
    for(size_t j=0;j<p.joints;++j)if(p.set[j]){
        if(!unitQ(p.q[j]))throw std::invalid_argument("skeleton: rotation");
        put(o,enemypose::pack(p.q[j]),4);}
    return o;
}
std::optional<Pose> decode(const uint8_t* b,size_t n){
    if(!b||n<Head||b[0]!=Version)return std::nullopt;
    Pose p;p.layout=uint32_t(get(b+1,4));p.joints=uint16_t(get(b+5,2));p.hipsJoint=uint16_t(get(b+7,2));
#ifndef MUTANT_SKELETON_DECODE_SHAPE
    if(p.joints<1||p.joints>JointsMax||p.hipsJoint>=p.joints)return std::nullopt;
#else
    if(p.joints<1||p.joints>JointsMax)return std::nullopt;
#endif
    for(int i=0;i<3;++i)p.hips[size_t(i)]=float(int16_t(uint16_t(get(b+9+2*i,2))))*HipsStep;
#ifndef MUTANT_SKELETON_DECODE_HIPS
    if(!hipsOk(p.hips))return std::nullopt;   // what the wire reaches past HipsMax
#endif
    const size_t mask=(p.joints+7u)/8u;if(n<Head+mask)return std::nullopt;
    const uint8_t* bits=b+Head;
#ifndef MUTANT_SKELETON_DECODE_PAD
    if(p.joints%8&&(bits[mask-1]>>(p.joints%8)))return std::nullopt;   // a bit past the joints
#endif
    p.set.assign(p.joints,false);p.q.assign(p.joints,Quat{0,0,0,1});
    unsigned set=0;for(size_t j=0;j<p.joints;++j)if(bits[j/8]>>(j%8)&1){p.set[j]=true;++set;}
#ifndef MUTANT_SKELETON_DECODE_LENGTH
    if(n!=bytes(p.joints,set))return std::nullopt;
#else
    if(n<bytes(p.joints,set))return std::nullopt;
#endif
    const uint8_t* at=bits+mask;
    for(size_t j=0;j<p.joints;++j)if(p.set[j]){p.q[j]=enemypose::unpack(uint32_t(get(at,4)));at+=4;}
    return p;
}
std::optional<Pose> fromRecords(const float* rec,uint16_t joints,uint32_t layout,uint16_t hipsJoint,const std::vector<uint8_t>& importance,size_t budget){
    if(!rec||joints<1||joints>JointsMax||hipsJoint>=joints)return std::nullopt;
    auto level=[&](size_t j)->uint8_t{return j<importance.size()?importance[j]:uint8_t(Always);};
    Pose p;p.layout=layout;p.joints=joints;p.hipsJoint=hipsJoint;p.set.assign(joints,false);p.q.assign(joints,Quat{0,0,0,1});
    for(int i=0;i<3;++i)p.hips[size_t(i)]=rec[12*size_t(hipsJoint)+4+size_t(i)];
    if(!hipsOk(p.hips))return std::nullopt;
    unsigned set=0;
    for(size_t j=0;j<joints;++j){if(level(j)!=Always)continue;
        Quat q{rec[12*j],rec[12*j+1],rec[12*j+2],rec[12*j+3]};if(!unitQ(q))return std::nullopt;
        p.q[j]=q;p.set[j]=true;++set;}
#ifndef MUTANT_SKELETON_BUDGET
    if(bytes(joints,set)>budget)return std::nullopt;
#endif
    for(size_t j=0;j<joints;++j){if(level(j)!=Room)continue;
#ifndef MUTANT_SKELETON_BUDGET
        if(bytes(joints,set+1)>budget)break;
#endif
        Quat q{rec[12*j],rec[12*j+1],rec[12*j+2],rec[12*j+3]};if(!unitQ(q))return std::nullopt;
        p.q[j]=q;p.set[j]=true;++set;}
    return p;
}
Pose blend(const Pose& a,const Pose* b,float f){
    if(!b||b->layout!=a.layout||b->joints!=a.joints||b->hipsJoint!=a.hipsJoint||!(f>=0&&f<=1))return a;
    Pose r=a;
    for(size_t j=0;j<a.joints;++j){
        if(!b->set[j])continue;
        if(!a.set[j]){r.set[j]=true;r.q[j]=b->q[j];continue;}
        Quat x=a.q[j],y=b->q[j];double d=0;for(int i=0;i<4;++i)d+=double(x[i])*y[i];
#ifndef MUTANT_SKELETON_BLEND_LONG
        if(d<0)for(auto& c:y)c=-c;
#endif
        Quat m;for(int i=0;i<4;++i)m[i]=float(double(x[i])*(1-f)+double(y[i])*f);
        r.q[j]=normalised(m);}
    for(int i=0;i<3;++i)r.hips[size_t(i)]=float(double(a.hips[size_t(i)])*(1-f)+double(b->hips[size_t(i)])*f);
    return r;
}
float Fade::step(bool have,uint64_t now){
    const uint64_t dt=at_&&now>at_?now-at_:0;at_=now;
    if(have)lastHave_=now;
#ifndef MUTANT_SKELETON_NO_HOLD
    const bool on=have||(lastHave_&&now-lastHave_<=HoldMs);
#else
    const bool on=have;
#endif
#ifndef MUTANT_SKELETON_NO_FADE
    if(on)w_=std::min(1.f,w_+float(dt)/float(FadeInMs));
    else w_=std::max(0.f,w_-float(dt)/float(FadeOutMs));
#else
    w_=on?1.f:0.f;
#endif
    return w_;
}
bool toSnapshot(const Pose& p,uint64_t entity,float weight,enemypose::Snapshot& s){
    if(!entity||p.joints<1||p.joints>enemypose::JointsMax||p.hipsJoint>=p.joints||p.hipsJoint>255||!(weight>=0&&weight<=1)||!hipsOk(p.hips))return false;
    s.entity=entity;s.joints=p.joints;s.hipsJoint=uint8_t(p.hipsJoint);s.weight=weight;s.hips=p.hips;s.mask={};
#ifndef MUTANT_SKELETON_SNAPSHOT_ROOT
    for(size_t j=1;j<p.joints;++j)if(p.set[j])s.set(unsigned(j),p.q[j]);
#else
    for(size_t j=0;j<p.joints;++j)if(p.set[j])s.set(unsigned(j),p.q[j]);
#endif
    return true;
}
}
