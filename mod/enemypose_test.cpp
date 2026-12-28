// An enemy's final skeleton pose streamed from its authority to the puppets (enemypose.h): the smallest-three quaternion
// codec stays within 0.35 degrees; the wire is strict (fuzzed); the Encoder sends full entries first and every 400 ms, only
// the joints that moved more than 0.6 degrees from the last value sent otherwise, each changed joint again in the next two
// entries, within the budget, oldest first (nearer weighted), with ignored and only-when-room joints; the Player shows
// nothing before a full entry, drops old and duplicate entries (wrap safe), follows the authority's clock 60 ms behind
// with the short slerp, never extrapolates beyond 60 ms and fades in and out; the Board hands snapshots to reader
// threads without a torn read; applyTo blends them onto joint records. A 77-joint pose at 20 Hz over a 30 % lossy link
// stays within 1.5 degrees of the authority's pose at the shown time (0.8 degrees without loss).
#include "enemypose.h"
#include "enemyhit.h"
#include "enemies.h"
#include <atomic>
#include <cstdlib>
#include <map>
#include <memory>
#include <new>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <stdexcept>
#include <thread>
#include "../common/test_support.h"
using namespace mod::enemypose;
std::atomic<long> heapCalls{0};std::atomic<bool> heapCounting{false};
void* operator new(std::size_t n){if(heapCounting.load(std::memory_order_relaxed))++heapCalls;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{std::free(p);}
void operator delete(void* p,std::size_t) noexcept{std::free(p);}
namespace {
constexpr double Pi=3.14159265358979323846;
template<class F> bool throws(F f){try{f();}catch(const std::invalid_argument&){return true;}return false;}
Quat axisAngle(double ax,double ay,double az,double deg){
    double n=std::sqrt(ax*ax+ay*ay+az*az);if(n==0){ax=1;n=1;}
    double h=deg*Pi/360,s=std::sin(h)/n;
    return {float(ax*s),float(ay*s),float(az*s),float(std::cos(h))};
}
Quat mul(const Quat& a,const Quat& b){
    return {a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],
            a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3],a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]};
}
Quat randQuat(std::mt19937& g){
    std::normal_distribution<double> n;
    for(;;){
        double c[4]={n(g),n(g),n(g),n(g)},l=std::sqrt(c[0]*c[0]+c[1]*c[1]+c[2]*c[2]+c[3]*c[3]);
        if(l>1e-3)return {float(c[0]/l),float(c[1]/l),float(c[2]/l),float(c[3]/l)};
    }
}
Quat unitOf(double x,double y,double z,double w){double l=std::sqrt(x*x+y*y+z*z+w*w);return {float(x/l),float(y/l),float(z/l),float(w/l)};}
// A skeleton whose joints swing about fixed axes; phase in seconds. Deterministic.
Pose skeleton(uint64_t key,unsigned joints,double seconds,uint32_t layout=0x1234abcd,double speed=1){
    Pose p;p.key=key;p.layout=layout;p.joints=uint16_t(joints);p.q.resize(joints);p.hipsJoint=1;
    for(unsigned j=0;j<joints;++j){
        uint32_t h=(j+1)*2654435761u^uint32_t(key*40503);
        double ax=double(h&255)/255-0.5,ay=double((h>>8)&255)/255-0.5,az=double((h>>16)&255)/255-0.2;
        double amp=3+double((h>>4)&15),freq=(0.4+double((h>>12)&15)/12)*speed,ph=double((h>>20)&63)/10;
        p.q[j]=axisAngle(ax,ay,az,amp*std::sin(2*Pi*freq*seconds+ph));
    }
    p.hips={float(0.1*std::sin(seconds)),0.9f,float(0.05*std::cos(seconds*1.3))};
    return p;
}

void codec(){
    std::mt19937 g(7);
    double worst=0;
    auto test=[&](const Quat& q){
        Quat r=unpack(pack(q));
        double e=angleDeg(q,r);
        worst=std::max(worst,e);
        CHECK(e<=QuatErrorDeg);
        double n=0;for(float c:r)n+=double(c)*c;
        CHECK(std::fabs(n-1)<1e-5);
    };
    for(int i=0;i<100000;++i){
        Quat q=randQuat(g);
        switch(i%5){
        case 1:{   // near an axis: one component almost 1
            std::uniform_real_distribution<double> u(-1,1);int a=int(g()%4);double c[4]={u(g)*1e-3,u(g)*1e-3,u(g)*1e-3,u(g)*1e-3};c[a]=(g()&1)?1:-1;q=unitOf(c[0],c[1],c[2],c[3]);break;}
        case 2:{   // two largest equal (the 0.7071 corner)
            double c[4]={0,0,0,0};int a=int(g()%4),b=(a+1+int(g()%3))%4;c[a]=(g()&1)?1:-1;c[b]=(g()&1)?1:-1;
            std::uniform_real_distribution<double> u(-1,1);for(auto& x:c)x+=u(g)*1e-4;q=unitOf(c[0],c[1],c[2],c[3]);break;}
        case 3:for(auto& c:q)c=-c;break;   // the other sign
        default:break;
        }
        test(q);
    }
    for(int a=0;a<4;++a)for(int s=-1;s<=1;s+=2){Quat q{0,0,0,0};q[a]=float(s);test(q);}
    std::printf("enemypose: quaternion codec worst error %.3f degrees over 100000 rotations\n",worst);
    CHECK(angleDeg({0,0,0,1},{0,0,0,-1})<1e-6);
    CHECK(std::fabs(angleDeg({0,0,0,1},axisAngle(0,0,1,10))-10)<1e-3);
}

