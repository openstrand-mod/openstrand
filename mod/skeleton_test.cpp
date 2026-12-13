// A player's final skeleton pose in their animation sample (skeleton.h): the wire is strict (and fuzzed); the pose is read
// from the porter's joint records within a byte budget (every joint that matters, fingers while they fit, mount points
// never); two samples blend the short way round; the body fades in, holds a lost sample and fades back to its own
// animation; the root is never written. End to end through the core's animation payload and the board's apply helper, a
// 77-joint pose lands on another body within half a degree of the sender's.
#include "skeleton.h"
#include "../core/core.h"
#include <cmath>
#include <random>
#include "../common/test_support.h"
using namespace mod::skeleton;
namespace {
constexpr double Pi=3.14159265358979323846;
Quat axisAngle(double ax,double ay,double az,double deg){
    double n=std::sqrt(ax*ax+ay*ay+az*az);if(n==0){ax=1;n=1;}
    double h=deg*Pi/360,s=std::sin(h)/n;
    return {float(ax*s),float(ay*s),float(az*s),float(std::cos(h))};
}
std::vector<float> records(uint16_t joints,unsigned seed){
    std::mt19937 rng(seed);std::uniform_real_distribution<double> u(-1,1);
    std::vector<float> r(size_t(joints)*12,0.f);
    for(size_t j=0;j<joints;++j){auto q=axisAngle(u(rng),u(rng),u(rng),170*u(rng));
        for(int i=0;i<4;++i)r[12*j+size_t(i)]=q[size_t(i)];
        r[12*j+4]=float(0.3*u(rng));r[12*j+5]=float(0.3*u(rng));r[12*j+6]=float(0.3*u(rng));r[12*j+7]=1;
        r[12*j+8]=r[12*j+9]=r[12*j+10]=1;r[12*j+11]=0;}
    return r;
}
Pose sample(uint16_t joints=77,unsigned seed=1){
    auto r=records(joints,seed);std::vector<uint8_t> imp(joints,Always);imp[0]=Never;
    return *fromRecords(r.data(),joints,0xabcdef01u,1,imp,4096);
}
template<class F> bool throws(F f){try{f();}catch(const std::invalid_argument&){return true;}return false;}
void wire(){
    const Pose p=sample();
    auto b=encode(p);CHECK(b.size()==bytes(77,76));CHECK(b.size()==Head+10+4*76);
    auto d=decode(b.data(),b.size());CHECK(d.has_value());
    if(d){CHECK(d->layout==p.layout&&d->joints==77&&d->hipsJoint==1&&d->set==p.set);
        double worst=0;for(size_t j=0;j<77;++j)if(p.set[j])worst=std::max(worst,mod::enemypose::angleDeg(p.q[j],d->q[j]));
        CHECK(worst<=mod::enemypose::QuatErrorDeg);
        for(int i=0;i<3;++i)CHECK(std::fabs(d->hips[size_t(i)]-p.hips[size_t(i)])<=0.00026f);}
    // Malformed: each refused.
    {auto x=b;x[0]=2;CHECK(!decode(x.data(),x.size()));}                       // another version
    {auto x=b;x.pop_back();CHECK(!decode(x.data(),x.size()));}                 // short
    {auto x=b;x.push_back(0);CHECK(!decode(x.data(),x.size()));}               // longer than its joints say
    {auto x=b;x[7]=77;x[8]=0;CHECK(!decode(x.data(),x.size()));}               // hipsJoint not below joints
    {auto x=b;x[5]=0;x[6]=0;CHECK(!decode(x.data(),x.size()));}                // no joints
    {auto x=b;x[5]=uint8_t((JointsMax+1)&0xff);x[6]=uint8_t((JointsMax+1)>>8);CHECK(!decode(x.data(),x.size()));}
    {auto x=b;x[Head+9]=uint8_t(x[Head+9]|0x80);CHECK(!decode(x.data(),x.size()));}   // a bit past joint 76
    {auto x=b;x[9]=0xff;x[10]=0x7f;CHECK(!decode(x.data(),x.size()));}       // hips x 16.38 m: past HipsMax
    CHECK(!decode(b.data(),Head-1));CHECK(!decode(nullptr,0));
    // What the encoder refuses.
    {Pose x=p;x.hipsJoint=77;CHECK(throws([&]{encode(x);}));}
    {Pose x=p;x.hips[1]=HipsMax+1;CHECK(throws([&]{encode(x);}));}
    {Pose x=p;x.q[5]={0.f,0.f,0.f,2.f};CHECK(throws([&]{encode(x);}));}
    {Pose x=p;x.q[5]={NAN,0.f,0.f,1.f};CHECK(throws([&]{encode(x);}));}
    {Pose x=p;x.set.pop_back();CHECK(throws([&]{encode(x);}));}
    {Pose x=p;x.q[0]={0.f,0.f,0.f,2.f};CHECK(!throws([&]{encode(x);}));}     // an unsent joint's value is not read
    // Fuzz: random bytes never crash and whatever decodes encodes back to the same bytes.
    std::mt19937 rng(7);unsigned decoded=0;
    for(int k=0;k<20000;++k){auto x=b;int flips=1+int(rng()%4);for(int f=0;f<flips;++f)x[rng()%x.size()]^=uint8_t(1u<<(rng()%8));
        if(rng()%3==0)x.resize(rng()%(x.size()+4));
        if(auto y=decode(x.data(),x.size())){++decoded;bool ok=true;for(size_t j=0;j<y->joints;++j)if(y->set[j]){double n=0;for(float c:y->q[j])n+=double(c)*c;ok=ok&&std::fabs(n-1)<1e-3;}
            CHECK(ok);auto again=decode(encode(*y).data(),bytes(y->joints,y->count()));CHECK(again&&again->set==y->set&&again->layout==y->layout&&again->hips==y->hips);
            if(again)for(size_t j=0;j<y->joints;++j)if(y->set[j])CHECK(mod::enemypose::angleDeg(again->q[j],y->q[j])<=mod::enemypose::QuatErrorDeg);}}
    CHECK(decoded>0);
}
void budget(){
    auto r=records(77,3);std::vector<uint8_t> imp(77,Always);imp[0]=Never;imp[10]=Never;
    for(size_t j=50;j<77;++j)imp[j]=Room;   // fingers
    const unsigned always=77-2-27;
    {auto p=fromRecords(r.data(),77,1,1,imp,4096);CHECK(p&&p->count()==always+27&&!p->set[0]&&!p->set[10]);}
    {auto p=fromRecords(r.data(),77,1,1,imp,bytes(77,always+5));CHECK(p&&p->count()==always+5&&p->set[50]&&p->set[54]&&!p->set[55]);
     if(p)CHECK(encode(*p).size()<=bytes(77,always+5));}
    {auto p=fromRecords(r.data(),77,1,1,imp,bytes(77,always));CHECK(p&&p->count()==always);}
    CHECK(!fromRecords(r.data(),77,1,1,imp,bytes(77,always)-1));                     // the joints that matter do not fit
    {auto x=r;x[12*20+3]=5;CHECK(!fromRecords(x.data(),77,1,1,imp,4096));}            // not a unit rotation
    {auto x=r;x[12*1+5]=HipsMax*2;CHECK(!fromRecords(x.data(),77,1,1,imp,4096));}     // hips far out
    {auto x=r;x[12*10+3]=5;CHECK(fromRecords(x.data(),77,1,1,imp,4096).has_value());} // a mount point is not read
    CHECK(!fromRecords(r.data(),77,1,77,imp,4096));CHECK(!fromRecords(nullptr,77,1,1,imp,4096));CHECK(!fromRecords(r.data(),0,1,0,imp,4096));
}
void blending(){
    Pose a=sample(8,5),b=a;
    a.q[3]=axisAngle(0,1,0,10);b.q[3]=axisAngle(0,1,0,50);
    b.q[4]=a.q[4];for(auto& c:b.q[4])c=-c;   // the same rotation, the other sign: the blend stays put
    a.hips={0,0,0};b.hips={0.2f,-0.4f,0};
    a.set[6]=false;b.set[7]=false;
    auto m=blend(a,&b,0.5f);
    CHECK(mod::enemypose::angleDeg(m.q[3],axisAngle(0,1,0,30))<0.5);
    CHECK(mod::enemypose::angleDeg(m.q[4],a.q[4])<0.01);
    CHECK(std::fabs(m.hips[0]-0.1f)<1e-6&&std::fabs(m.hips[1]+0.2f)<1e-6);
    CHECK(m.set[6]&&m.q[6]==b.q[6]&&m.set[7]&&m.q[7]==a.q[7]);
    CHECK(blend(a,&b,0.f).q[3]==a.q[3]);
    CHECK(mod::enemypose::angleDeg(blend(a,&b,1.f).q[3],b.q[3])<0.01);
    {Pose c=b;c.layout^=1;CHECK(blend(a,&c,0.5f)==a);}
    CHECK(blend(a,nullptr,0.5f)==a);CHECK(blend(a,&b,NAN)==a);CHECK(blend(a,&b,1.5f)==a);
}
void fading(){
    Fade f;CHECK(f.step(true,1000)==0.f);
    CHECK(std::fabs(f.step(true,1075)-0.5f)<1e-6);CHECK(f.step(true,1150)==1.f);CHECK(f.step(true,1300)==1.f);
    CHECK(f.step(false,1500)==1.f);               // held: the last sample is 200 ms old
    CHECK(f.step(false,1600)==1.f);               // 300 ms
    float w=f.step(false,1725);CHECK(w<1.f&&std::fabs(w-0.5f)<1e-6);   // 125 ms of a 250 ms fade
    CHECK(f.step(false,1900)==0.f);
    CHECK(f.step(true,1950)<=0.34f);              // in again from where it was, never a jump
    f.reset();CHECK(f.weight()==0.f);
}
void snapshot(){
    Pose p=sample(20,9);mod::enemypose::Snapshot s;
    CHECK(toSnapshot(p,0x1234,0.75f,s));CHECK(s.entity==0x1234&&s.joints==20&&s.hipsJoint==1&&s.weight==0.75f);
    CHECK(!s.has(0));for(unsigned j=1;j<20;++j)CHECK(s.has(j)==bool(p.set[j]));
    {Pose x=p;x.set[0]=true;mod::enemypose::Snapshot t;CHECK(toSnapshot(x,1,1,t)&&!t.has(0));}
    CHECK(!toSnapshot(p,0,1,s));CHECK(!toSnapshot(p,1,1.5f,s));CHECK(!toSnapshot(p,1,NAN,s));
}
// The sender's records -> pose bytes in the core's animation payload -> the receiver's body records.
void endToEnd(){
    const uint16_t J=77;auto mine=records(J,11);std::vector<uint8_t> imp(J,Always);imp[0]=Never;
    ds::Animation a;a.held[0]=1;a.floats[3]=2.5f;
    const size_t room=1100-ds::encodeAnimationPayload(a).size()-2;
    auto pose=fromRecords(mine.data(),J,0x55aa55aau,1,imp,room);CHECK(pose.has_value());if(!pose)return;
    a.pose=encode(*pose);auto pay=ds::encodeAnimationPayload(a);CHECK(pay.size()<=1100);
    ds::Animation got;CHECK(ds::decodeAnimationPayload(pay.data(),pay.size(),got)&&got==a);
    auto heard=decode(got.pose.data(),got.pose.size());CHECK(heard.has_value());if(!heard)return;
    auto body=records(J,99);
    mod::enemypose::Snapshot s;CHECK(toSnapshot(*heard,0x77,1.f,s));
    CHECK(mod::enemypose::applyTo(reinterpret_cast<uint8_t*>(body.data()),J,s));
    double worst=0;for(size_t j=1;j<J;++j){Quat x{mine[12*j],mine[12*j+1],mine[12*j+2],mine[12*j+3]},y{body[12*j],body[12*j+1],body[12*j+2],body[12*j+3]};
        worst=std::max(worst,mod::enemypose::angleDeg(x,y));}
    CHECK(worst<=0.5);
    for(int i=0;i<3;++i)CHECK(std::fabs(body[12+4+size_t(i)]-mine[12+4+size_t(i)])<=0.0003f);
    {auto other=records(J,99);Quat root{other[0],other[1],other[2],other[3]};Quat now{body[0],body[1],body[2],body[3]};CHECK(root==now);}
    std::printf("skeleton: %u joints in %zu pose bytes, worst %.3f degrees after the wire\n",unsigned(J),a.pose.size(),worst);
}
}
int main(){
    wire();budget();blending();fading();snapshot();endToEnd();
    std::printf("skeleton failures=%d\n",failures);return failures?1:0;
}