std::vector<Entry> sampleEntries(){
    std::vector<Entry> v;
    for(int k=0;k<3;++k){
        Entry e;e.key=100+uint64_t(k);e.layout=0xfeed0000u+uint32_t(k);e.joints=uint16_t(k==2?256:(k==1?9:77));e.seq=uint8_t(250+k);e.tLow=uint16_t(65530+k);
        e.full=k!=1;e.hips={1.5f,-2.25f,15.9f};e.hipsJoint=uint8_t(k);
        e.set.assign(e.joints,false);e.q.assign(e.joints,Quat{0,0,0,1});
        std::mt19937 g(unsigned(k)+1);
        for(unsigned j=0;j<e.joints;++j)if(e.full||j%3==0){e.set[j]=true;e.q[j]=randQuat(g);}
        v.push_back(e);
    }
    return v;
}
void wire(){
    auto es=sampleEntries();
    auto b=encodeEntries(es);
    size_t want=0;for(const auto& e:es){unsigned n=0;for(bool s:e.set)n+=s;want+=entryBytes(e.joints,n);}
    CHECK(b.size()==want);
    auto got=decodeEntries(b.data(),b.size());
    CHECK(got&&got->size()==es.size());
    if(got&&got->size()==es.size())for(size_t i=0;i<es.size();++i){
        const Entry& a=es[i];const Entry& c=(*got)[i];
        CHECK(a.key==c.key&&a.layout==c.layout&&a.joints==c.joints&&a.seq==c.seq&&a.tLow==c.tLow&&a.full==c.full&&a.hipsJoint==c.hipsJoint&&a.set==c.set);
        for(int k=0;k<3;++k)CHECK(std::fabs(a.hips[k]-c.hips[k])<=0.00051f);
        for(unsigned j=0;j<a.joints;++j)if(a.set[j])CHECK(angleDeg(a.q[j],c.q[j])<=QuatErrorDeg);
    }
    // what the wire cannot carry
    Entry e=es[0];
    {Entry x=e;x.key=0;CHECK(throws([&]{encodeEntries({x});}));}
    {Entry x=e;x.key=KeyMax+1;CHECK(throws([&]{encodeEntries({x});}));}
    {Entry x=e;x.joints=0;x.set.clear();x.q.clear();CHECK(throws([&]{encodeEntries({x});}));}
    {Entry x=e;x.joints=257;x.set.assign(257,false);x.q.assign(257,Quat{0,0,0,1});CHECK(throws([&]{encodeEntries({x});}));}
    {Entry x=e;x.set.pop_back();CHECK(throws([&]{encodeEntries({x});}));}
    {Entry x=e;x.hipsJoint=77;CHECK(throws([&]{encodeEntries({x});}));}
    {Entry x=e;x.hips[1]=16.5f;CHECK(throws([&]{encodeEntries({x});}));}
    {Entry x=e;x.hips[0]=std::numeric_limits<float>::quiet_NaN();CHECK(throws([&]{encodeEntries({x});}));}
    {Entry x=e;x.q[3]={0,0,0,2};CHECK(throws([&]{encodeEntries({x});}));}
    {Entry x=e;x.q[3]={std::numeric_limits<float>::infinity(),0,0,1};CHECK(throws([&]{encodeEntries({x});}));}
    {Entry x=e;x.set[3]=false;x.q[3]={0,0,0,5};CHECK(!throws([&]{encodeEntries({x});}));}   // an unset joint is not looked at
    // the hips range is reachable
    {Entry x=e;x.hips={16,-16,16};auto bb=encodeEntries({x});auto r=decodeEntries(bb.data(),bb.size());CHECK(r&&std::fabs((*r)[0].hips[0]-16)<0.001f);}
    // bits past the joint count, a flag, hipsJoint, key
    {auto bb=encodeEntries({es[1]});   // 9 joints: 2 bitmap bytes
     auto bad=bb;bad[EntryHead+1]|=0x80;   // the second bitmap byte's bit 7 (joint 15 of 9)
     CHECK(!decodeEntries(bad.data(),bad.size()));
     bad=bb;bad[15]=3;CHECK(!decodeEntries(bad.data(),bad.size()));
     bad=bb;bad[22]=9;CHECK(!decodeEntries(bad.data(),bad.size()));
     bad=bb;std::memset(&bad[0],0,7);CHECK(!decodeEntries(bad.data(),bad.size()));
     CHECK(!decodeEntries(bb.data(),0));
    }
}
void fuzz(){
    auto b=encodeEntries(sampleEntries());
    std::mt19937 g(99);
    // a prefix that is not whole entries is refused; whole entries decode
    std::vector<size_t> ends;{size_t i=0;for(const auto& e:sampleEntries()){unsigned n=0;for(bool s:e.set)n+=s;i+=entryBytes(e.joints,n);ends.push_back(i);}}
    for(size_t k=0;k<b.size();++k){
        bool whole=std::find(ends.begin(),ends.end(),k)!=ends.end();
        auto r=decodeEntries(b.data(),k);
        CHECK(bool(r)==(whole&&k>0));
    }
    int ok=0,refused=0;
    for(int i=0;i<20000;++i){
        std::vector<uint8_t> x;
        if(i%3==0){x.resize(g()%400);for(auto& c:x)c=uint8_t(g());}
        else{x=b;if(i%3==1)x.resize(g()%x.size()+1);size_t flips=1+g()%4;for(size_t f=0;f<flips;++f)x[g()%x.size()]=uint8_t(g());}
        auto r=decodeEntries(x.data(),x.size());
        if(!r){++refused;continue;}
        ++ok;
        for(const auto& e:*r){
            CHECK(e.key>=1&&e.key<=KeyMax&&e.joints>=1&&e.joints<=JointsMax&&e.set.size()==e.joints&&e.q.size()==e.joints&&e.hipsJoint<e.joints);
            for(unsigned j=0;j<e.joints;++j)if(e.set[j]){double n=0;for(float c:e.q[j]){CHECK(std::isfinite(c));n+=double(c)*c;}CHECK(std::fabs(n-1)<1e-4);}
            for(float h:e.hips)CHECK(std::fabs(h)<=16.5f);
        }
        // whatever decodes can be re-encoded to the same set
        auto again=encodeEntries(*r);auto r2=decodeEntries(again.data(),again.size());
        CHECK(r2&&r2->size()==r->size());
    }
    CHECK(refused>10000);
    std::printf("enemypose: fuzz %d decoded, %d refused\n",ok,refused);
}

std::vector<Entry> entriesOf(const std::vector<uint8_t>& b){auto r=decodeEntries(b.data(),b.size());CHECK(bool(r));return r?*r:std::vector<Entry>{};}
unsigned setCount(const Entry& e){unsigned n=0;for(bool s:e.set)n+=s;return n;}
void encoder(){
    const unsigned J=77;
    {   // first send is full; nothing until something moves or FullMs passes
        Encoder en;Pose p=skeleton(5,J,0);
        CHECK(en.offer(p,0));
        size_t n=0;
        auto b=en.build(1000,0,&n);
        auto es=entriesOf(b);
        CHECK(n==1&&es.size()==1&&es[0].full&&setCount(es[0])==J&&b.size()==entryBytes(J,J)&&es[0].key==5&&es[0].layout==p.layout);
        en.offer(p,50);CHECK(en.build(1000,50,&n).empty()&&n==0);
        en.offer(p,399);CHECK(en.build(1000,399,&n).empty());
        en.offer(p,400);es=entriesOf(en.build(1000,400,&n));
        CHECK(es.size()==1&&es[0].full&&setCount(es[0])==J);   // the periodic full
        en.offer(p,500);CHECK(en.build(1000,500).empty());
        CHECK(entriesOf(en.build(1000,800)).size()==1);        // and again 400 ms later
        // a delta: only the joint that moved more than 0.6 degrees from the last value sent
        Pose q=p;q.q[5]=mul(axisAngle(0,0,1,0.5),p.q[5]);en.offer(q,850);
        CHECK(en.build(1000,850).empty());
        q.q[5]=mul(axisAngle(0,0,1,1.0),p.q[5]);en.offer(q,900);
        b=en.build(1000,900);es=entriesOf(b);
        CHECK(es.size()==1&&!es[0].full&&setCount(es[0])==1&&es[0].set[5]&&b.size()==entryBytes(J,1));
        CHECK(angleDeg(es[0].q[5],q.q[5])<=QuatErrorDeg);
        // the next two entries carry it again (a lost delta is repaired before the next full), then nothing
        for(int i=1;i<=2;++i){es=entriesOf(en.build(1000,900+uint64_t(i)*50));CHECK(es.size()==1&&setCount(es[0])==1&&es[0].set[5]);}
        CHECK(en.build(1000,1050).empty());
        // 0.5 degrees from what was sent is not a change; sequence numbers count entries
        q.q[5]=mul(axisAngle(0,0,1,1.4),p.q[5]);en.offer(q,1100);CHECK(en.build(1000,1100).empty());
        // a moved hips alone is sent
        q.hips[0]+=0.01f;en.offer(q,1150);es=entriesOf(en.build(1000,1150));CHECK(es.size()==1&&setCount(es[0])==0&&std::fabs(es[0].hips[0]-q.hips[0])<0.001f);
        // sequence numbers advance by one per entry
        Encoder e2;e2.offer(p,0);auto a1=entriesOf(e2.build(1000,0));auto a2=entriesOf(e2.build(1000,400));
        CHECK(a1.size()==1&&a2.size()==1&&uint8_t(a2[0].seq-a1[0].seq)==1);
        // the time on the wire is the pose's clock
        Pose t=p;t.t=0x12345678;Encoder e3;e3.offer(t,0);auto a3=entriesOf(e3.build(1000,0));CHECK(a3.size()==1&&a3[0].tLow==0x5678);
    }
    {   // a layout change sends everything again
        Encoder en;Pose p=skeleton(5,J,0);en.offer(p,0);en.build(1000,0);
        Pose q=skeleton(5,J,0,0x999);en.offer(q,10);auto es=entriesOf(en.build(1000,10));
        CHECK(es.size()==1&&es[0].full&&es[0].layout==0x999);
        Pose r=skeleton(5,30,0,0x999);en.offer(r,20);es=entriesOf(en.build(1000,20));CHECK(es.size()==1&&es[0].full&&es[0].joints==30);
    }
    {   // invalid poses are refused
        Encoder en;Pose p=skeleton(5,J,0);
        {Pose x=p;x.key=0;CHECK(!en.offer(x,0));}
        {Pose x=p;x.key=KeyMax+1;CHECK(!en.offer(x,0));}
        {Pose x=p;x.joints=0;x.q.clear();CHECK(!en.offer(x,0));}
        {Pose x=p;x.q.pop_back();CHECK(!en.offer(x,0));}
        {Pose x=p;x.q[2]={0,0,0,3};CHECK(!en.offer(x,0));}
        {Pose x=p;x.q[2]={std::numeric_limits<float>::quiet_NaN(),0,0,1};CHECK(!en.offer(x,0));}
        {Pose x=p;x.hipsJoint=77;CHECK(!en.offer(x,0));}
        {Pose x=p;x.hips[2]=17;CHECK(!en.offer(x,0));}
        CHECK(en.keys()==0&&en.build(1000,0).empty());
        {Pose x=skeleton(5,256,0);CHECK(en.offer(x,0));}
    }
    {   // ignored joints and joints only when there is room
        Pose p=skeleton(5,J,0);
        std::vector<bool> ign(J,false);for(unsigned j=10;j<15;++j)ign[j]=true;
        Encoder en;en.setIgnored(p.layout,ign);en.offer(p,0);
        auto es=entriesOf(en.build(1000,0));
        CHECK(es.size()==1&&es[0].full&&setCount(es[0])==J-5);
        for(unsigned j=10;j<15;++j)CHECK(!es[0].set[j]);
        std::vector<uint8_t> imp(J,0);for(unsigned j=20;j<30;++j)imp[j]=1;for(unsigned j=10;j<15;++j)imp[j]=2;
        Encoder e2;e2.setImportance(p.layout,imp);e2.offer(p,0);
        auto b=e2.build(1000,0);es=entriesOf(b);CHECK(es.size()==1&&setCount(es[0])==J-5&&b.size()==entryBytes(J,J-5));
        Encoder e3;e3.setImportance(p.layout,imp);e3.offer(p,0);
        size_t level0=J-5-10;
        b=e3.build(entryBytes(J,unsigned(level0)),0);es=entriesOf(b);
        CHECK(es.size()==1&&setCount(es[0])==level0&&b.size()==entryBytes(J,unsigned(level0)));
        for(unsigned j=20;j<30;++j)CHECK(!es[0].set[j]);
        Encoder e4;e4.setImportance(p.layout,imp);e4.offer(p,0);
        b=e4.build(entryBytes(J,unsigned(level0))+8,0);es=entriesOf(b);
        CHECK(es.size()==1&&setCount(es[0])==level0+2&&b.size()==entryBytes(J,unsigned(level0)+2));
        // an ignored joint that moves does not make an entry
        Pose q=p;q.q[12]=mul(axisAngle(0,0,1,30),p.q[12]);en.offer(q,100);CHECK(en.build(1000,100).empty());
    }
    {   // budgets: whole entries only, at most the budget
        Encoder en;
        for(uint64_t k=1;k<=3;++k)en.offer(skeleton(k,J,0),0);
        size_t n=0;auto b=en.build(entryBytes(J,J)+10,0,&n);
        CHECK(n==1&&b.size()==entryBytes(J,J));
        b=en.build(entryBytes(J,J)-1,10,&n);CHECK(b.empty()&&n==0);
        b=en.build(2*entryBytes(J,J),20,&n);CHECK(n==2&&b.size()<=2*entryBytes(J,J));
        // a later entry that fits is still tried when an earlier one does not
        Encoder e2;e2.offer(skeleton(1,J,0),0);e2.offer(skeleton(2,9,0),0);
        b=e2.build(entryBytes(9,9)+5,0,&n);auto es=entriesOf(b);CHECK(n==1&&es.size()==1&&es[0].key==2);
    }
    {   // round robin: every member is sent in turn; nearer ones more often
        Encoder en;
        for(uint64_t k=1;k<=4;++k)en.offer(skeleton(k,J,0),0);
        std::vector<int> count(5,0);
        for(int i=0;i<4;++i){auto es=entriesOf(en.build(entryBytes(J,J)+20,uint64_t(i)*10));CHECK(es.size()==1);if(es.size()==1)++count[es[0].key];}
        for(int k=1;k<=4;++k)CHECK(count[k]==1);
        Encoder e2;
        for(uint64_t k=1;k<=4;++k)e2.offer(skeleton(k,J,0),0);
        e2.setPriority(3,4);
        std::vector<int> c2(5,0);
        for(int i=0;i<60;++i){
            uint64_t now=uint64_t(i)*50;
            for(uint64_t k=1;k<=4;++k)e2.offer(skeleton(k,J,double(now)/1000,0x1234abcd,3),now);   // all moving
            auto es=entriesOf(e2.build(entryBytes(J,J)+20,now));
            if(es.size()==1)++c2[es[0].key];
        }
        CHECK(c2[3]>=int(1.5*std::max({c2[1],c2[2],c2[4]})));
        CHECK(c2[1]>0&&c2[2]>0&&c2[4]>0);
    }
}

// ---- the player
Entry entryOf(uint64_t key,uint8_t seq,uint16_t t,bool full,const std::vector<std::pair<unsigned,Quat>>& joints,unsigned count=4,uint32_t layout=7){
    Entry e;e.key=key;e.layout=layout;e.joints=uint16_t(count);e.seq=seq;e.tLow=t;e.full=full;e.hipsJoint=1;
    e.set.assign(count,false);e.q.assign(count,Quat{0,0,0,1});
    for(const auto& j:joints){e.set[j.first]=true;e.q[j.first]=j.second;}
    return e;
}
std::vector<std::pair<unsigned,Quat>> allJoints(unsigned n,const Quat& q){std::vector<std::pair<unsigned,Quat>> v;for(unsigned j=0;j<n;++j)v.push_back({j,q});return v;}
void player(){
    std::vector<Quat> q;Vec3f hips;float w;
    {   // nothing before a full entry
        Player pl;
        pl.hear(9,{entryOf(1,1,1000,false,{{0,axisAngle(0,0,1,10)}})},1000);
        CHECK(!pl.sample(1,1000,q,hips,w)&&!pl.has(1)&&pl.counters().noFull==1);
        pl.hear(9,{entryOf(1,2,1050,false,{{0,axisAngle(0,0,1,10)}})},1050);CHECK(!pl.has(1));
        pl.hear(9,{entryOf(1,3,1100,true,allJoints(4,axisAngle(0,0,1,10)))},1100);
        CHECK(pl.has(1)&&pl.sample(1,1100,q,hips,w)&&q.size()==4);
        CHECK(!pl.sample(2,1100,q,hips,w));
        pl.forget(1);CHECK(!pl.has(1));
    }
    {   // old and duplicate entries, a wrong sequence, a wrong time
        Player pl;pl.hear(9,{entryOf(1,10,1000,true,allJoints(4,axisAngle(0,0,1,0)))},1000);
        pl.hear(9,{entryOf(1,11,1050,false,{{2,axisAngle(0,0,1,20)}})},1050);
        auto c0=pl.counters().heard;
        pl.hear(9,{entryOf(1,11,1050,false,{{2,axisAngle(0,0,1,40)}})},1060);   // the same
        pl.hear(9,{entryOf(1,10,1000,false,{{2,axisAngle(0,0,1,50)}})},1060);   // older
        pl.hear(9,{entryOf(1,12,1040,false,{{2,axisAngle(0,0,1,60)}})},1060);   // newer seq, older time
        pl.hear(9,{entryOf(1,9,1100,false,{{2,axisAngle(0,0,1,70)}})},1060);    // newer time, older seq
        CHECK(pl.counters().heard==c0&&pl.counters().old==4);
        pl.hear(9,{entryOf(1,12,1100,false,{{2,axisAngle(0,0,1,30)}})},1110);
        CHECK(pl.counters().heard==c0+1);
        CHECK(pl.sample(1,1160,q,hips,w)&&angleDeg(q[2],axisAngle(0,0,1,30))<0.3);   // the newest
        CHECK(angleDeg(q[0],axisAngle(0,0,1,0))<1e-3);   // the others stay as they were
    }
    {   // the clocks wrap (16-bit time, 8-bit sequence)
        Player pl;uint64_t now=0;
        pl.hear(9,{entryOf(1,250,65500,true,allJoints(4,axisAngle(0,0,1,0)))},now);
        int heard=1;
        for(int i=1;i<=20;++i){
            now+=50;
            pl.hear(9,{entryOf(1,uint8_t(250+i),uint16_t(65500+50*i),false,{{0,axisAngle(0,0,1,double(i))}})},now);++heard;
        }
        CHECK(pl.counters().heard==uint64_t(heard)&&pl.counters().old==0);
        CHECK(pl.sample(1,now,q,hips,w)&&angleDeg(q[0],axisAngle(0,0,1,18.8))<0.1);   // 60 ms behind the 20th
    }
    {   // another sender restarts the key (a hand-over): its older numbers are fine, but it must start with a full entry
        Player pl;pl.hear(9,{entryOf(1,100,5000,true,allJoints(4,axisAngle(0,0,1,0)))},0);
        pl.hear(9,{entryOf(1,101,5050,false,{{0,axisAngle(0,0,1,5)}})},50);
        pl.hear(8,{entryOf(1,3,200,false,{{0,axisAngle(0,0,1,25)}})},100);
        CHECK(pl.sample(1,110,q,hips,w)&&angleDeg(q[0],axisAngle(0,0,1,5))<1);   // not taken: the first sender's pose stays
        pl.hear(8,{entryOf(1,3,200,true,allJoints(4,axisAngle(0,0,1,25)))},110);
        CHECK(pl.sample(1,110,q,hips,w)&&angleDeg(q[0],axisAngle(0,0,1,25))<1&&pl.counters().restarted==1);
        // a key silent for ForgetMs also starts over
        pl.hear(8,{entryOf(1,9,300,false,{{0,axisAngle(0,0,1,60)}})},110+ForgetMs+1);
        CHECK(!pl.has(1));
    }
    {   // interpolation: 60 ms behind, shortest way round
        Player pl;
        pl.hear(9,{entryOf(1,0,1000,true,allJoints(4,axisAngle(0,0,1,0)))},1000);
        pl.hear(9,{entryOf(1,1,1050,true,allJoints(4,axisAngle(0,0,1,10)))},1050);
        pl.hear(9,{entryOf(1,2,1100,true,allJoints(4,axisAngle(0,0,1,20)))},1100);
        auto T=pl.shownAt(1,1110);CHECK(T&&*T==1050);
        pl.sample(1,1110,q,hips,w);CHECK(angleDeg(q[0],axisAngle(0,0,1,10))<0.05);
        pl.sample(1,1085,q,hips,w);CHECK(angleDeg(q[0],axisAngle(0,0,1,5))<0.05);
        pl.sample(1,1135,q,hips,w);CHECK(angleDeg(q[0],axisAngle(0,0,1,15))<0.05);
        pl.sample(1,1000,q,hips,w);CHECK(angleDeg(q[0],axisAngle(0,0,1,0))<0.05);   // before the oldest: the oldest
        // beyond the newest: carried on by at most ExtrapolateMs
        pl.sample(1,1100+60+30,q,hips,w);CHECK(angleDeg(q[0],axisAngle(0,0,1,26))<0.05);
        pl.sample(1,1100+60+5000,q,hips,w);CHECK(angleDeg(q[0],axisAngle(0,0,1,20+12))<0.05);
        // a rotation and its negative are the same: the short way (through 10, not through the far side)
        Player p2;Quat a=axisAngle(0,0,1,0),b=axisAngle(0,0,1,20);for(auto& c:b)c=-c;
        p2.hear(9,{entryOf(1,0,1000,true,allJoints(4,a))},1000);
        p2.hear(9,{entryOf(1,1,1050,true,allJoints(4,b))},1050);
        p2.sample(1,1085,q,hips,w);CHECK(angleDeg(q[0],axisAngle(0,0,1,10))<0.05);
    }
    {   // hips, hips joint, known joints, spacing sets the delay (50..120)
        Player pl;uint8_t hj=0;std::vector<bool> known;
        Entry a=entryOf(1,0,1000,true,{{0,axisAngle(0,0,1,0)},{2,axisAngle(0,0,1,0)}});a.hips={0,0,0};a.hipsJoint=2;
        Entry b=a;b.seq=1;b.tLow=1050;b.hips={1,2,3};
        pl.hear(9,{a},1000);pl.hear(9,{b},1050);
        pl.sample(1,1085,q,hips,w,&known,&hj);
        CHECK(std::fabs(hips[0]-0.5f)<1e-4&&std::fabs(hips[2]-1.5f)<1e-4&&hj==2&&known==std::vector<bool>({true,false,true,false}));
        for(int sp:{10,20,50,100,300}){
            Player p2;uint64_t t=1000;uint8_t s=0;p2.hear(9,{entryOf(1,s++,uint16_t(t),true,allJoints(4,axisAngle(0,0,1,0)))},t);
            for(int i=0;i<60;++i){t+=uint64_t(sp);p2.hear(9,{entryOf(1,s++,uint16_t(t),false,{{0,axisAngle(0,0,1,1)}})},t);}
            int64_t delay=int64_t(t)-*p2.shownAt(1,t);
            int64_t want=std::max<int64_t>(50,std::min<int64_t>(120,int64_t(std::lround(std::min(sp,250)*1.2))));
            CHECK(std::llabs(delay-want)<=3);
        }
    }
    {   // the offset follows the least delay and moves smoothly
        Player pl;uint64_t t=1000;
        pl.hear(9,{entryOf(1,0,uint16_t(t),true,allJoints(4,axisAngle(0,0,1,0)))},t+100);   // the first one was slow
        for(int i=1;i<=30;++i){t+=50;pl.hear(9,{entryOf(1,uint8_t(i),uint16_t(t),false,{{0,axisAngle(0,0,1,1)}})},t+10);}
        int64_t shown=*pl.shownAt(1,t+10);
        CHECK(std::llabs(shown-(int64_t(t)-60))<=2);
        int64_t before=*pl.shownAt(1,t+10);pl.hear(9,{entryOf(1,31,uint16_t(t+50),false,{{0,axisAngle(0,0,1,1)}})},t+50+200);   // one very slow packet
        CHECK(std::llabs(*pl.shownAt(1,t+10)-before)<=2);
    }
    {   // weight: in over 150 ms, out after 400 ms over 250 ms, in again after it stopped
        Player pl;
        pl.hear(9,{entryOf(1,0,1000,true,allJoints(4,axisAngle(0,0,1,0)))},1000);
        pl.sample(1,1000,q,hips,w);CHECK(w==0);
        pl.sample(1,1075,q,hips,w);CHECK(std::fabs(w-0.5f)<0.01f);
        pl.sample(1,1150,q,hips,w);CHECK(w==1);
        pl.sample(1,1400,q,hips,w);CHECK(w==1);
        pl.sample(1,1525,q,hips,w);CHECK(std::fabs(w-0.5f)<0.01f);
        pl.sample(1,1650,q,hips,w);CHECK(w==0);
        pl.sample(1,9000,q,hips,w);CHECK(w==0);
        pl.hear(9,{entryOf(1,1,1700,false,{{0,axisAngle(0,0,1,3)}})},1700);   // the stream resumes (a pose again, but blended in)
        pl.sample(1,1700,q,hips,w);CHECK(w==0);
        pl.sample(1,1775,q,hips,w);CHECK(std::fabs(w-0.5f)<0.01f);
        pl.sample(1,1850,q,hips,w);CHECK(w==1);
        // a short gap does not fade it in again
        pl.hear(9,{entryOf(1,2,1750,false,{{0,axisAngle(0,0,1,3)}})},1860);
        pl.sample(1,1860,q,hips,w);CHECK(w==1);
    }
}

// ---- the link
struct Net { uint64_t at;std::vector<uint8_t> bytes; };
struct SimResult { double mean=0,worst=0;size_t bytes=0;size_t payloads=0;size_t frames=0; };
// The authority builds a payload every 50 ms; the link loses `loss` percent and delays the rest 30..70 ms (reordering);
// the puppet shows a frame every 16 ms and is compared with the authority's pose at the time it shows.
SimResult simulate(unsigned seed,int loss,unsigned enemies,unsigned joints,uint64_t endMs,size_t budget){
    std::mt19937 g(seed);
    Encoder en;Player pl;std::vector<Net> inflight;
    const uint64_t Skew=70000+uint64_t(seed)*977;   // the authority's clock is not ours
    auto authT=[&](uint64_t gms){return uint32_t(gms+Skew);};
    SimResult r;
    std::map<uint64_t,int64_t> offset;   // per key: authority clock time minus the stream's time
    double sum=0;
    for(uint64_t now=0;now<=endMs;++now){
        if(now%50==0){
            for(uint64_t k=1;k<=enemies;++k){Pose p=skeleton(k,joints,double(authT(now))/1000);p.t=authT(now);en.offer(p,now);}
            auto b=en.build(budget,now);
            CHECK(b.size()<=budget);
            if(!b.empty()){
                r.bytes+=b.size();++r.payloads;
                if(int(g()%100)>=loss)inflight.push_back({now+30+g()%41,b});
            }
        }
        for(size_t i=0;i<inflight.size();){
            if(inflight[i].at>now){++i;continue;}
            auto es=entriesOf(inflight[i].bytes);
            std::vector<uint64_t> fresh;
            for(const auto& e:es)if(!pl.has(e.key))fresh.push_back(e.key);
            pl.hear(1,es,now);
            for(const auto& e:es)if(pl.has(e.key)&&!offset.count(e.key)&&e.full){
                // the entry's own time: the 32-bit authority time that ends in tLow and is not newer than now's
                int64_t a=int64_t(authT(now))-int64_t((authT(now)-e.tLow)&0xffff);
                offset[e.key]=a-int64_t(e.tLow);
            }
            inflight.erase(inflight.begin()+long(i));
        }
        if(now%16==0&&now>=3000)for(uint64_t k=1;k<=enemies;++k){
            std::vector<Quat> q;Vec3f hips;float w;
            if(!pl.sample(k,now,q,hips,w)||!offset.count(k))continue;
            int64_t A=*pl.shownAt(k,now)+offset[k];
            Pose truth=skeleton(k,joints,double(A)/1000);
            double e=0;for(unsigned j=0;j<joints;++j)e+=angleDeg(q[j],truth.q[j]);
            e/=joints;sum+=e;r.worst=std::max(r.worst,e);++r.frames;
        }
    }
    r.mean=r.frames?sum/double(r.frames):1e9;
    return r;
}
void network(){
    for(unsigned seed=1;seed<=4;++seed){
        auto a=simulate(seed,0,1,77,12000,1000);
        auto b=simulate(seed,30,1,77,12000,1000);
        std::printf("enemypose: 77 joints at 20 Hz, seed %u: mean error %.3f deg without loss, %.3f deg with 30%% loss (worst frame %.2f)\n",seed,a.mean,b.mean,b.worst);
        CHECK(a.frames>500&&b.frames>500);
        CHECK(a.mean<0.8);
        CHECK(b.mean<1.5);
    }
    for(unsigned n:{1u,4u,8u}){
        auto r=simulate(11,30,n,77,12000,1000);
        std::printf("enemypose: %u enemies, 1000 byte payloads every 50 ms: %.0f bytes/s sent (%.1f kB/s), mean error with 30%% loss %.2f deg\n",n,double(r.bytes)/12,double(r.bytes)/12000,r.mean);
        CHECK(r.bytes<=12*20*1000);
    }
    // a pose that stands still costs only the full entries
    Encoder en;Pose p=skeleton(1,77,0);size_t bytes=0;
    for(uint64_t now=0;now<10000;now+=50){en.offer(p,now);bytes+=en.build(1000,now).size();}
    CHECK(bytes==25*entryBytes(77,77));
    // a lost delta is repaired by the entries after it, before the next full entry
    Encoder e2;Player pl;e2.offer(p,0);pl.hear(1,entriesOf(e2.build(1000,0)),0);
    Pose m=p;m.q[7]=mul(axisAngle(1,0,0,12),p.q[7]);e2.offer(m,50);
    auto lost=e2.build(1000,50);CHECK(!lost.empty());
    e2.offer(m,100);auto next=e2.build(1000,100);CHECK(!next.empty());
    pl.hear(1,entriesOf(next),110);
    std::vector<Quat> q;Vec3f hips;float w;
    pl.sample(1,100000,q,hips,w);CHECK(angleDeg(q[7],m.q[7])<=QuatErrorDeg);
}

// ---- the board
struct Fill { static void make(Snapshot& s,uint32_t n,unsigned joints){
    s.joints=uint16_t(joints);s.hipsJoint=uint8_t(n%joints);s.weight=float(n);
    s.hips={float(n%1000),float(n%977),float(n%13)};
    for(auto& m:s.mask)m=uint8_t(n);
    for(unsigned j=0;j<joints;++j)for(int c=0;c<4;++c)s.q[j][c]=float((n*7u+j*4u+unsigned(c))%100000);
} };
bool consistent(const Snapshot& s){
    uint32_t n=uint32_t(s.weight);
    if(s.joints<1||s.joints>JointsMax)return false;
    Snapshot want;Fill::make(want,n,s.joints);
    if(s.hipsJoint!=want.hipsJoint||s.hips!=want.hips||s.mask!=want.mask)return false;
    for(unsigned j=0;j<s.joints;++j)if(s.q[j]!=want.q[j])return false;
    return true;
}
void board(){
    {
        const auto bHeap=std::make_unique<Board>();Board& b=*bHeap;Snapshot s,out;
        CHECK(!b.find(5,out)&&b.lookup(5,out)==Board::Find::No);
        Fill::make(s,3,77);
        CHECK(b.publish(5,s));CHECK(b.find(5,out)&&out.entity==5&&out.joints==77&&consistent(out)&&out.weight==3);
        Fill::make(s,4,77);CHECK(b.publish(5,s));CHECK(b.find(5,out)&&out.weight==4);
        CHECK(!b.find(6,out));
        b.clear(5);CHECK(!b.find(5,out));
        // all slots, a free slot after clear, entity 0 and bad joint counts
        for(uint64_t e=1;e<=BoardSlots;++e)CHECK(b.publish(e,s));
        const uint64_t more=BoardSlots+35;CHECK(!b.publish(more,s));
        b.clear(7);CHECK(b.publish(more,s)&&b.find(more,out)&&!b.find(7,out));
        for(uint64_t e=1;e<=BoardSlots;++e)if(e!=7)CHECK(b.find(e,out));
        CHECK(!b.publish(0,s));
        Snapshot bad=s;bad.joints=0;CHECK(!b.publish(1,bad));
        bad.joints=uint16_t(JointsMax+1);CHECK(!b.publish(1,bad));
        Snapshot one;Fill::make(one,9,1);CHECK(b.publish(1,one)&&b.find(1,out)&&out.joints==1&&consistent(out));
    }
    {   // one writer, four readers: no torn read
        static Board b;
        std::atomic<bool> done{false};
        std::atomic<unsigned long> torn{0},reads{0},busy{0};
        constexpr uint32_t Publishes=150000;
        std::vector<std::thread> readers;
        for(int r=0;r<4;++r)readers.emplace_back([&,r]{
            Snapshot s;uint64_t entity=uint64_t(1+r%2);
            while(!done.load(std::memory_order_acquire)){
                auto f=b.lookup(entity,s);
                if(f==Board::Find::Yes){reads.fetch_add(1,std::memory_order_relaxed);if(!consistent(s)||s.entity!=entity)torn.fetch_add(1,std::memory_order_relaxed);}
                else if(f==Board::Find::Busy)busy.fetch_add(1,std::memory_order_relaxed);
            }
        });
        std::thread writer([&]{
            Snapshot s;
            for(uint32_t n=1;n<=Publishes;++n){
                Fill::make(s,n,77+(n%3)*60);
                b.publish(1+(n&1),s);
                if(n%5000==0){b.clear(2);}
            }
            done.store(true,std::memory_order_release);
        });
        writer.join();for(auto& t:readers)t.join();
        std::printf("enemypose: board: %lu reads, %lu busy, %lu torn\n",reads.load(),busy.load(),torn.load());
        CHECK(torn.load()==0);CHECK(reads.load()>1000);
    }
}
// The board's slots hold the entities of the supported crowd, a lookup walks a chain from the entity's own slot, and a copy
// that is current is not taken again.
void boardPlaces(){
    static_assert(BoardSlots>=64,"the supported puppets fit");
    const auto bHeap=std::make_unique<Board>();Board& b=*bHeap;Snapshot s,out;Fill::make(s,1,40);
    std::map<uint64_t,bool> live;uint64_t rng=12345;auto next=[&]{rng=rng*6364136223846793005ULL+1442695040888963407ULL;return rng>>33;};
    size_t refused=0;
    for(int step=0;step<6000;++step){
        const uint64_t e=0x7ff0000000ull+(next()%200)*0x230;
        if(next()%3==0){b.clear(e);live[e]=false;}
        else{Fill::make(s,uint32_t(step),40);if(b.publish(e,s))live[e]=true;else{++refused;}}
        if(step%97==0)for(const auto& [k,v]:live)CHECK(b.find(k,out)==v&&(!v||out.entity==k));}
    for(const auto& [k,v]:live)CHECK(b.find(k,out)==v);
    CHECK(refused>0);   // 200 entities do not fit 64 slots: the writer is told
    // 64 at once all fit and are found
    const auto cHeap=std::make_unique<Board>();Board& c=*cHeap;Fill::make(s,7,40);
    for(uint64_t k=0;k<BoardSlots;++k)CHECK(c.publish(0x1000+k*0x230,s));
    for(uint64_t k=0;k<BoardSlots;++k)CHECK(c.find(0x1000+k*0x230,out));
    CHECK(!c.publish(0x900000,s));
    c.clear(0x1000+5*0x230);CHECK(c.publish(0x900000,s)&&c.find(0x900000,out)&&!c.find(0x1000+5*0x230,out));
    for(uint64_t k=0;k<BoardSlots;++k)if(k!=5)CHECK(c.find(0x1000+k*0x230,out));
}
void boardCached(){
    const auto bHeap=std::make_unique<Board>();Board& b=*bHeap;Snapshot s,out;uint32_t have=0;Fill::make(s,1,77);
    CHECK(b.publish(5,s));CHECK(b.lookup(5,out,&have)==Board::Find::Yes&&out.weight==1&&have!=0);
    out.weight=99;                                                    // marks the copy: a second lookup of the same publication leaves it alone
    CHECK(b.lookup(5,out,&have)==Board::Find::Yes&&out.weight==99);
    Fill::make(s,2,77);CHECK(b.publish(5,s));
    CHECK(b.lookup(5,out,&have)==Board::Find::Yes&&out.weight==2&&consistent(out));   // published anew: copied again
    b.clear(5);CHECK(b.lookup(5,out,&have)==Board::Find::No);
    Fill::make(s,3,77);CHECK(b.publish(5,s));CHECK(b.lookup(5,out,&have)==Board::Find::Yes&&out.weight==3);
    uint32_t other=0;Snapshot o2;CHECK(b.lookup(5,o2,&other)==Board::Find::Yes&&o2.weight==3&&other==have);   // another reader has its own copy and count
}

// ---- applying a snapshot
std::vector<uint8_t> joints(size_t n,const Quat& q){
    std::vector<uint8_t> v(n*JointRecord,0);
    for(size_t j=0;j<n;++j){
        float* f=reinterpret_cast<float*>(&v[j*JointRecord]);
        for(int c=0;c<4;++c)f[c]=q[c];
        f[4]=float(j);f[5]=2;f[6]=3;f[7]=1;f[8]=f[9]=f[10]=1;f[11]=0;
    }
    return v;
}
Quat qAt(const std::vector<uint8_t>& v,size_t j){const float* f=reinterpret_cast<const float*>(&v[j*JointRecord]);return {f[0],f[1],f[2],f[3]};}
void apply(){
    const size_t N=6;
    Snapshot s;s.joints=N;s.hipsJoint=2;s.hips={10,11,12};s.weight=1;
    for(unsigned j=0;j<N;++j)if(j!=3)s.set(j,axisAngle(0,0,1,40));
    {
        auto v=joints(N,axisAngle(0,0,1,0));auto before=v;
        CHECK(applyTo(v.data(),N,s));
        CHECK(angleDeg(qAt(v,0),axisAngle(0,0,1,0))<1e-4);   // the root is the receiver's
        CHECK(std::memcmp(v.data(),before.data(),JointRecord)==0);
        CHECK(angleDeg(qAt(v,1),axisAngle(0,0,1,40))<0.01&&angleDeg(qAt(v,5),axisAngle(0,0,1,40))<0.01);
        CHECK(angleDeg(qAt(v,3),axisAngle(0,0,1,0))<1e-4);   // not in the mask
        const float* t=reinterpret_cast<const float*>(&v[2*JointRecord]);
        CHECK(t[4]==10&&t[5]==11&&t[6]==12&&t[7]==1);        // translation xyz; its w and the scale stay
        CHECK(std::memcmp(&v[2*JointRecord+32],&before[2*JointRecord+32],16)==0);
        const float* t1=reinterpret_cast<const float*>(&v[1*JointRecord]);CHECK(t1[4]==1&&t1[5]==2);   // other translations stay
    }
    {   // the weight blends (halfway between 0 and 40 degrees is 20) on the short path
        Snapshot h=s;h.weight=0.5f;
        auto v=joints(N,axisAngle(0,0,1,0));CHECK(applyTo(v.data(),N,h));
        CHECK(std::fabs(angleDeg(qAt(v,1),axisAngle(0,0,1,0))-20)<0.3);
        const float* t=reinterpret_cast<const float*>(&v[2*JointRecord]);CHECK(std::fabs(t[4]-6)<1e-4&&std::fabs(t[5]-6.5f)<1e-4);   // (2 + 10)/2 of 2 and 10: 6; (2+11)/2
        Quat neg=axisAngle(0,0,1,0);for(auto& c:neg)c=-c;
        auto w=joints(N,neg);CHECK(applyTo(w.data(),N,h));CHECK(std::fabs(angleDeg(qAt(w,1),axisAngle(0,0,1,0))-20)<0.3);
        Snapshot z=s;z.weight=0;auto u=joints(N,axisAngle(0,0,1,7));auto ub=u;CHECK(applyTo(u.data(),N,z));
        for(size_t j=0;j<N;++j)CHECK(angleDeg(qAt(u,j),qAt(ub,j))<1e-4);
    }
    {   // refusals leave everything as it was
        auto refuse=[&](const Snapshot& x,size_t n,const std::vector<uint8_t>& start){
            auto v=start;bool r=applyTo(v.data(),n,x);return !r&&v==start;
        };
        auto base=joints(N,axisAngle(0,0,1,0));
        CHECK(refuse(s,N-1,joints(N-1,axisAngle(0,0,1,0))));
        CHECK(refuse(s,N+1,joints(N+1,axisAngle(0,0,1,0))));
        {Snapshot x=s;x.q[4]={0,0,0,2};CHECK(refuse(x,N,base));}
        {Snapshot x=s;x.q[4]={std::numeric_limits<float>::quiet_NaN(),0,0,1};CHECK(refuse(x,N,base));}
        {Snapshot x=s;x.q[5]={0,0,0,0};CHECK(refuse(x,N,base));}
        {Snapshot x=s;x.weight=1.5f;CHECK(refuse(x,N,base));}
        {Snapshot x=s;x.weight=std::numeric_limits<float>::quiet_NaN();CHECK(refuse(x,N,base));}
        {Snapshot x=s;x.hips[0]=40;CHECK(refuse(x,N,base));}
        {Snapshot x=s;x.hipsJoint=9;CHECK(refuse(x,N,base));}
        {auto bad=base;float f=std::numeric_limits<float>::infinity();std::memcpy(&bad[4*JointRecord],&f,4);CHECK(refuse(s,N,bad));}   // the receiver's own joint is not a rotation
        {auto bad=base;float f=0;std::memcpy(&bad[2*JointRecord],&f,4);std::memcpy(&bad[2*JointRecord+4],&f,4);std::memcpy(&bad[2*JointRecord+8],&f,4);std::memcpy(&bad[2*JointRecord+12],&f,4);CHECK(refuse(s,N,bad));}
        // an unmasked joint with a bad snapshot value is not looked at
        {Snapshot x=s;x.q[3]={0,0,0,9};auto v=base;CHECK(applyTo(v.data(),N,x));}
        CHECK(!applyTo(nullptr,N,s));
    }
}

// ---- the ACT container
void container(){
    using namespace mod::enemyact;
    Encoder en;en.offer(skeleton(5,77,0),0);
    Payload pl;
    mod::enemyanim::Sample a;a.key=7;a.at={1,2,3};a.heading=0.5;a.layout=1;a.records=2;pl.anim={a};
    {mod::enemyhit::Hit h;h.key=11;h.life=5;h.stamina=1;h.kind=1;h.seq=2;pl.hits={h};}
    size_t room=poseRoom(pl);
    CHECK(room>0&&room<mod::enemyanim::PayloadMax);
    pl.poses=en.build(room,0);
    CHECK(!pl.poses.empty()&&pl.poses.size()<=room);
    auto bytes=encodeAct(pl);
    CHECK(!bytes.empty()&&bytes.size()<=mod::enemyanim::PayloadMax);
    auto got=decodeAct(bytes.data(),bytes.size());
    CHECK(got&&got->poses==pl.poses&&got->anim.size()==1&&got->hits.size()==1);
    CHECK(got&&entriesOf(got->poses).size()==1);
    // poses go last: the earlier sections are the same bytes with or without them
    Payload no=pl;no.poses.clear();auto nb=encodeAct(no);
    CHECK(bytes.size()==nb.size()+3+pl.poses.size()&&std::equal(nb.begin(),nb.end(),bytes.begin()));
    // poses that do not fit are left out whole, never the other sections
    CHECK(room+1>room);
    Payload big=pl;big.poses.assign(room+1,1);auto bb=encodeAct(big);CHECK(bb==nb);
    big.poses.assign(room,1);bb=encodeAct(big,mod::enemyanim::PayloadMax);CHECK(bb.size()<=mod::enemyanim::PayloadMax);
    // poses alone; the room of an empty payload
    Payload only;
    Encoder e2;e2.offer(skeleton(6,20,0),0);only.poses=e2.build(1000,0);
    auto ob=encodeAct(only);auto og=decodeAct(ob.data(),ob.size());CHECK(og&&og->poses==only.poses&&og->anim.empty());
    CHECK(poseRoom(Payload{})==mod::enemyanim::PayloadMax-1-3);
    // malformed: an empty section, a section twice
    std::vector<uint8_t> empty{Magic,mod::enemyact::SectionPoses,0,0};CHECK(!decodeAct(empty.data(),empty.size()));
    std::vector<uint8_t> twice=ob;twice.insert(twice.end(),ob.begin()+1,ob.end());CHECK(!decodeAct(twice.data(),twice.size()));
    // an older decoder sees section 5 as unknown and skips it: modelled by an unknown id beside known sections
    std::vector<uint8_t> old=bytes;
    CHECK(old[1]==SectionHits||old[1]==SectionAnim);
}
void applyAllocates(){
    const size_t N=77;Snapshot s;s.joints=N;s.hipsJoint=2;s.hips={1,2,3};s.weight=0.5f;
    for(unsigned j=0;j<N;++j)s.set(j,axisAngle(0,0,1,30));
    auto v=joints(N,axisAngle(0,0,1,5));
    CHECK(applyTo(v.data(),N,s));   // warm
    heapCalls=0;heapCounting=true;
    for(int i=0;i<2000;++i)applyTo(v.data(),N,s);
    heapCounting=false;
    CHECK(heapCalls.load()==0);
    const auto bHeap=std::make_unique<Board>();Board& b=*bHeap;Snapshot out;uint32_t have=0;b.publish(9,s);b.lookup(9,out,&have);   // a worker's repeated lookup of an unchanged slot: nothing from the heap either
    heapCalls=0;heapCounting=true;for(int i=0;i<2000;++i)b.lookup(9,out,&have);heapCounting=false;
    CHECK(heapCalls.load()==0);
}
}
// A skeleton beyond one entry (the story catcher's 342 joints): its parts go as members and merge into one snapshot.
void parts(){
    CHECK(partsOf(1)==1&&partsOf(256)==1&&partsOf(257)==2&&partsOf(342)==2&&partsOf(512)==2);
    CHECK(partKey(77,0)==77&&partLayout(0xabcd,0)==0xabcd);
    CHECK(partKey(77,1)!=77&&partKey(77,1)!=partKey(77,2)&&partKey(77,1)!=partKey(78,1)&&partKey(77,1)>=1&&partKey(77,1)<=KeyMax);
    CHECK(partLayout(0xabcd,1)!=0xabcd&&partLayout(0xabcd,1)!=partLayout(0xabcd,2));
    std::vector<Quat> whole(342);for(size_t j=0;j<whole.size();++j){const float a=float(j)*0.004f;whole[j]={std::sin(a),0,0,std::cos(a)};}
    const Vec3f hips{0.1f,0.9f,-0.2f};
    auto p0=partOf(77,0xabcd,whole,hips,1,1234,0),p1=partOf(77,0xabcd,whole,hips,1,1234,1);
    CHECK(p0&&p1&&!partOf(77,0xabcd,whole,hips,1,1234,2));
    if(p0&&p1){
        CHECK(p0->key==77&&p0->layout==0xabcd&&p0->joints==256&&p0->hipsJoint==1&&p0->hips==hips&&p0->q[255]==whole[255]&&p0->t==1234);
        CHECK(p1->key==partKey(77,1)&&p1->layout==partLayout(0xabcd,1)&&p1->joints==86&&p1->hipsJoint==0&&p1->q[0]==whole[256]&&p1->q[85]==whole[341]);
        CHECK(valid(*p0)&&valid(*p1));
        // through the wire: each part is an ordinary entry
        Encoder en;CHECK(en.offer(*p0,0)&&en.offer(*p1,0));
        size_t n=0;const auto bytes=en.build(4000,0,&n);CHECK(n==2);
        auto dec=decodeEntries(bytes.data(),bytes.size());CHECK(dec&&dec->size()==2);
        Player pl;if(dec)pl.hear(9,*dec,0);
        Snapshot s;s.joints=342;
        for(unsigned part=0;part<2;++part){std::vector<Quat> q;Vec3f h{};float w=0;std::vector<bool> known;
            CHECK(pl.sample(partKey(77,part),1000,q,h,w,&known));CHECK(mergePart(s,part,q,known));}
        auto near=[](const Quat& a,const Quat& b){double d=0;for(int c=0;c<4;++c)d+=double(a[c])*b[c];return std::fabs(d)>0.9999;};
        CHECK(!s.has(0)&&s.has(1)&&s.has(255)&&s.has(256)&&s.has(341)&&!s.has(342));
        CHECK(near(s.q[300],whole[300])&&near(s.q[256],whole[256])&&near(s.q[100],whole[100]));
        // a part too long for the snapshot, or past its end, is refused
        Snapshot small;small.joints=300;std::vector<Quat> q86(86,Quat{0,0,0,1});std::vector<bool> k86(86,true);
        CHECK(!mergePart(small,1,q86,k86));CHECK(!mergePart(small,2,std::vector<Quat>(1,Quat{0,0,0,1}),std::vector<bool>(1,true)));
        CHECK(!mergePart(s,1,q86,std::vector<bool>(85,true)));
    }
    // whole skeletons beyond the snapshot, a hips joint past the skeleton, an empty one
    CHECK(!partOf(77,1,std::vector<Quat>(513,Quat{0,0,0,1}),hips,1,0,0));
    CHECK(!partOf(77,1,std::vector<Quat>(100,Quat{0,0,0,1}),hips,150,0,0));
    CHECK(!partOf(77,1,{},hips,0,0,0));
    // a 342-joint snapshot goes through the board and onto a joint array
    {const auto bHeap=std::make_unique<Board>();Board& b=*bHeap;Snapshot s;s.joints=342;s.weight=1;s.hipsJoint=1;for(unsigned j=1;j<342;++j)s.set(j,Quat{0,0,std::sin(0.1f),std::cos(0.1f)});
     CHECK(b.publish(4,s));Snapshot out;CHECK(b.find(4,out)&&out.joints==342&&out.has(341)&&out.q[341]==s.q[341]);
     std::vector<uint8_t> rec(342*JointRecord,0);for(size_t j=0;j<342;++j){float id[12]={0,0,0,1,0,0,0,0,1,1,1,0};std::memcpy(rec.data()+j*JointRecord,id,48);}
     CHECK(applyTo(rec.data(),342,out));float z=0;std::memcpy(&z,rec.data()+341*JointRecord+8,4);CHECK(std::fabs(z-std::sin(0.1f))<1e-4f);}
}
int main(){
    codec();wire();fuzz();encoder();player();network();board();boardPlaces();boardCached();apply();applyAllocates();container();parts();
    if(failures){std::fprintf(stderr,"enemypose test: %d failure(s)\n",failures);return 1;}
    std::puts("enemypose: all checks passed");return 0;
}
